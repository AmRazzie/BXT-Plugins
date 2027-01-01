#include "demo.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <map>
#include <random>
#include <stdexcept>
#include <type_traits>

#include "filter.hpp"
#include "known.hpp"
#include "track.hpp"

namespace hli::demo
{
	namespace
	{
		constexpr unsigned char VERSION = 1, START = 1, SET = 2, REMOVE = 3;
		enum Kind : unsigned char { MONSTER = 1, SCRIPT, LEVEL };
		constexpr float INTERVAL = 0.05f; // Monsters think 10 times a second.
		constexpr size_t MESSAGE_SIZE = 256 * 1024; // Longer messages are split between the changes.
		constexpr unsigned char NO_ANSWER = 0, YES = 1, NO = 2;

		// Everything is in little endian and without gaps.
		struct Writer
		{
			std::string data;

			template<typename T>
			Writer& Put(const T& value)
			{
				static_assert(std::is_trivially_copyable<T>::value, "only for plain values");
				data.append(reinterpret_cast<const char*>(&value), sizeof(value));
				return *this;
			}

			// With its length in one byte.
			Writer& Put(const std::string& text)
			{
				constexpr size_t LONGEST = 255;
				const auto size = static_cast<unsigned char>(std::min(text.size(), LONGEST));
				Put(size);
				data.append(text, 0, size);
				return *this;
			}

			Writer& Put(const std::optional<bool>& answer)
			{
				return Put(!answer ? NO_ANSWER : *answer ? YES : NO);
			}
		};

		struct Reader
		{
			const char* at;
			size_t left;

			explicit Reader(const std::string& data)
				: at(data.data()), left(data.size()) {}
			Reader(const char* data, size_t size)
				: at(data), left(size) {}

			const char* Take(size_t size)
			{
				if (size > left)
					throw std::runtime_error("the data ends too early");
				const auto taken = at;
				at += size;
				left -= size;
				return taken;
			}

			template<typename T>
			T Get()
			{
				T value;
				std::memcpy(&value, Take(sizeof(value)), sizeof(value));
				return value;
			}

			std::string GetText()
			{
				const auto size = Get<unsigned char>();
				return std::string(Take(size), size);
			}

			std::optional<bool> GetAnswer()
			{
				const auto answer = Get<unsigned char>();
				return answer == NO_ANSWER ? std::nullopt : std::optional<bool>(answer == YES);
			}
		};

		template<typename T>
		std::string Pack(const T* values, size_t count)
		{
			return std::string(reinterpret_cast<const char*>(values), count * sizeof(T));
		}

		template<typename T>
		std::string Pack(const std::vector<T>& values)
		{
			return Pack(values.data(), values.size());
		}

		template<typename T>
		std::string Pack(const std::optional<T>& value)
		{
			return value ? Pack(&*value, 1) : "";
		}

		template<typename T>
		std::vector<T> UnpackAll(Reader& reader)
		{
			std::vector<T> values;
			while (reader.left >= sizeof(T))
				values.push_back(reader.Get<T>());
			return values;
		}

		template<typename T>
		std::optional<T> UnpackOne(Reader& reader)
		{
			return reader.left ? std::optional<T>(reader.Get<T>()) : std::nullopt;
		}

		std::string Shorter(const std::string& text)
		{
			return text.substr(0, 255);
		}

		// The parts are in the order of their numbers, which start at 1. An empty text means that there's nothing to show.
		// Demos from before version 1.4 have no name of the player, before 1.6.1 no step, before 1.7 not whether it's dead, and
		// before 2.0 no spawn flags, leader and details of Nihilanth.
		std::vector<std::string> Parts(const Monster& m)
		{
			std::string mind;
			if (m.state) {
				constexpr unsigned char HAS_SCHEDULE = 1, HAS_TASK = 2;
				const auto has = static_cast<unsigned char>((m.schedule ? HAS_SCHEDULE : 0) + (m.task ? HAS_TASK : 0));
				mind = Writer().Put(*m.state).Put(m.interruptible).Put(m.pvs).Put(has).Put(m.schedule.value_or("")).Put(m.task.value_or(0))
					.Put(m.task_data).data;
			}
			return {
				Writer().Put(static_cast<std::uint16_t>(m.index)).Put(m.classname).Put(m.targetname).Put(m.mins).Put(m.maxs).data,
				Pack(&m.origin, 1),
				Pack(m.angles),
				mind,
				// The route starts from the monster, so that point isn't saved.
				m.route.empty() ? "" : Pack(m.route.data() + 1, m.route.size() - 1),
				Pack(m.script),
				Pack(m.sound),
				Shorter(m.label),
				Shorter(m.name),
				Pack(m.step),
				m.dead ? "1" : "",
				Pack(m.spawnflags),
				m.leader ? Writer().Put(static_cast<std::uint16_t>(*m.leader)).data : "",
				Pack(m.nihilanth),
			};
		}

