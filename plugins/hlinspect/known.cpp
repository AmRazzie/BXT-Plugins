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

		bool IsTracked(const KnownMonster& monster)
		{
			if (monster.choice != Choice::NONE)
				return monster.choice == Choice::TRACKED;
			return TrackedByType(monster) || (On(cvars.track_all) && !HiddenAsDead(monster)
				&& !filter::left_out.Matches({ monster.classname, monster.targetname, monster.name }));
		}

		KnownMonster WithRecord(const Monster& monster)
		{
			KnownMonster known{ monster };
			if (const auto record = track::Find(monster.entity)) {
				known.name = record->name;
				known.text = track::Label(*record);
				known.choice = record->choice;
			} else {
				known.text = track::PlainLabel("", monster.classname, monster.targetname);
			}
			known.tracked = IsTracked(known);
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
				known.choice = demo::ChoiceFor(monster);
				known.tracked = IsTracked(known);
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

	bool TrackedByType(const Monster& monster)
	{
		if (!filter::types.Matches({ monster.classname, monster.targetname, monster.name }))
			return false;
		// Who tracks one of the types that are always dead wants to see it.
		return !HiddenAsDead(monster) || (filter::Matches("monster_*_dead", monster.classname) && filter::types.Has(monster.classname));
	}

	void Track(const KnownMonster& monster, bool on)
	{
		const auto choose = [&](Choice choice) {
			if (InDemo())
				demo::Choose(monster.id, choice);
			else
				track::Choose(monster.entity, choice);
		};
		choose(on ? Choice::TRACKED : Choice::NONE);
		// It can still be there because of its type, or because all are.
		const auto now = on ? std::nullopt : Again(monster);
		if (now && now->tracked)
			choose(Choice::HIDDEN);
	}

	void TrackType(const std::string& type, bool on)
	{
		const bool all = On(cvars.track_all);
		if (on) {
			if (all)
				filter::left_out.Remove(type);
			// Another filter with * can still leave it out.
			if (!all || filter::left_out.Matches({ type }))
				filter::types.Add(type);
		} else if (all) {
			filter::types.RemoveMatching(type);
			filter::left_out.Add(type);
		} else {
			filter::types.Remove(type);
		}
		if (InDemo())
			demo::ForgetChoices(type, on);
		else
			track::ForgetChoices(type, on);
	}

	bool IsTypeTracked(const std::string& classname)
	{
		return filter::types.Matches({ classname }) || (On(cvars.track_all) && !filter::left_out.Matches({ classname }));
	}

	void StopTracking()
	{
		Set(cvars.track_all, "0");
		filter::types.Clear();
		if (InDemo())
			demo::ForgetChoices();
		else
			track::ForgetChoices();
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
