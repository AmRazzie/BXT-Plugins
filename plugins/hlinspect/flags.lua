-- The names of the spawn flags of monsters, from monsters.h, squadmonster.h, apache.cpp and osprey.cpp in the Half-Life SDK.

local ALL = {
	{ 1, "Wait till seen" },
	{ 2, "Gag" },
	{ 4, "Monster clip" },
	{ 16, "Prisoner" },
	{ 128, "Wait for script" },
	{ 256, "Pre-disaster" },
	{ 512, "Fade corpse" },
	{ 0x80000000, "Fall to ground" },
}

local TURRET = { [32] = "Autostart", [64] = "Start inactive" }
local HELICOPTER = { [64] = "Wait for trigger" }
-- The same number is something else for some monsters.
local SPECIAL = {
	monster_turret = TURRET,
	monster_miniturret = TURRET,
	monster_sentry = TURRET,
	monster_apache = { [4] = "Wait for trigger", [8] = "No wreckage", [64] = "Wait for trigger" },
	monster_osprey = HELICOPTER,
	monster_blkop_osprey = HELICOPTER,
	monster_blkop_apache = { [4] = "Wait for trigger", [8] = "No wreckage", [64] = "Wait for trigger" },
}

local flags = {}

-- Monsters that can be in a squad. The number is how much further their squad is in the memory of Opposing Force.
flags.SQUADS = {
	monster_alien_controller = 0,
	monster_alien_grunt = 0,
	monster_alien_slave = 0,
	monster_vortigaunt = 0,
	monster_houndeye = 0,
	monster_human_grunt = 0,
	-- Opposing Force.
	monster_alien_babyvoltigore = 0,
	monster_alien_voltigore = 0,
	monster_male_assassin = 0,
	monster_pitdrone = 0,
	monster_shocktrooper = 0,
	monster_human_grunt_ally = 0x70,
	monster_human_medic_ally = 0x70,
	monster_human_torch_ally = 0x70,
}

-- The flags that are set, from the smallest, as tables with value and name.
function flags.names(classname, value)
	local special = SPECIAL[classname] or {}
	local common = {}
	for _, entry in ALL do
		common[entry[1]] = entry[2]
	end
	common[32] = if flags.SQUADS[classname] then "Squad leader" else nil
	common[64] = "Wait until provoked"

	local list = {}
	for bit = 0, 31 do
		local flag = 2 ^ bit
		if bit32.btest(value, flag) then
			table.insert(list, { value = flag, name = special[flag] or common[flag] or "Unknown" })
		end
	end
	return list
end

return flags