		// A monster in a demo. This is only what can't be in a Monster as it is.
		struct SavedMonster : Monster
		{
			bool placed = false, described = false;
			std::optional<bool> deadflag;
		};

		void SetPart(SavedMonster& m, int part, Reader& data)
		{
			switch (part) {
			case 1:
				m.index = data.Get<std::uint16_t>();
				m.classname = data.GetText();
				m.targetname = data.GetText();
				m.mins = data.Get<Vec3>();
				m.maxs = data.Get<Vec3>();
				m.described = true;
				break;
			case 2:
				m.origin = data.Get<Vec3>();
				m.placed = true;
				break;
			case 3: m.angles = UnpackOne<Vec3>(data); break;
			case 4: {
				m.state.reset();
				m.interruptible.reset();
				m.pvs.reset();
				m.schedule.reset();
				m.task.reset();
				if (!data.left)
					break;
				const int state = data.Get<int>();
				m.interruptible = data.GetAnswer();
				m.pvs = data.GetAnswer();
				const auto has = data.Get<unsigned char>();
				const auto schedule = data.GetText();
				const int task = data.Get<int>();
				m.task_data = data.Get<float>();
				m.state = state;
				if (has & 1)
					m.schedule = schedule;
				if (has & 2)
					m.task = task;
				break;
			}
			case 5: m.route = UnpackAll<Vec3>(data); break;
			case 6: m.script = UnpackOne<Vec3>(data); break;
			case 7: m.sound = UnpackOne<Vec3>(data); break;
			case 8: m.label.assign(data.at, data.left); break;
			case 9: m.name.assign(data.at, data.left); break;
			case 10: m.step = UnpackOne<double>(data); break;
			case 11: m.deadflag = data.left != 0; break;
			case 12: m.spawnflags = UnpackOne<unsigned>(data); break;
			case 13: {
				const auto leader = UnpackOne<std::uint16_t>(data);
				m.leader = leader ? std::optional<int>(*leader) : std::nullopt;
				break;
			}
			case 14: m.nihilanth = UnpackOne<game::Nihilanth>(data); break;
			}
		}

		std::vector<std::string> Parts(const Script& s)
		{
			return {
				Writer().Put(static_cast<std::uint16_t>(s.index)).Put(s.targetname).data,
				Pack(&s.origin, 1),
				s.radius ? Writer().Put(s.interruptible).Put(*s.radius).data : "",
			};
		}

		struct SavedScript : Script
		{
			bool placed = false, described = false;
		};

		void SetPart(SavedScript& s, int part, Reader& data)
		{
			switch (part) {
			case 1:
				s.index = data.Get<std::uint16_t>();
				s.targetname = data.GetText();
				s.described = true;
				break;
			case 2:
				s.origin = data.Get<Vec3>();
				s.placed = true;
				break;
			case 3:
				s.interruptible.reset();
				s.radius.reset();
				if (data.left) {
					s.interruptible = data.GetAnswer();
					s.radius = data.Get<float>();
				}
				break;
			}
		}

		// The level, whose number is always 0. The part 6 has two numbers of nodes for each link, and comes after the nodes. The
		// part 7 is how far the sounds are heard, in the same order. Demos from before version 2.0 don't have it.
		struct SavedSound
		{
			Vec3 origin;
			int kind;
		};

		struct SavedLevel : Level
		{
			std::vector<SavedSound> heard;
			std::vector<int> volumes;

			void Join()
			{
				sounds.clear();
				for (size_t i = 0; i < heard.size(); ++i)
					sounds.push_back({ heard[i].origin, heard[i].kind, i < volumes.size() ? volumes[i] : 0 });
			}
		};

