-- HLInspect as a plugin: shows what the monsters are doing and why.
-- Original: https://github.com/hobokenn/hlinspect
--
-- HLInspect is licensed under the GNU GPL version 3, and so is this port. See LICENSE.txt.

local demo = require("demo")
local game = require("game")
local scene = require("scene")
local TASKS = require("tasks")
local track = require("track")

local SOUND_NAMES = {
	{ 1, "Combat" }, { 2, "World" }, { 4, "Player" }, { 8, "Carcass" }, { 16, "Meat" }, { 32, "Danger" }, { 64, "Garbage" },
}

local nodes = bxt.cvar("hli_nodes", "0")
local node_links = bxt.cvar("hli_node_links", "1")
local cine = bxt.cvar("hli_cine", "0")
local cine_possess = bxt.cvar("hli_cine_possess", "1")
-- These don't have a variable in the original, where they are always on.
local routes = bxt.cvar("hli_routes", "0")
local bbox = bxt.cvar("hli_bbox", "0")
local sounds = bxt.cvar("hli_sounds", "0")
local sound_links = bxt.cvar("hli_sound_links", "0")
local bigmomma = bxt.cvar("hli_bigmomma", "0")

local radius_all = false
local radius_shown = {} -- Scripted sequences with their radius, by index.

local function number_or_none(value)
	return if value then string.format("%g", value) else "?"
end

local function in_demo()
	return bxt.demo.playing()
end

-- By id. The entities of the last level are gone.
local function shown_radius()
	if in_demo() then
		return demo.radius()
	end
	for index, entity in radius_shown do
		if not entity.valid then
			radius_shown[index] = nil
		end
	end
	return radius_shown
end

-- HUD.

