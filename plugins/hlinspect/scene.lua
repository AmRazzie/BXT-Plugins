-- What the plugin shows, as plain tables. They come from the running game here, and from a demo in demo.lua.
--
-- Monster: id, index, classname, targetname, origin, angles, mins, maxs, dead, and if the plugin knows this version of the game,
-- also state, schedule, task, task_data, route, script (origin of its scripted sequence), interruptible, pvs and sound (origin
-- of the sound that it hears). Also spawnflags, leader (index of the leader of its squad) and nihilanth.
-- Script: id, index, targetname, origin, interruptible, radius.

local game = require("game")

local STATE_NONE, STATE_COMBAT, STATE_PRONE, STATE_DEAD = 0, 2, 5, 8

local scene = {}

function scene.is_dead(entity)
	return (entity.deadflag or 0) ~= 0
end

-- The want table has what's needed, because reading everything takes longer: mind, route, script, sound and squad.
local function monster_from(entity, want, sound_position)
	local origin = entity.origin
	if not origin then
		return nil
	end
	local result = {
		id = entity.index, index = entity.index, entity = entity,
		classname = entity.classname or "", targetname = entity.targetname,
		origin = origin, mins = entity.mins, maxs = entity.maxs, dead = scene.is_dead(entity),
	}
	result.spawnflags = entity.spawnflags
	if want.squad then
		local leader = game.leader(entity)
		result.leader = if leader then leader.index else nil
	end
	if want.mind then
		result.nihilanth = game.nihilanth(entity)
	end
	local monster = if want.mind or want.route or want.script or want.sound then game.monster(entity) else nil
	if not monster then
		return result
	end

	local state = monster.state
	result.state = state
	if want.mind then
		result.angles = entity.angles
		result.schedule, result.task, result.task_data = game.schedule(monster)
		result.interruptible = game.script(monster.cine)
		result.pvs = bxt.in_pvs(entity)
	end
	if want.route then
		result.route = game.route(monster)
	end
	if want.script and monster.cine ~= 0 then
		local script = bxt.entity_from_address(monster.cine)
		result.script = if script then script.origin else nil
	end
	if want.sound and state ~= STATE_DEAD and state ~= STATE_NONE and state ~= STATE_PRONE then
		-- The other monsters don't listen, and the first sound in their list would be wrong.
		if state == STATE_COMBAT or bxt.in_pvs(entity) then
			result.sound = sound_position(monster.audible)
		end
	end
	return result
end

function scene.monsters(want)
	local list = {}
	local sound_position = if want.sound then game.sound_positions() else nil
	for _, entity in bxt.entities("monster_*") do
		table.insert(list, monster_from(entity, want, sound_position))
	end
	return list
end

-- One monster with what the text next to it needs.
function scene.monster(entity)
	return monster_from(entity, { mind = true, squad = true }, nil)
end

-- Only the number of its state, which is faster.
function scene.state(entity)
	local monster = game.monster(entity)
	return if monster then monster.state else nil
end

function scene.scripts()
	local list = {}
	for _, entity in bxt.entities("scripted_sequence") do
		local interruptible, radius = game.script(entity.private_data)
		table.insert(list, {
			id = entity.index, index = entity.index, entity = entity, targetname = entity.targetname, origin = entity.origin,
			interruptible = interruptible, radius = radius,
		})
	end
	return list
end

-- The things in the way of the links between the nodes, as pairs of corners.
function scene.node_boxes(graph)
	local corners = {}
	for _, entity in graph.entities do
		if entity.valid then
			local origin = entity.origin
			table.insert(corners, origin + entity.mins)
			table.insert(corners, origin + entity.maxs)
		end
	end
	return corners
end

function scene.bigmomma()
	local list = {}
	for _, entity in bxt.entities("info_bigmomma*") do
		table.insert(list, entity.origin)
	end
	return list
end

return scene