		void SetPart(SavedLevel& level, int part, Reader& data)
		{
			switch (part) {
			case 1: level.player = UnpackOne<Vec3>(data); break;
			case 2:
				level.heard = UnpackAll<SavedSound>(data);
				level.Join();
				break;
			case 3: level.bigmomma = UnpackAll<Vec3>(data); break;
			case 4: level.boxes = UnpackAll<Vec3>(data); break;
			case 5: level.nodes = UnpackAll<Vec3>(data); break;
			case 6: level.links = game::Links(level.nodes, UnpackAll<std::uint16_t>(data)); break;
			case 7:
				level.volumes = UnpackAll<int>(data);
				level.Join();
				break;
			}
		}

		// Recording.

		bool recording = false; // The demo has a start.
		std::optional<float> last_sample;
		std::map<Kind, std::map<std::uint32_t, std::vector<std::string>>> sent; // The saved parts, by kind and number.

		// Entities get a new number when another one takes their place, so numbers are never used again.
		struct Known
		{
			game::Entity entity;
			std::uint32_t number;
		};
		std::map<int, Known> numbers;
		std::uint32_t next_number = 1;

		struct Moved
		{
			game::Entity entity;
			Vec3 origin;
			std::optional<double> step, saved;
			bool moves;
		};
		std::map<int, Moved> steps; // By the index of the monster.
		int graph_version = -1;
		std::string packed_nodes, packed_pairs;

		std::string StartName()
		{
			static int starts = 0;
			static std::mt19937 random(std::random_device{}());
			const auto now = std::chrono::system_clock::now().time_since_epoch();
			return std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(now).count()) + " " + Map() + " "
				+ std::to_string(++starts) + " " + std::to_string(random());
		}

		bool Write(const std::vector<std::string>& changes)
		{
			std::string message;
			const auto flush = [&] {
				if (message.empty())
					return true;
				message.insert(message.begin(), static_cast<char>(VERSION));
				const bool done = api->demo_write(plugin, message.data(), message.size()) != 0;
				message.clear();
				return done;
			};
			for (const auto& change : changes) {
				if (message.size() + change.size() > MESSAGE_SIZE && !flush())
					return false;
				message += change;
			}
			return flush();
		}

		void AddChanges(std::vector<std::string>& changes, Kind kind, std::uint32_t number, std::vector<std::string> parts)
		{
			auto& old = sent[kind][number];
			// What isn't there at first doesn't have to be saved.
			old.resize(parts.size());
			for (size_t i = 0; i < parts.size(); ++i)
				if (parts[i] != old[i])
					changes.push_back(Writer().Put(SET).Put(static_cast<unsigned char>(kind)).Put(number).Put(static_cast<unsigned char>(i + 1))
						.Put(static_cast<std::uint32_t>(parts[i].size())).data + parts[i]);
			old = std::move(parts);
		}

		std::uint32_t NumberOf(const game::Entity& entity)
		{
			const auto known = numbers.find(entity.index);
			if (known != numbers.end() && known->second.entity == entity)
				return known->second.number;
			numbers[entity.index] = { entity, next_number };
			return next_number++;
		}

		template<typename T>
		void AddThings(std::vector<std::string>& changes, Kind kind, const std::vector<T>& things)
		{
			std::set<std::uint32_t> here;
			for (const auto& thing : things) {
				const auto number = NumberOf(thing.entity);
				here.insert(number);
				AddChanges(changes, kind, number, Parts(thing));
			}
			auto& known = sent[kind];
			for (auto it = known.begin(); it != known.end();) {
				if (here.count(it->first)) {
					++it;
					continue;
				}
				changes.push_back(Writer().Put(REMOVE).Put(static_cast<unsigned char>(kind)).Put(it->first).data);
				it = known.erase(it);
			}
		}

		// When the monster last moved, or stopped. All monsters have a new step 10 times a second, also the ones that stand
		// still, and saving all of them would make demos bigger for nothing.
		std::optional<double> StepToSave(const Monster& monster)
		{
			const auto found = steps.find(monster.index);
			if (!monster.step || found == steps.end() || !(found->second.entity == monster.entity)) {
				steps[monster.index] = { monster.entity, monster.origin, monster.step, monster.step, false };
				return monster.step;
			}
			auto& known = found->second;
			if (monster.step != known.step) {
				const bool moved = monster.origin != known.origin;
				if (moved || known.moves)
					known.saved = monster.step;
				known.origin = monster.origin;
				known.step = monster.step;
				known.moves = moved;
			}
			return known.saved;
		}

