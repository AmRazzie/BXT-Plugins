-- Ground Entity Manipulation: the check of the current setup, and the finder for the setup save.
--
-- While the player is stuck, pmove->onground keeps its old value, also after loading another save. It's a slot in the
-- physents list, and the entity number in that slot becomes the ground entity. Slots that aren't in use keep their old
-- numbers. So the setup save needs an entity to stand on
--  * with the same number as the pusher in the stuck save, in a slot that isn't in use there, or
--  * in the slot that the pusher itself has in the stuck save.

local push = require("push")

local FL_ONGROUND = 512
local SOLID_BBOX = 2

local check_enabled = bxt.cvar("bxt_hud_gem_check", "0")
local check_offset = bxt.cvar("bxt_hud_gem_check_offset", "")
local check_anchor = bxt.cvar("bxt_hud_gem_check_anchor", "0 0")

local finder_enabled = bxt.cvar("bxt_hud_gem_finder", "0")
local finder_offset = bxt.cvar("bxt_hud_gem_finder_offset", "")
local finder_anchor = bxt.cvar("bxt_hud_gem_finder_anchor", "0 0")

-- What bxt_gem_mark found. They are variables so that they are remembered, and can be typed by hand.
local targets = bxt.cvar("bxt_gem_targets", "")
local min_slot = bxt.cvar("bxt_gem_min_slot", "0")
local target_slots = bxt.cvar("bxt_gem_target_slots", "")

local STUCK_TIME = 0.1 -- Seconds after the last "stuck" event.
local REFRESH_TIME = 0.25 -- Going through all entities in every frame would be slow.
local STAND_CHECKS = 2 -- Entities in one refresh that are checked for a place to stand on.
local MAX_IDLE_LINES = 20

-- Pushers that never move.
local STATIC = {
	func_wall = true,
	func_wall_toggle = true,
	func_breakable = true,
	func_conveyor = true,
	func_illusionary = true,
	func_healthcharger = true,
	func_recharge = true,
	func_monsterclip = true,
	button_target = true,
}

-- The game doesn't save these, so loading a save removes them from the list.
local NOT_SAVED = { soundent = true, bodyque = true, gib = true }

local setup = {}

local function describe(entity)
	local line = `{entity.index} {entity.classname or ""}`
	if entity.targetname then
		line ..= " - " .. entity.targetname
	end
	return line
end

local function numbers_in(text)
	local list = {}
	for number in string.gmatch(text, "%d+") do
		table.insert(list, tonumber(number))
	end
	return list
end

-- Loading a save creates the entities again without gaps in the numbers. Returns the numbers they will probably have.
local function numbers_after_load()
	local entities = {}
	for _, entity in bxt.entities({ min = 2 }) do
		if not NOT_SAVED[entity.classname or ""] then
			table.insert(entities, entity)
		end
	end
	table.sort(entities, function(a, b)
		return a.index < b.index
	end)

	local after, by_number = {}, {}
	for i, entity in entities do
		after[entity.index] = i + 1
		by_number[i + 1] = entity
	end
	return after, by_number, entities
end

-- Setup check.

local stuck_time = nil

function setup.on_stuck()
	stuck_time = bxt.time()
end

local function is_stuck()
	-- The time goes back when a save is loaded.
	return stuck_time ~= nil and math.abs(bxt.time() - stuck_time) <= STUCK_TIME
end

local function check_lines(player, move, frametime, use_limit)
	local lines = {}
	local problem = nil
	local function fail(text)
		problem = problem or text
	end

	local stuck = is_stuck()
	table.insert(lines, `Stuck: {if stuck then "yes" else "no"}`)
	if not stuck then
		fail("you aren't stuck")
	end

	local slot = move.on_ground
	if slot < 0 then
		table.insert(lines, "Slot: none, in the air")
	else
		local state = if slot < move.count then "in use" else "stale"
		table.insert(lines, `Slot: {slot} ({state}, {move.count} in use)`)
	end

	local ground = player.groundentity
	if bit32.band(player.flags or 0, FL_ONGROUND) == 0 then
		fail("you aren't on the ground")
	end
	if not ground or not ground.valid then
		table.insert(lines, "Ground entity: none")
		fail("no ground entity")
	elseif ground.index == 0 then
		table.insert(lines, "Ground entity: 0 world")
		fail("the ground entity is the world")
	else
		table.insert(lines, "Ground entity: " .. describe(ground))

		local movement = push.movement(ground)
		if not push.is_pusher(ground) then
			table.insert(lines, "Pusher: no")
			fail("the ground entity can't push")
		elseif not movement then
			table.insert(lines, "Pusher: yes, not moving")
			fail("the pusher isn't moving")
		else
			table.insert(lines, `Pusher: yes, {if movement == "rotating" then "rotating" else "moving in a straight line"}`)
		end

		if movement == "rotating" then
			local time = if use_limit then math.min(frametime, push.time_left(ground)) else frametime
			local trace = push.rotate(player, { pos = ground.origin, ang = ground.angles, avel = ground.avelocity }, time)
			local line = string.format("Push: %.2f units in %g s", vector.magnitude(trace.push), time)
			if stuck then
				line ..= if push.gets_out(player, trace) then ", gets you out" else ", still stuck after it"
			end
			table.insert(lines, line)
		end
	end

	table.insert(lines, 1, if problem then `GEM: not ready, {problem}` else "GEM: ready")
	return lines
