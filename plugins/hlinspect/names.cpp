// From HLInspect, and from monsters.h, squadmonster.h, apache.cpp and osprey.cpp in the Half-Life SDK.
// Licensed under the GNU GPL version 3. See LICENSE.txt.

#include "names.hpp"

#include <cstddef>
#include <iterator>
#include <map>

namespace hli
{
	namespace
	{
		const char* const STATES[] = { "None", "Idle", "Combat", "Alert", "Hunt", "Prone", "Script", "Playdead", "Dead" };

		// The tasks that all monsters have.
		const char* const TASKS[] = {
			"Invalid", "Wait", "WaitFaceEnemy", "WaitPvs", "SuggestState", "WalkToTarget", "RunToTarget", "MoveToTargetRange",
			"GetPathToEnemy", "GetPathToEnemyLkp", "GetPathToEnemyCorpse", "GetPathToLeader", "GetPathToSpot",
			"GetPathToTarget", "GetPathToHintnode", "GetPathToLastposition", "GetPathToBestsound", "GetPathToBestscent",
			"RunPath", "WalkPath", "StrafePath", "ClearMoveWait", "StoreLastposition", "ClearLastposition", "PlayActiveIdle",
			"FindHintnode", "ClearHintnode", "SmallFlinch", "FaceIdeal", "FaceRoute", "FaceEnemy", "FaceHintnode",
			"FaceTarget", "FaceLastposition", "RangeAttack1", "RangeAttack2", "MeleeAttack1", "MeleeAttack2", "Reload",
			"RangeAttack1Noturn", "RangeAttack2Noturn", "MeleeAttack1Noturn", "MeleeAttack2Noturn", "ReloadNoturn",
			"SpecialAttack1", "SpecialAttack2", "Crouch", "Stand", "Guard", "StepLeft", "StepRight", "StepForward",
			"StepBack", "DodgeLeft", "DodgeRight", "SoundAngry", "SoundDeath", "SetActivity", "SetSchedule",
			"SetFailSchedule", "ClearFailSchedule", "PlaySequence", "PlaySequenceFaceEnemy", "PlaySequenceFaceTarget",
			"SoundIdle", "SoundWake", "SoundPain", "SoundDie", "FindCoverFromBestSound", "FindCoverFromEnemy",
			"FindLateralCoverFromEnemy", "FindNodeCoverFromEnemy", "FindNearNodeCoverFromEnemy", "FindFarNodeCoverFromEnemy",
			"FindCoverFromOrigin", "Eat", "Die", "WaitForScript", "PlayScript", "EnableScript", "PlantOnScript", "FaceScript",
			"WaitRandom", "WaitIndefinite", "StopMoving", "TurnLeft", "TurnRight", "Remember", "Forget", "WaitForMovement",
		};

		const Flag SOUNDS[] = { { 1, "Combat" }, { 2, "World" }, { 4, "Player" }, { 8, "Carcass" }, { 16, "Meat" }, { 32, "Danger" },
			{ 64, "Garbage" } };

		const Flag FLAGS[] = { { 1, "Wait till seen" }, { 2, "Gag" }, { 4, "Monster clip" }, { 16, "Prisoner" }, { 64, "Wait until provoked" },
			{ 128, "Wait for script" }, { 256, "Pre-disaster" }, { 512, "Fade corpse" }, { 0x80000000, "Fall to ground" } };

		// The same number is something else for some monsters.
		const std::map<unsigned, std::string> TURRET = { { 32, "Autostart" }, { 64, "Start inactive" } };
		const std::map<unsigned, std::string> APACHE = { { 4, "Wait for trigger" }, { 8, "No wreckage" }, { 64, "Wait for trigger" } };
		const std::map<unsigned, std::string> OSPREY = { { 64, "Wait for trigger" } };
		const std::map<std::string, const std::map<unsigned, std::string>*> SPECIAL = {
			{ "monster_turret", &TURRET }, { "monster_miniturret", &TURRET }, { "monster_sentry", &TURRET },
			{ "monster_apache", &APACHE }, { "monster_blkop_apache", &APACHE },
			{ "monster_osprey", &OSPREY }, { "monster_blkop_osprey", &OSPREY },
		};

		constexpr int ALLY = 0x70;
		const std::map<std::string, int> SQUADS = {
			{ "monster_alien_controller", 0 }, { "monster_alien_grunt", 0 }, { "monster_alien_slave", 0 }, { "monster_vortigaunt", 0 },
			{ "monster_houndeye", 0 }, { "monster_human_grunt", 0 },
			// Opposing Force.
			{ "monster_alien_babyvoltigore", 0 }, { "monster_alien_voltigore", 0 }, { "monster_male_assassin", 0 }, { "monster_pitdrone", 0 },
			{ "monster_shocktrooper", 0 }, { "monster_human_grunt_ally", ALLY }, { "monster_human_medic_ally", ALLY },
			{ "monster_human_torch_ally", ALLY },
		};
	}

	std::string StateName(int state)
	{
		return state >= 0 && state < static_cast<int>(std::size(STATES)) ? STATES[state] : std::to_string(state);
	}

	std::string TaskName(int task)
	{
		return task >= 0 && task < static_cast<int>(std::size(TASKS)) ? TASKS[task] : "#" + std::to_string(task);
	}

	std::string SoundName(int kind)
	{
		std::string text;
		for (const auto& sound : SOUNDS)
			if (kind & sound.value)
				text += (text.empty() ? "" : " ") + sound.name;
		return text.empty() ? std::to_string(kind) : text;
	}

	std::vector<Flag> SpawnFlags(const std::string& classname, unsigned flags)
	{
		int further;
		const auto special = SPECIAL.find(classname);
		std::vector<Flag> set;
		for (int bit = 0; bit < 32; ++bit) {
			const unsigned value = 1u << bit;
			if (!(flags & value))
				continue;
			std::string name = value == 32 && CanBeInSquad(classname, further) ? "Squad leader" : "Unknown";
			for (const auto& flag : FLAGS)
				if (flag.value == value)
					name = flag.name;
			if (special != SPECIAL.end() && special->second->count(value))
				name = special->second->at(value);
			set.push_back({ value, name });
		}
		return set;
	}

	bool CanBeInSquad(const std::string& classname, int& further)
	{
		const auto found = SQUADS.find(classname);
		if (found == SQUADS.end())
			return false;
		further = found->second;
		return true;
	}
}
