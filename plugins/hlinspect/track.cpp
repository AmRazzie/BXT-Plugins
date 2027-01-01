#include "track.hpp"

#include <algorithm>
#include <iterator>

#include "filter.hpp"

namespace hli::track
{
	namespace
	{
		constexpr float CLOSE = 128; // How far a monster can be from where it was seen.
		constexpr float STEP = 32; // A position is remembered after the monster has moved this much.
		constexpr size_t SAMPLE_LIMIT = 2000, KEPT_LIMIT = 600; // For every monster on every map.
		constexpr float SAME_TIME = 2;
		constexpr size_t NUMBER_LIMIT = 16; // For every monster on every map.
		constexpr int MOST_MISSING = 40; // How much a number can change in another save.
		constexpr int ATTEMPTS = 30; // Frames to look for the monsters after loading.

		std::list<Record> records;
		int last_id = 0;
		int attempts = 0;
		// Where the monsters and the player were last seen, and the same from before loading.
		struct Seen
		{
			std::string map;
			Vec3 player;
		};
		std::optional<Seen> now, before;

		// Where each monster was when the level started, which is the same every time. So a monster can be found in a new game,
		// also if it was only tracked after it had moved.
		struct First
		{
			game::Entity entity;
			Record::Sample sample;
		};
		std::map<int, First> firsts; // By the number of the entity.
		bool firsts_known = false;

		void RememberFirsts(float time)
		{
			firsts.clear();
			for (const auto& entity : game::Find("monster_*"))
				if (const auto edict = entity.Get())
					firsts[entity.index] = { entity, { Vector3(edict->v.origin), time, time } };
			firsts_known = true;
		}

		const Record::Sample* FirstOf(const game::Entity& entity)
		{
			const auto found = firsts.find(entity.index);
			return found != firsts.end() && found->second.entity == entity ? &found->second.sample : nullptr;
		}

		bool Matches(const Record& record, const edict_t& edict)
		{
			return game::String(edict.v.targetname) == record.targetname && game::String(edict.v.globalname) == record.globalname
				&& game::String(edict.v.model) == record.model;
		}

		Record::Number NumberOf(const Record& record, const game::Entity& entity)
		{
			Record::Number number{ entity.index, 0, 0 };
			for (const auto& other : game::Find(record.classname))
				if (const auto edict = other.Get())
					if (Matches(record, *edict)) {
						++number.count;
						number.place += other.index <= entity.index;
					}
			return number;
		}

		void RememberNumber(Record& record, const std::string& map)
		{
			auto& numbers = record.numbers[map];
			const auto now = NumberOf(record, record.entity);
			numbers.erase(std::remove(numbers.begin(), numbers.end(), now), numbers.end());
			numbers.push_back(now);
			if (numbers.size() > NUMBER_LIMIT)
				numbers.erase(numbers.begin());
		}

		// The player often plays the same part again, so the same places come many times.
		std::vector<Record::Sample> WithLess(const std::vector<Record::Sample>& samples)
		{
			std::vector<Record::Sample> kept;
			for (const auto& sample : samples) {
				const auto same = std::find_if(kept.begin(), kept.end(), [&](const auto& other) {
					return (other.origin - sample.origin).Length() < CLOSE / 2 && sample.from <= other.until + SAME_TIME && sample.until >= other.from - SAME_TIME;
				});
				if (same == kept.end()) {
					kept.push_back(sample);
				} else {
					same->from = std::min(same->from, sample.from);
					same->until = std::max(same->until, sample.until);
				}
			}
			// The first one is often where it is when the level starts.
			if (kept.size() > KEPT_LIMIT)
				kept.erase(kept.begin() + 1, kept.end() - (KEPT_LIMIT - 1));
			return kept;
		}

		std::map<std::string, std::vector<Record::Sample>> WithLess(const Record& record, const std::string& maps)
		{
			std::map<std::string, std::vector<Record::Sample>> kept;
			for (const auto& map : record.samples)
				if (maps.empty() || filter::MatchesMap(maps, map.first))
					kept[map.first] = WithLess(map.second);
			return kept;
		}