end

-- Marking the pushers at the place where the player gets stuck.

local results = nil -- From the last refresh of the finder.

bxt.command("bxt_gem_mark", function(...)
	local player, move = bxt.player_entity(), bxt.move()
	if not player or not move then
		bxt.print("bxt_gem_mark works only in a game that runs on this computer.")
		return
	end

	local after, _, entities = numbers_after_load()
	local marked, idle = {}, {}
	if select("#", ...) > 0 then
		for _, text in { ... } do
			local number = tonumber(text)
			local entity = number and bxt.entity(number)
			if not entity or not entity.valid or not after[entity.index] then
				bxt.print(`There's no entity {text} that could be marked. Usage: bxt_gem_mark [numbers]`)
				return
			end
			if not push.is_pusher(entity) then
				bxt.print(`{describe(entity)} can't push you.`)
				return
			end
			table.insert(marked, entity)
		end
	else
		for _, entity in entities do
			if push.movement(entity) then
				table.insert(marked, entity)
			elseif push.is_pusher(entity) and not STATIC[entity.classname or ""] then
				table.insert(idle, entity)
			end
		end
	end

	if #marked > 0 then
		local numbers, is_marked = {}, {}
		bxt.print("Marked for the finder:")
		for _, entity in marked do
			local number = after[entity.index]
			table.insert(numbers, number)
			is_marked[entity.index] = true
			bxt.print("  " .. describe(entity) .. (if number ~= entity.index then `, probably {number} after loading a save` else ""))
		end

		local slots = {}
		for _, physent in move.physents do
			if physent.index > 0 and physent.active and is_marked[physent.info] then
				table.insert(slots, physent.index)
			end
		end

		targets:set(table.concat(numbers, " "))
		min_slot:set(tostring(move.count))
		target_slots:set(table.concat(slots, " "))
		results = nil
		bxt.print(`{move.count} slots are in use here, so the setup save needs slot {move.count} or higher.`)
		if #slots > 0 then
			bxt.print(`Any entity in slot {table.concat(slots, " or ")} works too.`)
		end
		if not is_stuck() then
			bxt.print("You aren't stuck now. The slots are right only if you get stuck at this place.")
		end
	else
		bxt.print("No entity is moving now, so the marks weren't changed.")
	end

	if #idle > 0 then
		bxt.print("These aren't moving now. To mark them, run bxt_gem_mark with their numbers:")
		for i = 1, math.min(#idle, MAX_IDLE_LINES) do
			bxt.print("  " .. describe(idle[i]))
		end
		if #idle > MAX_IDLE_LINES then
			bxt.print(`  and {#idle - MAX_IDLE_LINES} more`)
		end
	end
end)

-- Finder.

local refreshed = nil
local stands = {} -- Places to stand on, by entity number.

-- Where the player could stand on the entity: a point at the feet, or false. Tries a few places also at the edges,
-- because often only a part of the entity sticks out of a wall.
local function find_stand(entity)
	local mins, maxs = entity.absmin, entity.absmax
	for _, hull in { { name = "stand", feet = 36 }, { name = "duck", feet = 18 } } do
		for _, i in { 0.5, 0.25, 0.75, 0, 1 } do
			for _, j in { 0.5, 0.25, 0.75, 0, 1 } do
				local x = mins.x - 12 + (maxs.x - mins.x + 24) * i
				local y = mins.y - 12 + (maxs.y - mins.y + 24) * j
				local tr = bxt.trace(
					vector.create(x, y, maxs.z + hull.feet + 2),
					vector.create(x, y, mins.z + hull.feet),
					{ hull = hull.name }
				)
				if
					tr
					and not tr.start_solid
					and tr.fraction < 1
					and tr.normal.z >= 0.7
					and tr.entity
					and tr.entity.index == entity.index
				then
					return tr.endpos - vector.create(0, 0, hull.feet)
				end
			end
		end
	end
	return false
end

-- nil if it hasn't been checked yet.
local function stand_of(entity, budget)
	local known = stands[entity.index]
	if known and known.classname == entity.classname and known.absmin == entity.absmin and known.absmax == entity.absmax then
		return known.point
	end
	if budget.left <= 0 then
		-- An old place is better than none for an entity that moves.
		return if known and known.classname == entity.classname then known.point else nil
	end
	budget.left -= 1
	local point = find_stand(entity)
	stands[entity.index] = { classname = entity.classname, absmin = entity.absmin, absmax = entity.absmax, point = point }
	return point
end

local function distance_to(entity, point)
	local nearest = vector.min(vector.max(point, entity.absmin), entity.absmax)
	return vector.magnitude(nearest - point)
end

local function can_be_ground(entity)
	return (entity.solid or 0) >= SOLID_BBOX
end

local RANK = { good = 1, slot = 2, far = 3, unknown = 4, bad = 5 }

local function find(budget)
	local player, move = bxt.player_entity(), bxt.move()
	if not player or not move then
		return nil
	end

	local after, by_number = numbers_after_load()
	local needed = min_slot:int()
	local slot_of, entity_in = {}, {}
	for _, physent in move.physents do
		if physent.index > 0 and physent.active then
			slot_of[physent.info] = physent.index
			entity_in[physent.index] = physent.entity
		end
	end

	local found, seen = {}, {}
	local function add(entity, slot, slot_works, number)
		if seen[entity.index] then
			return
		end
		seen[entity.index] = true

		local entry = { entity = entity, slot = slot, number = number, distance = distance_to(entity, player.origin) }
		if not can_be_ground(entity) then
			entry.state, entry.text = "bad", "not solid"
		else
			entry.stand = stand_of(entity, budget)
			if slot and slot == move.on_ground and slot_works then
				entry.state, entry.text = "good", `slot {slot}, you're standing on it, save here`
			elseif entry.stand == false then
				entry.state, entry.text = "bad", "found no place to stand on"
			elseif entry.stand == nil then
				entry.state, entry.text = "unknown", "checking"
			elseif not slot then
				entry.state, entry.text = "far", string.format("%.0f units away, go closer to see its slot", entry.distance)
			elseif slot_works then
				entry.state, entry.text = "good", `slot {slot} works, stand on it`
			else
				entry.state, entry.text = "slot", `slot {slot} is too low here, needs {needed}`
			end
		end
		if number and number ~= entity.index then
			entry.text ..= `, probably {number} after loading`
		end
		table.insert(found, entry)
	end

	-- Entities in the pusher's own slot first, because their number doesn't matter.
	for _, slot in numbers_in(target_slots:string()) do
		local entity = entity_in[slot]
		if entity and entity.index > 1 then
			add(entity, slot, true, after[entity.index])
		end
	end
	for _, number in numbers_in(targets:string()) do
		local entity = by_number[number]
		if entity then
			local slot = slot_of[entity.index]
			add(entity, slot, slot ~= nil and slot >= needed, number)
		end
	end

	table.sort(found, function(a, b)
		if a.state ~= b.state then
			return RANK[a.state] < RANK[b.state]
		end
		if a.distance ~= b.distance then
			return a.distance < b.distance
		end
		return a.entity.index < b.entity.index
	end)
	return found
end

local function refresh()
	local now = bxt.time()
	if not results or not refreshed or math.abs(now - refreshed) >= REFRESH_TIME then
		refreshed = now
		results = find({ left = STAND_CHECKS })
	end
	return results
end

local function has_marks()
	return targets:string() ~= "" or target_slots:string() ~= ""
end

bxt.command("bxt_gem_find", function()
	if not has_marks() then
		bxt.print("Nothing is marked. Go to the place where you get stuck and run bxt_gem_mark.")
		return
	end
	local found = find({ left = 40 })
	if not found then
		bxt.print("bxt_gem_find works only in a game that runs on this computer.")
		return
	end
	bxt.print(`Looking for {targets:string()}, slot {min_slot:int()} or higher:`)
	for _, entry in found do
		bxt.print(`  {describe(entry.entity)}: {entry.text}`)
	end
	if #found == 0 then
		bxt.print("  No entity in this map has a number that works.")
	end
end)

local function finder_lines()
	if not has_marks() then
		return { "GEM finder: nothing marked, run bxt_gem_mark where you get stuck" }
	end

	local lines = { `GEM finder: {targets:string()}, slot {min_slot:int()} or higher` }
	local found = refresh()
	for _, entry in found or {} do
		if entry.state ~= "bad" and entry.entity.valid then
			table.insert(lines, `{describe(entry.entity)}: {entry.text}`)
		end
	end
	if #lines == 1 then
		table.insert(lines, "Nothing to stand on in this map")
	end
	return lines
end

-- Called from the events in main.lua.

function setup.on_map()
	stuck_time = nil
	results = nil
	stands = {}
end

function setup.draw_hud(hud, place, frametime, use_limit)
	if check_enabled:bool() then
		local player, move = bxt.player_entity(), bxt.move()
		if player and move then
			local x, y = place(hud, check_offset:string(), check_anchor:string())
			hud:list(x, y, check_lines(player, move, frametime, use_limit))
		end
	end
	if finder_enabled:bool() and bxt.player_entity() then
		local x, y = place(hud, finder_offset:string(), finder_anchor:string())
		hud:list(x, y, finder_lines())
	end
end

function setup.draw_world(world)
	if finder_enabled:int() < 2 or not has_marks() then
		return
	end
	for _, entry in refresh() or {} do
		local entity = entry.entity
		if entry.state ~= "bad" and entity.valid then
			world:mode("color")
			if entry.state == "good" then
				world:color(0, 255, 0)
			else
				world:color(255, 200, 0)
			end
			world:wirebox(entity.absmin, entity.absmax)
			if entry.stand then
				world:line(entry.stand, entry.stand + vector.create(0, 0, 72))
			end
		end
	end
end

return setup
