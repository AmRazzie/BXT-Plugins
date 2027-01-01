#include "track.hpp"

#include <algorithm>

#include "filter.hpp"

namespace hli::track
{
	namespace
	{
		constexpr float CLOSE = 128; // How far a monster can be from where it was seen.
		constexpr float STEP = 32; // A position is remembered after the monster has moved this much.
		constexpr size_t SAMPLE_LIMIT = 2000; // For every monster on every map.
		constexpr int ATTEMPTS = 30; // Frames to look for the monsters after loading.

		std::list<Record> records;
		int attempts = 0;
		// Where the monsters and the player were last seen, and the same from before loading.
		struct Seen
		{
			std::string map;
			Vec3 player;
		};
		std::optional<Seen> now, before;

		bool Matches(const Record& record, const edict_t& edict)
		{
			return game::String(edict.v.targetname) == record.targetname && game::String(edict.v.globalname) == record.globalname
				&& game::String(edict.v.model) == record.model;
		}

		void Observe(Record& record, const edict_t& edict, const std::string& map, float time)
		{
			const auto origin = Vector3(edict.v.origin);
			record.body = edict.v.body;
			record.skin = edict.v.skin;
			record.last_map = map;
			record.last_origin = origin;
			auto& samples = record.samples[map];
			if (!samples.empty()) {
				const auto& newest = samples.back();
				if ((origin - newest.origin).Length() < STEP && time >= newest.time && time - newest.time < 1)
					return;
			}
			samples.push_back({ origin, time });
			if (samples.size() > SAMPLE_LIMIT)
				samples.erase(samples.begin());
		}

		// How unlikely it is that the entity is the remembered monster. Lower is better, nothing is no. The shift is how far
		// the player's place changed with the level.
		std::optional<float> Score(const Record& record, const edict_t& edict, const std::string& map, float time, const std::optional<Vec3>& shift)
		{
			const auto origin = Vector3(edict.v.origin);
			std::optional<float> best;
			const auto better = [&](float score) { best = std::min(best.value_or(score), score); };
			const auto samples = record.samples.find(map);
			if (samples != record.samples.end())
				for (const auto& sample : samples->second) {
					const float distance = (origin - sample.origin).Length();
					// A position from about the same game time is the best, as after loading a save.
					if (distance <= CLOSE)
						better(distance + (std::abs(sample.time - time) > 2 ? CLOSE : 0));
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
								if (const auto score = Score(record, *edict, map, time, shift))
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
			Observe(record, *edict, Map(), GameTime());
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
		attempts = ATTEMPTS;
	}

	void Update()
	{
		const auto player = game::Player();
		if (!player)
			return;
		const auto map = Map();
		const float time = GameTime();
		const auto place = Vector3(player->v.origin);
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