		void Observe(Record& record, const edict_t& edict, const std::string& map, float time)
		{
			const auto origin = Vector3(edict.v.origin);
			record.body = edict.v.body;
			record.skin = edict.v.skin;
			record.last_map = map;
			record.last_origin = origin;
			// Wrong places would make it harder to find the next time.
			if (record.guessed)
				return;
			const auto& numbers = record.numbers[map];
			if (numbers.empty() || numbers.back().number != record.entity.index) {
				RememberNumber(record, map);
				record.has_news = true;
			}
			auto& samples = record.samples[map];
			if (!samples.empty()) {
				auto& newest = samples.back();
				if ((origin - newest.origin).Length() < STEP && time >= newest.until && time - newest.until < 1) {
					record.has_news = record.has_news || time > newest.until;
					newest.until = time;
					return;
				}
			}
			samples.push_back({ origin, time, time });
			// Others like it could be gone by now.
			RememberNumber(record, map);
			record.has_news = true;
			if (samples.size() > SAMPLE_LIMIT)
				samples = WithLess(samples);
		}

		// How unlikely it is that the entity is the remembered monster. Lower is better, nothing is no. The shift is how far
		// the player's place changed with the level.
		std::optional<float> Score(const Record& record, const game::Entity& entity, const edict_t& edict, const std::string& map, float time, const std::optional<Vec3>& shift)
		{
			const auto origin = Vector3(edict.v.origin);
			std::vector<Record::Sample> places = { { origin, time, time } };
			if (const auto first = FirstOf(entity))
				places.push_back(*first);
			std::optional<float> best;
			const auto better = [&](float score) { best = std::min(best.value_or(score), score); };
			const auto samples = record.samples.find(map);
			if (samples != record.samples.end())
				for (const auto& sample : samples->second)
					for (const auto& place : places) {
						const float distance = (place.origin - sample.origin).Length();
						// A position from about the same game time is the best, as after loading a save.
						if (distance <= CLOSE)
							better(distance + (place.from < sample.from - SAME_TIME || place.from > sample.until + SAME_TIME ? CLOSE : 0));
					}
			// With as many monsters like that as before, their order tells which one it is. Only a place from the same time is
			// better. Otherwise the same number can also be from another one, after an earlier one is gone.
			const auto numbers = record.numbers.find(map);
			if (numbers != record.numbers.end()) {
				const auto now = NumberOf(record, entity);
				for (const auto& number : numbers->second) {
					if (number.place == now.place && number.count == now.count && std::abs(number.number - now.number) <= MOST_MISSING)
						better(STEP);
					else if (number.number == now.number)
						better(CLOSE * 1.5f);
				}
			}
			// After a level change, the monsters that came with you are where they were next to you.
			if (shift && before && record.last_map == before->map) {
				const float distance = (origin - (record.last_origin + *shift)).Length();
				if (distance <= CLOSE)
					better(distance);
			}
			if (best && edict.v.body != record.body)
				*best += CLOSE;
			if (best && edict.v.skin != record.skin)
				*best += CLOSE / 4;
			return best;
		}

		void Bind(const std::string& map, float time, const Vec3& player)
		{
			std::optional<Vec3> shift;
			if (before && before->map != map)
				shift = player - before->player;

			struct Pair
			{
				Record* record;
				game::Entity entity;
				float score;
			};
			std::vector<Pair> pairs;
			for (auto& record : records)
				if (!record.entity.Get())
					for (const auto& entity : game::Find(record.classname))
						if (const auto edict = entity.Get())
							if (Matches(record, *edict) && !Find(entity))
								if (const auto score = Score(record, entity, *edict, map, time, shift))
									pairs.push_back({ &record, entity, *score });
			std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.score < b.score; });
			for (const auto& pair : pairs)
				if (!pair.record->entity.Get() && !Find(pair.entity))
					pair.record->entity = pair.entity;

