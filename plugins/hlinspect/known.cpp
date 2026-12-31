#include "known.hpp"

#include <algorithm>

#include "demo.hpp"
#include "filter.hpp"
#include "track.hpp"

namespace hli
{
	const char* const NO_DATA = "This demo has no data from hlinspect. Only demos that were recorded with hlinspect 1.2 or newer and hli_demo 1 have it.";

	namespace
	{
		bool radius_all = false;
		std::vector<game::Entity> radius_shown; // Scripted sequences in the game.

		KnownMonster WithRecord(const Monster& monster)
		{
			KnownMonster known{ monster };
			if (const auto record = track::Find(monster.entity)) {
				known.name = record->name;
				known.text = track::Label(*record);
				known.tracked = record->shown;
			} else {
				known.text = track::PlainLabel("", monster.classname, monster.targetname);
			}
			return known;
		}

		std::optional<Script> NearestScript(bool only_shown)
		{
			std::optional<Vec3> player;
			if (InDemo())
				player = demo::TheLevel().player;
			else if (const auto edict = game::Player())
				player = Vector3(edict->v.origin);
			std::optional<Script> nearest;
			float nearest_distance = 0;
			if (!player)
				return nearest;
			for (const auto& script : AllScripts()) {
				if (only_shown && !ShowsRadius(script))
					continue;
				auto offset = script.origin - *player;
				offset.z = 0;
				if (!nearest || offset.Length() < nearest_distance) {
					nearest = script;
					nearest_distance = offset.Length();
				}
			}
			return nearest;
		}
	}

	std::vector<KnownMonster> Everyone(const scene::Want& want)
	{
		std::vector<KnownMonster> all;
		if (InDemo()) {
			for (const auto& monster : demo::Monsters()) {
				all.push_back({ monster });
				auto& known = all.back();
				known.name = demo::Name(monster);
				known.text = demo::Label(monster);
				known.tracked = demo::IsTracked(monster);
			}
			return all;
		}
		for (const auto& monster : scene::Monsters(want))
			all.push_back(WithRecord(monster));
		return all;
	}

	std::optional<KnownMonster> Again(const KnownMonster& monster)
	{
		if (!InDemo()) {
			const auto now = scene::One(monster.entity, {});
			return now ? std::optional<KnownMonster>(WithRecord(*now)) : std::nullopt;
		}
		for (const auto& other : Everyone())
			if (other.Same(monster))
				return other;
		return std::nullopt;
	}

	bool ReadMind(KnownMonster& monster)
	{
		if (InDemo())
			return true;
		const auto now = scene::One(monster.entity, { true, false, false, false, true });
		if (!now)
			return false;
		const auto name = monster.name;
		static_cast<Monster&>(monster) = *now;
		monster.name = name;
		return true;
	}

	bool HiddenAsDead(const Monster& monster)
	{
		// 0 shows no dead monsters, 1 the ones that died while playing, 2 also the ones that the map places dead.
		const float level = api->cvar_float(plugin, cvars.dead);
		return filter::Matches("monster_*_dead", monster.classname) ? level < 2 : monster.dead && level < 1;
	}

	bool LeftOut(const KnownMonster& monster)
	{
		return filter::Excludes({ monster.classname, monster.targetname, monster.name });
	}

	bool HasText(const KnownMonster& monster)
	{
		// A monster that is tracked on its own is there also if a filter matches it.
		return monster.tracked || (On(cvars.track_all) && !HiddenAsDead(monster) && !LeftOut(monster));
	}

	void Track(const KnownMonster& monster, bool on)
	{
		if (InDemo())
			demo::Track(monster.id, on);
		else if (on)
			track::Add(monster.entity);
		else
			track::Hide(monster.entity);
	}

	void Rename(const KnownMonster& monster, const std::string& name)
	{
		if (InDemo())
			demo::Rename(monster.id, name);
		else
			track::Rename(monster.entity, name);
	}

	std::vector<Script> AllScripts()
	{
		return InDemo() ? demo::Scripts() : scene::Scripts();
	}

	bool AllRadius()
	{
		return radius_all;
	}

	void ShowAllRadius(bool on)
	{
		radius_all = on;
		if (on)
			return;
		radius_shown.clear();
		demo::Radius().clear();
	}

	bool ShowsRadius(const Script& script)
	{
		if (InDemo())
			return demo::Radius().count(script.id) != 0;
		return std::find(radius_shown.begin(), radius_shown.end(), script.entity) != radius_shown.end();
	}

	void ShowNearestRadius()
	{
		const auto script = NearestScript(false);
		if (!script) {
			Print("There are no scripted sequences.");
			return;
		}
		if (InDemo())
			demo::Radius().insert(script->id);
		else if (!ShowsRadius(*script))
			radius_shown.push_back(script->entity);
		Print("Showing the radius of " + std::to_string(script->index) + ": " + track::PlainLabel("", "scripted_sequence", script->targetname));
	}

	void HideNearestRadius()
	{
		const auto script = NearestScript(true);
		if (!script)
			return;
		demo::Radius().erase(script->id);
		radius_shown.erase(std::remove(radius_shown.begin(), radius_shown.end(), script->entity), radius_shown.end());
	}

	std::string Problem()
	{
		if (InDemo())
			return demo::HasData() ? "" : "This demo has no data from hlinspect.";
		return game::Player() ? "" : "There are no monsters to see on other servers.";
	}
}