local function draw_sounds(hud)
	for _, sound in if in_demo() then demo.level().sounds or {} else game.sounds() do
		local x, y = bxt.to_screen(sound.origin)
		if x then
			local names = {}
			for _, entry in SOUND_NAMES do
				if bit32.btest(sound.kind, entry[1]) then
					table.insert(names, entry[2])
				end
			end
			hud:text(x, y, if #names > 0 then table.concat(names, " ") else tostring(sound.kind), 255, 180, 30)
		end
	end
end

local function draw_monster(hud, monster, label)
	local x, y = bxt.to_screen(monster.origin)
	if not x or not monster.state then
		return
	end

	local function line(text, r, g, b)
		hud:text(x, y, text, r or 255, g or 180, b or 30)
		y += hud.line_height
	end

	line(label, 255, 255, 255)
	line("State: " .. (game.STATES[monster.state] or tostring(monster.state)), 0, 255, 0)
	if monster.schedule then
		line("Schedule: " .. monster.schedule)
	end
	if monster.task then
		line(`Task: {TASKS[monster.task + 1] or "#" .. monster.task} ({number_or_none(monster.task_data)})`)
	end

	local angles, origin = monster.angles, monster.origin
	if angles then
		line(string.format("%g %g", angles.x, angles.y))
	end
	line(string.format("%g %g %g", origin.x, origin.y, origin.z))

	if monster.interruptible ~= nil then
		line(if monster.interruptible then "Interruptible" else "Uninterruptible")
	end
	line(if monster.pvs then "In PVS" else "Not in PVS", 255, 255, 0)
end

-- In a demo there are no entities to aim at, and the picture can be from any camera. So this finds the monster that is in the
-- middle of the screen, and calls the function with it, or with nil.
local pick

local function monster_in_middle(hud)
	local middle_x, middle_y = hud.width / 2, hud.height / 2
	local margin = hud.height / 50
	local best, best_height = nil, 0
	for _, monster in demo.monsters() do
		local left, right, top, bottom = math.huge, -math.huge, math.huge, -math.huge
		for corner = 0, 7 do
			local offset = vector.create(
				if bit32.btest(corner, 1) then monster.maxs.x else monster.mins.x,
				if bit32.btest(corner, 2) then monster.maxs.y else monster.mins.y,
				if bit32.btest(corner, 4) then monster.maxs.z else monster.mins.z
			)
			local x, y = bxt.to_screen(monster.origin + offset)
			if not x then
				left = math.huge
				break
			end
			left, right = math.min(left, x), math.max(right, x)
			top, bottom = math.min(top, y), math.max(bottom, y)
		end
		local inside = left - margin <= middle_x and middle_x <= right + margin
			and top - margin <= middle_y and middle_y <= bottom + margin
		-- The largest one is usually the closest.
		if inside and bottom - top >= best_height then
			best, best_height = monster, bottom - top
		end
	end
	return best
end

-- What belongs to places in the level. Cameras show other views of it, and then this is drawn once for each of them.
local function draw_labels(hud)
	if in_demo() then
		for _, monster in demo.tracked() do
			draw_monster(hud, monster, demo.label(monster))
		end
	else
		for _, record in track.all() do
			local monster = if record.entity then scene.monster(record.entity) else nil
			if monster then
				draw_monster(hud, monster, track.label(record))
			end
		end
	end
	if sounds:bool() then
		draw_sounds(hud)
	end
end

-- Only once in a frame, also with several views.
bxt.on("hud", function(hud)
	if in_demo() then
		if pick then
			local found = pick
			pick = nil
			found(monster_in_middle(hud))
		end
	else
		pick = nil
		track.update()
	end
	-- Before API 8 there's no event for them.
	if bxt.api < 8 then
		draw_labels(hud)
	end
end)

if bxt.api >= 8 then
	bxt.on("labels", draw_labels)
end

-- World.

local function draw_nodes(world)
	local all_nodes, links, boxes
	if in_demo() then
		local level = demo.level()
		all_nodes, links, boxes = level.nodes or {}, level.links, level.boxes or {}
	else
		local graph = game.graph()
		all_nodes, links = graph.nodes, graph.links
		boxes = if node_links:bool() then scene.node_boxes(graph) else {}
	end

	world:color(255, 0, 255, 51)
	for _, origin in all_nodes do
		world:pyramid(origin, 10, 20)
	end

	if node_links:bool() then
		if links then
			world:lines(links)
		end
		for i = 1, #boxes - 1, 2 do
			world:box(boxes[i], boxes[i + 1])
		end
	end
end

local function draw_scripts(world)
	local shown = shown_radius()
	world:color(255, 0, 0, 51)
	for _, script in if in_demo() then demo.scripts() else scene.scripts() do
		local origin = script.origin
		if script.interruptible then
			-- Upside down.
			world:pyramid(origin + vector.create(0, 0, 20), 10, -20)
		else
			world:pyramid(origin, 10, 20)
		end
		if script.radius and (radius_all or shown[script.id]) then
			world:sphere(origin, script.radius)
		end
	end
end

local function draw_monsters(world)
	local want = { route = routes:bool(), script = cine:bool() and cine_possess:bool(), sound = sound_links:bool() }
	local route_lines, script_lines, sound_lines = {}, {}, {}

	for _, monster in if in_demo() then demo.monsters() else scene.monsters(want) do
		local origin = monster.origin
		if bbox:bool() then
			-- These are more accurate than absmin and absmax, for example for alien grunts.
			world:color(0, 255, 0)
			world:line_width(1)
			world:wirebox(origin + monster.mins, origin + monster.maxs)
		end
		if want.route and monster.route then
			local route = monster.route
			for i = 2, #route do
				table.insert(route_lines, route[i - 1])
				table.insert(route_lines, route[i])
			end
		end
		if want.script and monster.script then
			table.insert(script_lines, monster.script)
			table.insert(script_lines, origin)
		end
		if want.sound and monster.sound then
			table.insert(sound_lines, origin)
			table.insert(sound_lines, monster.sound)
		end
	end

	world:line_width(4)
	world:color(0, 255, 0)
	world:lines(route_lines)
	world:color(255, 0, 0)
	world:lines(script_lines)
	world:line_width(3)
	world:color(128, 204, 255)
	world:lines(sound_lines)
	world:line_width(1)
end

bxt.on("world", function(world)
	if nodes:bool() then
		draw_nodes(world)
	end
	if cine:bool() then
		draw_scripts(world)
	end
	if routes:bool() or bbox:bool() or sound_links:bool() or (cine:bool() and cine_possess:bool()) then
		draw_monsters(world)
	end
	if bigmomma:bool() then
		world:color(204, 102, 179)
		for _, origin in if in_demo() then demo.level().bigmomma or {} else scene.bigmomma() do
			world:pyramid(origin, 50, 100)
		end
	end
end)

bxt.on("map", function()
	game.forget_graph()
	track.loaded()
end)

-- Commands.

local NO_DATA = "This demo has no data from hlinspect. Only demos that were recorded with hlinspect 1.2 or newer and hli_demo 1 have it."

-- Returns whether a demo without data is playing, and says so.
local function no_data()
	if in_demo() and not demo.has_data() then
		bxt.print(NO_DATA)
		return true
	end
	return false
end

local function pick_in_demo(name)
	pick = function(monster)
		if not monster then
			bxt.print("Aim at a monster.")
			return
		end
		demo.track(monster, name)
		bxt.print(`Tracking {monster.index}: {demo.label(monster)}`)
	end
end

local function aimed_monster()
	local origin, angles = bxt.view()
	local trace = bxt.trace(origin, origin + bxt.angle_vectors(angles) * 8192)
	local entity = trace and trace.entity
	if not entity or string.sub(entity.classname or "", 1, 8) ~= "monster_" then
		bxt.print("Aim at a monster.")
		return nil
	end
	return entity
end

bxt.command("hli_npc_track_add", function()
	if no_data() then
		return
	elseif in_demo() then
		pick_in_demo()
		return
	end
	local entity = aimed_monster()
	if entity then
		local record = track.add(entity)
		bxt.print(`Tracking {entity.index}: {track.label(record)}`)
	end
end)

bxt.command("hli_npc_track_name", function(...)
	local name = table.concat({ ... }, " ")
	if no_data() then
		return
	elseif in_demo() then
		pick_in_demo(name)
		return
	end
	local entity = aimed_monster()
	if not entity then
		return
	end
	local record = track.add(entity)
	record.name = if name ~= "" then name else nil
	bxt.print(`Tracking {entity.index}: {track.label(record)}`)
end)

bxt.command("hli_npc_track_del", function()
	if in_demo() then
		demo.track_none()
	else
		track.clear()
	end
end)

bxt.command("hli_npc_track_list", function()
	if no_data() then
		return
	elseif in_demo() then
		local tracked = demo.tracked()
		for _, monster in tracked do
			bxt.print(`{monster.index}: {demo.label(monster)}`)
		end
		if #tracked == 0 then
			bxt.print("No monsters are tracked.")
		end
		return
	end
	for _, record in track.all() do
		local entity = record.entity
		if entity and entity.valid then
			bxt.print(`{entity.index}: {track.label(record)}`)
		else
			bxt.print(`{track.label(record)} (not here, last seen on {record.last.map})`)
		end
	end
	if #track.all() == 0 then
		bxt.print("No monsters are tracked.")
	end
end)

-- Of all scripted sequences, or only of the ones in shown.
local function nearest_script(shown)
	local player
	if in_demo() then
		player = demo.level().player
	else
		local entity = bxt.player_entity()
		player = entity and entity.origin
	end
	if not player then
		return nil
	end

	local nearest, nearest_distance = nil, math.huge
	for _, script in if in_demo() then demo.scripts() else scene.scripts() do
		if shown and not shown[script.id] then
			continue
		end
		local offset = script.origin - player
		local distance = vector.magnitude(vector.create(offset.x, offset.y, 0))
		if distance < nearest_distance then
			nearest, nearest_distance = script, distance
		end
	end
	return nearest
end

bxt.command("hli_cine_radius_all", function()
	radius_all = true
end)

bxt.command("hli_cine_radius_nearest_add", function()
	if no_data() then
		return
	end
	local script = nearest_script()
	if not script then
		bxt.print("There are no scripted sequences.")
		return
	end
	shown_radius()[script.id] = script.entity or true
	local name = `{script.index}: scripted_sequence`
	bxt.print("Showing the radius of " .. (if script.targetname then `{name} - {script.targetname}` else name))
end)

bxt.command("hli_cine_radius_nearest_del", function()
	local shown = shown_radius()
	local script = nearest_script(shown)
	if script then
		shown[script.id] = nil
	end
end)

bxt.command("hli_cine_radius_clear", function()
	radius_all = false
	table.clear(shown_radius())
end)

bxt.command("hli_status", function()
	if in_demo() then
		bxt.print(if demo.has_data() then "This demo has data from hlinspect." else NO_DATA)
		return
	end
	local found = game.describe()
	bxt.print(`Game build: {bxt.build()}`)
	bxt.print("Monsters: " .. found.monsters)
	bxt.print("Routes: " .. found.routes)
	bxt.print("Sounds: " .. found.sounds)
	bxt.print("Nodes: " .. found.nodes)
end)