			// A monster with a name from the map that only one monster has can be anywhere.
			for (auto& record : records) {
				if (record.entity.Get() || record.targetname.empty())
					continue;
				std::vector<game::Entity> here;
				for (const auto& entity : game::Find(record.classname))
					if (const auto edict = entity.Get())
						if (Matches(record, *edict))
							here.push_back(entity);
				const auto alike = std::count_if(records.begin(), records.end(), [&](const Record& other) {
					return other.classname == record.classname && other.targetname == record.targetname;
				});
				if (here.size() == 1 && alike == 1 && !Find(here[0]))
					record.entity = here[0];
			}

			// The player can load a save from before the monster was tracked, where it's somewhere else. If only one monster like
			// that is left here, it's most likely the one.
			for (auto& record : records) {
				const auto like_it = [&](const edict_t& edict) {
					// Scientists have their heads from this. The others change it, such as by dropping their weapon.
					return Matches(record, edict) && (record.classname != "monster_scientist" || record.body == edict.v.body);
				};
				if (record.entity.Get() || !record.samples.count(map))
					continue;
				std::vector<game::Entity> free;
				for (const auto& entity : game::Find(record.classname))
					if (const auto edict = entity.Get())
						if (like_it(*edict) && !Find(entity))
							free.push_back(entity);
				const auto missing = std::count_if(records.begin(), records.end(), [&](const Record& other) {
					return !other.entity.Get() && other.samples.count(map) && other.classname == record.classname && other.targetname == record.targetname
						&& other.globalname == record.globalname && other.model == record.model;
				});
				if (free.size() == 1 && missing == 1) {
					record.entity = free[0];
					record.guessed = true;
				}
			}
			if (shift)
				for (auto& record : records)
					if (record.entity.Get() && record.last_map == before->map)
						record.came_along = true;
		}

		Record* Remember(const game::Entity& entity)
		{
			if (const auto known = Find(entity))
				return known;
			const auto edict = entity.Get();
			if (!edict)
				return nullptr;
			Record record;
			record.entity = entity;
			record.classname = game::String(edict->v.classname);
			record.targetname = game::String(edict->v.targetname);
			record.globalname = game::String(edict->v.globalname);
			record.model = game::String(edict->v.model);
			if (const auto first = FirstOf(entity))
				record.samples[Map()].push_back(*first);
			record.id = ++last_id;
			Observe(record, *edict, Map(), game::Time());
			records.push_back(record);
			return &records.back();
		}

		void ForgetUseless()
		{
			records.remove_if([](const Record& record) { return record.choice == Choice::NONE && record.name.empty(); });
		}

		std::string BaseLabel(const Record& record)
		{
			return PlainLabel(record.name, record.classname, record.targetname);
		}
	}

	const std::list<Record>& All()
	{
		return records;
	}

	Record* Find(const game::Entity& entity)
	{
		for (auto& record : records)
			if (record.entity == entity && entity.Get())
				return &record;
		return nullptr;
	}

	void Loaded()
	{
		if (now)
			before = now;
		now.reset();
		firsts.clear();
		firsts_known = false;
		for (auto& record : records)
			record.came_along = record.guessed = false;
		attempts = ATTEMPTS;
	}

	void Update()
	{
		const auto player = game::Player();
		if (!player)
			return;
		const auto map = Map();
		const float time = game::Time();
		const auto place = Vector3(player->v.origin);
		if (!firsts_known)
			RememberFirsts(time);
		if (attempts > 0) {
			--attempts;
			Bind(map, time, place);
		}
		now = { map, place };
		for (auto& record : records) {
			if (const auto edict = record.entity.Get())
				Observe(record, *edict, map, time);
			else
				record.entity = {};
		}
	}

	Record* Choose(const game::Entity& entity, Choice choice)
	{
		const auto record = choice == Choice::NONE ? Find(entity) : Remember(entity);
		if (record)
			record->choice = choice;
		ForgetUseless();
		return Find(entity);
	}

	void ForgetChoices()
	{
		for (auto& record : records)
			record.choice = Choice::NONE;
		ForgetUseless();
	}

	void ForgetChoices(const std::string& type, bool only_hidden)
	{
		for (auto& record : records)
			if ((!only_hidden || record.choice == Choice::HIDDEN) && filter::Matches(type, { record.classname, record.targetname, record.name }))
				record.choice = Choice::NONE;
		ForgetUseless();
	}

	void Rename(const game::Entity& entity, const std::string& name)
	{
		if (const auto record = name.empty() ? Find(entity) : Remember(entity))
			record->name = name;
		ForgetUseless();
	}

	void Clear()
	{
		records.clear();
	}

	std::vector<Record> Copy(const std::string& maps)
	{
		std::vector<Record> copies;
		for (auto& record : records) {
			record.in_preset = -1;
			auto copy = record;
			copy.entity = {};
			copy.entity.index = -1;
			copy.last_map.clear();
			copy.came_along = copy.guessed = false;
			copy.samples = WithLess(record, maps);
			for (auto it = copy.numbers.begin(); it != copy.numbers.end();)
				it = copy.samples.count(it->first) ? std::next(it) : copy.numbers.erase(it);
			if (copy.samples.empty())
				continue;
			record.in_preset = static_cast<int>(copies.size());
			record.has_news = false;
			copies.push_back(copy);
		}
		return copies;
	}

	void Replace(const std::vector<Record>& saved, bool keep_company)
	{
		const auto map = Map();
		const auto covered = [&](const Record& record) {
			return record.samples.count(map) || std::any_of(saved.begin(), saved.end(), [&](const Record& other) {
				return std::any_of(other.samples.begin(), other.samples.end(), [&](const auto& place) { return record.samples.count(place.first) != 0; });
			});
		};
		std::vector<Record> company;
		for (const auto& record : records)
			if (keep_company && record.came_along && record.entity.Get())
				company.push_back(record);
		records.remove_if(covered);
		for (auto& record : records)
			record.in_preset = -1;
		for (size_t i = 0; i < saved.size(); ++i) {
			records.push_back(saved[i]);
			records.back().id = ++last_id;
			records.back().in_preset = static_cast<int>(i);
			records.back().has_news = false;
		}
		if (!keep_company)
			before.reset();
		if (const auto player = game::Player())
			Bind(map, game::Time(), Vector3(player->v.origin));
		for (const auto& record : company)
			if (!Find(record.entity)) {
				records.push_back(record);
				records.back().in_preset = -1;
			}
	}

	std::vector<Record> News(const std::string& maps)
	{
		std::vector<Record> news;
		for (auto& record : records)
			if (record.in_preset >= 0 && record.has_news) {
				record.has_news = false;
				auto copy = record;
				copy.samples = WithLess(record, maps);
				news.push_back(copy);
			}
		return news;
	}

	std::vector<const Record*> CouldBe(const game::Entity& entity)
	{
		std::vector<const Record*> found;
		if (const auto edict = entity.Get())
			for (const auto& record : records)
				if (!record.entity.Get() && record.classname == game::String(edict->v.classname) && Matches(record, *edict))
					found.push_back(&record);
		return found;
	}

	void Recognize(int id, const game::Entity& entity)
	{
		const auto edict = entity.Get();
		const auto wanted = std::find_if(records.begin(), records.end(), [&](const Record& record) { return record.id == id; });
		if (!edict || wanted == records.end())
			return;
		records.remove_if([&](const Record& record) { return record.entity == entity && record.id != id; });
		wanted->entity = entity;
		wanted->guessed = false;
		if (const auto first = FirstOf(entity))
			wanted->samples[Map()].push_back(*first);
		Observe(*wanted, *edict, Map(), game::Time());
	}

	void Forget(int id)
	{
		records.remove_if([&](const Record& record) { return record.id == id; });
	}

	std::string Label(const Record& record)
	{
		const auto label = BaseLabel(record);
		int number = 0, count = 0;
		for (const auto& other : records)
			// Hidden ones aren't there for the player.
			if ((other.choice != Choice::HIDDEN || !other.name.empty()) && BaseLabel(other) == label) {
				++count;
				if (&other == &record)
					number = count;
			}
		return count > 1 && number ? label + " #" + std::to_string(number) : label;
	}

	std::string PlainLabel(const std::string& name, const std::string& classname, const std::string& targetname)
	{
		if (!name.empty())
			return name + " (" + classname + ")";
		return targetname.empty() ? classname : classname + " - " + targetname;
	}
}