		std::vector<std::string> Sample(const edict_t& player)
		{
			std::vector<std::string> changes;
			auto monsters = scene::Monsters({ true, true, true, true, true });
			for (auto& monster : monsters) {
				monster.step = StepToSave(monster);
				const auto record = track::Find(monster.entity);
				if (record)
					monster.name = record->name;
				// Having this means that it was tracked.
				const auto choice = record ? record->choice : Choice::NONE;
				if (choice == Choice::TRACKED || (choice == Choice::NONE && TrackedByType(monster)))
					monster.label = record ? track::Label(*record) : track::PlainLabel("", monster.classname, monster.targetname);
			}
			AddThings(changes, MONSTER, monsters);
			AddThings(changes, SCRIPT, scene::Scripts());

			const auto& graph = game::Nodes();
			if (graph.version != graph_version) {
				graph_version = graph.version;
				packed_nodes = Pack(graph.nodes);
				packed_pairs = Pack(graph.pairs);
			}
			std::vector<SavedSound> sounds;
			std::vector<int> volumes;
			for (const auto& sound : game::Sounds()) {
				sounds.push_back({ sound.origin, sound.kind });
				volumes.push_back(sound.volume);
			}
			const auto place = Vector3(player.v.origin);
			AddChanges(changes, LEVEL, 0, { Pack(&place, 1), Pack(sounds), Pack(scene::BigMomma()), Pack(scene::NodeBoxes(graph)),
				packed_nodes, packed_pairs, Pack(volumes) });
			return changes;
		}

		bool Start()
		{
			sent.clear();
			numbers.clear();
			steps.clear();
			next_number = 1;
			graph_version = -1;
			last_sample.reset();
			recording = Write({ Writer().Put(START).Put(StartName()).data });
			return recording;
		}

		// Playing.

		struct Things
		{
			std::map<std::uint32_t, SavedMonster> monsters;
			std::map<std::uint32_t, SavedScript> scripts;
			SavedLevel level;
		};
		std::optional<Things> things; // Nothing if the demo has no data.
		bool warned = false;

		struct Choices
		{
			std::map<int, Choice> monsters;
			std::map<int, std::string> names;
			std::set<int> radius;
			// What was tracked while recording isn't anymore, for these types or for all.
			std::vector<std::string> stopped;
			bool stopped_all = false;
		};
		std::map<std::string, Choices> all_choices;
		std::string start; // The key for that.

		Choices& Chosen()
		{
			return all_choices[start];
		}

		void Read(Reader data)
		{
			while (data.left) {
				const auto what = data.Get<unsigned char>();
				if (what == START) {
					start = data.GetText();
					things.emplace();
				} else if (what == SET) {
					const auto kind = data.Get<unsigned char>();
					const auto number = data.Get<std::uint32_t>();
					const auto part = data.Get<unsigned char>();
					const auto size = data.Get<std::uint32_t>();
					Reader contents(data.Take(size), size);
					if (!things)
						continue;
					if (kind == MONSTER)
						SetPart(things->monsters[number], part, contents);
					else if (kind == SCRIPT)
						SetPart(things->scripts[number], part, contents);
					else if (kind == LEVEL)
						SetPart(things->level, part, contents);
				} else if (what == REMOVE) {
					const auto kind = data.Get<unsigned char>();
					const auto number = data.Get<std::uint32_t>();
					if (things && kind == MONSTER)
						things->monsters.erase(number);
					else if (things && kind == SCRIPT)
						things->scripts.erase(number);
				} else {
					throw std::runtime_error("unknown change");
				}
			}
		}

