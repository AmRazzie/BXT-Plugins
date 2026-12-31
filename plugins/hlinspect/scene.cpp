// From HLInspect, licensed under the GNU GPL version 3. See LICENSE.txt.

#include "scene.hpp"

#include "smooth.hpp"

namespace hli::scene
{
	namespace
	{
		enum State { NONE = 0, COMBAT = 2, PRONE = 5, DEAD = 8 };

		Monster From(const game::Entity& entity, const edict_t& edict, const Want& want, const std::vector<Vec3>& sounds)
		{
			const auto& v = edict.v;
			Monster monster;
			monster.id = monster.index = entity.index;
			monster.entity = entity;
			monster.classname = game::String(v.classname);
			monster.targetname = game::String(v.targetname);
			monster.origin = Vector3(v.origin);
			monster.mins = Vector3(v.mins);
			monster.maxs = Vector3(v.maxs);
			monster.dead = v.deadflag != DEAD_NO;
			monster.spawnflags = static_cast<unsigned>(v.spawnflags);
			monster.step = smooth::Step(v.movetype, v.animtime);
			if (want.squad)
				if (const auto leader = game::Leader(edict))
					monster.leader = leader->index;
			if (want.mind)
				monster.nihilanth = game::ReadNihilanth(edict);
			if (!want.mind && !want.route && !want.script && !want.sound)
				return monster;
			const auto mind = game::Think(edict);
			if (!mind)
				return monster;

			monster.state = mind->state;
			if (want.mind) {
				monster.angles = Vector3(v.angles);
				if (const auto schedule = game::ScheduleOf(*mind)) {
					monster.schedule = schedule->name;
					monster.task = schedule->task;
					monster.task_data = schedule->data;
				}
				if (const auto script = game::ScriptAt(mind->cine))
					monster.interruptible = script->interruptible;
				monster.pvs = game::InPvs(edict);
			}
			if (want.route)
				monster.route = game::Route(*mind, monster.origin);
			if (want.script)
				if (const auto script = game::FromClass(mind->cine))
					if (const auto place = script->Get())
						monster.script = Vector3(place->v.origin);
			// The other monsters don't listen, and the first sound in their list would be wrong.
			if (want.sound && mind->audible >= 0 && mind->audible < static_cast<int>(sounds.size()) && mind->state != DEAD
				&& mind->state != NONE && mind->state != PRONE && (mind->state == COMBAT || game::InPvs(edict)))
				monster.sound = sounds[mind->audible];
			return monster;
		}
	}

	std::vector<Monster> Monsters(const Want& want)
	{
		std::vector<Monster> all;
		const auto sounds = want.sound ? game::SoundPlaces() : std::vector<Vec3>();
		for (const auto& entity : game::Find("monster_*"))
			if (const auto edict = entity.Get())
				all.push_back(From(entity, *edict, want, sounds));
		return all;
	}

	std::optional<Monster> One(const game::Entity& entity, const Want& want)
	{
		const auto edict = entity.Get();
		if (!edict)
			return std::nullopt;
		return From(entity, *edict, want, want.sound ? game::SoundPlaces() : std::vector<Vec3>());
	}

	std::vector<Script> Scripts()
	{
		std::vector<Script> all;
		for (const auto& entity : game::Find("scripted_sequence")) {
			const auto edict = entity.Get();
			if (!edict)
				continue;
			Script script;
			script.id = script.index = entity.index;
			script.entity = entity;
			script.targetname = game::String(edict->v.targetname);
			script.origin = Vector3(edict->v.origin);
			if (const auto details = game::ScriptAt(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(edict->pvPrivateData)))) {
				script.interruptible = details->interruptible;
				script.radius = details->radius;
			}
			all.push_back(script);
		}
		return all;
	}

	std::vector<Vec3> NodeBoxes(const game::Graph& graph)
	{
		std::vector<Vec3> corners;
		for (const auto& entity : graph.blockers)
			if (const auto edict = entity.Get()) {
				const auto origin = Vector3(edict->v.origin);
				corners.push_back(origin + Vector3(edict->v.mins));
				corners.push_back(origin + Vector3(edict->v.maxs));
			}
		return corners;
	}

	std::vector<Vec3> BigMomma()
	{
		std::vector<Vec3> all;
		for (const auto& entity : game::Find("info_bigmomma*"))
			if (const auto edict = entity.Get())
				all.push_back(Vector3(edict->v.origin));
		return all;
	}
}