		void ForgetDemo()
		{
			things.reset();
			start.clear();
			all_choices.erase("");
		}
	}

	void Record()
	{
		if (!Recording()) {
			recording = false;
			return;
		}
		if (!On(cvars.demo)) {
			// So that the last moment doesn't stay there when the demo is played.
			if (recording)
				Start();
			recording = false;
			return;
		}
		const auto player = game::Player();
		if (!player || (!recording && !Start()))
			return;
		const float time = GameTime();
		// The time goes back after loading a save.
		if (last_sample && time >= *last_sample && time - *last_sample < INTERVAL)
			return;
		last_sample = time;
		if (!Write(Sample(*player)))
			recording = false;
	}

	void OnRecord()
	{
		recording = false;
	}

	void OnPlay()
	{
		ForgetDemo();
	}

	void OnStop()
	{
		ForgetDemo();
		warned = false;
	}

	void OnData(const void* data, size_t size)
	{
		const auto bytes = static_cast<const char*>(data);
		const char* problem = nullptr;
		if (!bytes || !size || static_cast<unsigned char>(bytes[0]) != VERSION) {
			problem = "hlinspect: the data in this demo is from another version of the plugin, so it can't be shown.";
		} else {
			try {
				Read({ bytes + 1, size - 1 });
			} catch (const std::runtime_error&) {
				problem = "hlinspect: some of the data in this demo couldn't be read.";
			}
		}
		if (problem && !warned) {
			warned = true;
			Print(problem);
		}
	}

	bool HasData()
	{
		return things.has_value();
	}

	std::vector<Monster> Monsters()
	{
		std::vector<Monster> all;
		if (!things)
			return all;
		for (const auto& one : things->monsters) {
			const auto& saved = one.second;
			// Everything has these, unless something went wrong.
			if (!saved.placed || !saved.described)
				continue;
			all.push_back(saved);
			auto& monster = all.back();
			monster.id = static_cast<int>(one.first);
			// Older demos only have what it's thinking, where 8 is dead.
			constexpr int DEAD = 8;
			monster.dead = saved.deadflag.value_or(false) || saved.state == DEAD;
			if (!monster.route.empty())
				monster.route.insert(monster.route.begin(), monster.origin);
		}
		return all;
	}

	std::vector<Script> Scripts()
	{
		std::vector<Script> all;
		if (things)
			for (const auto& one : things->scripts)
				if (one.second.placed && one.second.described) {
					all.push_back(one.second);
					all.back().id = static_cast<int>(one.first);
				}
		return all;
	}

	const Level& TheLevel()
	{
		static const Level NOTHING;
		return things ? things->level : NOTHING;
	}

	std::string Name(const Monster& monster)
	{
		const auto& names = Chosen().names;
		const auto chosen = names.find(monster.id);
		return chosen != names.end() ? chosen->second : monster.name;
	}

	std::string Label(const Monster& monster)
	{
		if (!Chosen().names.count(monster.id) && !monster.label.empty())
			return monster.label;
		return track::PlainLabel(Name(monster), monster.classname, monster.targetname);
	}

	Choice ChoiceFor(const Monster& monster)
	{
		const auto& choices = Chosen();
		const auto chosen = choices.monsters.find(monster.id);
		if (chosen != choices.monsters.end())
			return chosen->second;
		const auto name = Name(monster);
		const bool stopped = choices.stopped_all || std::any_of(choices.stopped.begin(), choices.stopped.end(), [&](const auto& type) {
			return filter::Matches(type, { monster.classname, monster.targetname, name });
		});
		return monster.label.empty() || stopped ? Choice::NONE : Choice::TRACKED;
	}

	void Choose(int id, Choice choice)
	{
		Chosen().monsters[id] = choice;
	}

	void Rename(int id, const std::string& name)
	{
		if (name.empty())
			Chosen().names.erase(id);
		else
			Chosen().names[id] = name;
	}

	void ForgetChoices()
	{
		Chosen().monsters.clear();
		Chosen().stopped_all = true;
	}

	void ForgetChoices(const std::string& type, bool only_hidden)
	{
		for (const auto& monster : Monsters())
			if ((!only_hidden || ChoiceFor(monster) == Choice::HIDDEN) && filter::Matches(type, { monster.classname, monster.targetname, Name(monster) }))
				Choose(monster.id, Choice::NONE);
		// The others that are like that can appear later.
		if (!only_hidden)
			Chosen().stopped.push_back(type);
	}

	void ForgetNames()
	{
		Chosen().names.clear();
	}

	std::set<int>& Radius()
	{
		return Chosen().radius;
	}
}
