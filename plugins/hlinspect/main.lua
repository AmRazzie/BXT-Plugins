-- HLInspect as a plugin: shows what the monsters are doing and why.
-- Original: https://github.com/hobokenn/hlinspect
--
-- HLInspect is licensed under the GNU GPL version 3, and so is this port. See LICENSE.txt.

local demo = require("demo")
local filter = require("filter")
local flags = require("flags")
local game = require("game")
local menu = require("menu")
local pages = require("pages")
local scene = require("scene")
local smooth = require("smooth")
local TASKS = require("tasks")
local track = require("track")

local SOUND_NAMES = {
	{ 1, "Combat" }, { 2, "World" }, { 4, "Player" }, { 8, "Carcass" }, { 16, "Meat" }, { 32, "Danger" }, { 64, "Garbage" },
}

local hide = bxt.cvar("hli_hide", "0")
local track_all = bxt.cvar("hli_npc_track_all", "0")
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
-- 0 shows no dead monsters, 1 the ones that died while playing, 2 also the ones that the map places dead.
local dead = bxt.cvar("hli_npc_dead", "1")

local spawnflags = bxt.cvar("hli_npc_spawnflags", "0")
local squads = bxt.cvar("hli_squads", "0")
local sound_range = bxt.cvar("hli_sound_range", "0")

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
		if x and not menu.covers(x, y, x + 60, y + hud.line_height) then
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

-- Where the text of a monster starts, or nil if the view doesn't show the monster. That's at its feet, but a camera can see only
-- the rest of it.
local function text_place(hud, origin, mins, maxs)
	local first_x, first_y
	for _, height in if mins and maxs then { 0, (mins.z + maxs.z) / 2, maxs.z, mins.z } else { 0 } do
		local x, y = bxt.to_screen(origin + vector.create(0, 0, height))
		if x and x >= 0 and x < hud.width and y >= 0 and y < hud.height then
			return x, y
		end
		if not first_x then
			first_x, first_y = x, y
		end
	end
	-- A part of the text can still be on the screen.
	return first_x, first_y
end

local function draw_monster(hud, x, y, monster, label)
	if not monster.state then
		return
	end

	local function line(text, r, g, b)
		hud:text(x, y, text, r or 255, g or 180, b or 30)
		y += hud.line_height
	end

	-- The menu is in front of the texts, which are drawn after it.
	local most_lines = 11
	if menu.covers(x, y, x + math.max(hud:text_width(label), 200), y + most_lines * hud.line_height) then
		return
	end

	line(label, 255, 255, 255)
	line("State: " .. (game.STATES[monster.state] or tostring(monster.state)), 0, 255, 0)
	local nihilanth = monster.nihilanth
	if nihilanth then
		-- It has no schedules or tasks.
		line(`Level: {nihilanth.level}, irritation: {nihilanth.irritation}, spheres: {nihilanth.spheres}`)
	elseif monster.schedule then
		line("Schedule: " .. monster.schedule)
	end
	if monster.task and not nihilanth then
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
	if squads:bool() and monster.leader then
		line(if monster.leader == monster.index then "Squad leader" else `Squad of {monster.leader}`, 255, 230, 80)
	end
	if spawnflags:bool() and monster.spawnflags then
		local names = {}
		for _, flag in flags.names(monster.classname, monster.spawnflags) do
			table.insert(names, `{flag.value} {flag.name}`)
		end
		line("Spawn flags: " .. (if #names > 0 then table.concat(names, ", ") else "none"))
	end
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

-- Whether hli_npc_dead leaves the monster out. This doesn't apply to monsters that are tracked on their own.
local function hidden_as_dead(classname, is_dead)
	local level = dead:number()
	if string.find(classname, "^monster_.*_dead$") then
		return level < 2
	end
	return is_dead and level < 1
end

-- The monsters that have the text, as a list of tables with index, label, origin, and either monster from a demo or entity.
-- A monster that is tracked on its own is there also if a filter matches it.
local function shown_monsters()
	local list = {}
	local everything = track_all:bool()
	-- The commands take the number, so it's there to see when there are many monsters.
	local function add(index, label, origin, monster, entity)
		if everything then
			label = `{index}: {label}`
		end
		table.insert(list, { index = index, label = label, origin = origin, monster = monster, entity = entity })
	end

	if in_demo() then
		for _, monster in demo.monsters() do
			if demo.is_tracked(monster) or (everything
				and not hidden_as_dead(monster.classname, monster.dead)
				and not filter.excludes(monster.classname, monster.targetname, demo.name(monster))) then
				add(monster.index, demo.label(monster), monster.origin, monster, nil)
			end
		end
		return list
	end

	local records = {}
	for _, record in track.all() do
		local entity = record.entity
		if entity and entity.valid then
			records[entity.index] = record
			if record.shown then
				add(entity.index, track.label(record), entity.origin, nil, entity)
			end
		end
	end
	if everything then
		for _, entity in bxt.entities("monster_*") do
			local record = records[entity.index]
			if not (record and record.shown)
				and not hidden_as_dead(entity.classname, scene.is_dead(entity))
				and not filter.excludes(entity.classname, entity.targetname, record and record.name) then
				add(entity.index, track.entity_label(entity), entity.origin, nil, entity)
			end
		end
	end
	return list
end

-- What belongs to places in the level. Cameras show other views of it, and then this is drawn once for each of them.
local function draw_labels(hud)
	if hide:bool() then
		return
	end
	local time = bxt.time()
	for _, shown in shown_monsters() do
		if not shown.origin then
			continue
		end
		-- Monsters in demos have their own numbers, which stay the same.
		local source = shown.monster or shown.entity
		local id, step
		if shown.monster then
			id, step = shown.monster.id, shown.monster.step
		else
			id, step = shown.index, smooth.step(shown.entity)
		end
		local origin = smooth.origin(id, shown.origin, step, time)
		local x, y = text_place(hud, origin, source.mins, source.maxs)
		-- Reading what a monster thinks takes longer, so only for the ones on the screen.
		if x then
			local monster = shown.monster or scene.monster(shown.entity)
			if monster then
				draw_monster(hud, x, y, monster, shown.label)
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
		demo.record()
	end
	menu.draw(hud)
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

-- Three circles around every sound, as far as monsters with normal hearing hear it.
local CIRCLE = 32

local function draw_sound_ranges(world)
	local list, volumes
	if in_demo() then
		local level = demo.level()
		list, volumes = level.sounds or {}, level.volumes or {}
	else
		list = game.sounds()
	end
	local points = {}
	for i, sound in list do
		local radius = if volumes then volumes[i] else sound.volume
		if not radius or radius <= 0 then
			continue
		end
		local before
		for step = 0, CIRCLE do
			local a = math.cos(step / CIRCLE * 2 * math.pi) * radius
			local b = math.sin(step / CIRCLE * 2 * math.pi) * radius
			local now = {
				sound.origin + vector.create(a, b, 0),
				sound.origin + vector.create(a, 0, b),
				sound.origin + vector.create(0, a, b),
			}
			if before then
				for circle = 1, 3 do
					table.insert(points, before[circle])
					table.insert(points, now[circle])
				end
			end
			before = now
		end
	end
	world:line_width(1)
	world:color(255, 180, 30)
	world:lines(points)
end

-- Yellow lines from the monsters to the leaders of their squads, and a pyramid above each leader.
local function draw_squads(world, members, places)
	local points = {}
	world:color(255, 230, 80, 130)
	for _, member in members do
		local leader = places[member.leader]
		if not leader then
			continue
		end
		if member.index == member.leader then
			world:pyramid(leader.origin + vector.create(0, 0, leader.maxs.z + 24), 10, -16)
		else
			table.insert(points, member.origin + (member.mins + member.maxs) * 0.5)
			table.insert(points, leader.origin + (leader.mins + leader.maxs) * 0.5)
		end
	end
	world:line_width(3)
	world:lines(points)
	world:line_width(1)
end

local function draw_monsters(world)
	local playing = in_demo()
	-- By index, the remembered monsters of the game.
	local records = {}
	if not playing then
		for _, record in track.all() do
			if record.entity and record.entity.valid then
				records[record.entity.index] = record
			end
		end
	end
	local want = { route = routes:bool(), script = cine:bool() and cine_possess:bool(), sound = sound_links:bool(), squad = squads:bool() }
	local route_lines, script_lines, sound_lines = {}, {}, {}
	local members, places = {}, {} -- For the squads. Places are by index.

	for _, monster in if playing then demo.monsters() else scene.monsters(want) do
		local origin = monster.origin
		places[monster.index] = monster
		local tracked, name
		if playing then
			tracked, name = demo.is_tracked(monster), demo.name(monster)
		else
			local record = records[monster.index]
			if record then
				tracked, name = record.shown, record.name
			end
		end
		if not tracked and hidden_as_dead(monster.classname, monster.dead) then
			continue
		end
		-- The filters are only for the routes and the sound lines.
		local lines = tracked or not filter.excludes(monster.classname, monster.targetname, name)
		if bbox:bool() then
			-- These are more accurate than absmin and absmax, for example for alien grunts.
			world:color(0, 255, 0)
			world:line_width(1)
			world:wirebox(origin + monster.mins, origin + monster.maxs)
		end
		if want.route and lines and monster.route then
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
		if want.squad and lines and monster.leader then
			table.insert(members, monster)
		end
		if want.sound and lines and monster.sound then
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
	if want.squad then
		draw_squads(world, members, places)
	end
end

local host -- For the menu.

bxt.on("world", function(world)
	local selected = if menu.is_open() then pages.selected(host) else nil
	if selected then
		local thing = selected.monster or selected.entity
		world:color(255, 176, 26)
		world:line_width(3)
		world:wirebox(thing.origin + thing.mins, thing.origin + thing.maxs)
		world:line_width(1)
	end
	if hide:bool() then
		return
	end
	if nodes:bool() then
		draw_nodes(world)
	end
	if cine:bool() then
		draw_scripts(world)
	end
	if routes:bool() or bbox:bool() or sound_links:bool() or squads:bool() or (cine:bool() and cine_possess:bool()) then
		draw_monsters(world)
	end
	if sound_range:bool() then
		draw_sound_ranges(world)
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
	smooth.forget()
	track.loaded()
end)

bxt.on("demo_play", smooth.forget)
bxt.on("demo_stop", smooth.forget)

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
		demo.track(monster)
		if name then
			demo.rename(monster, name)
		end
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
	track.rename(record, name)
	bxt.print(`Tracking {entity.index}: {track.label(record)}`)
end)

-- All monsters here, as tables with index, label, names, and either monster from a demo or entity.
local function all_monsters()
	local list = {}
	if in_demo() then
		for _, monster in demo.monsters() do
			table.insert(list, {
				index = monster.index, label = demo.label(monster), monster = monster,
				names = { demo.name(monster) or "", monster.targetname or "", monster.classname },
			})
		end
	else
		for _, entity in bxt.entities("monster_*") do
			local record = track.find(entity)
			table.insert(list, {
				index = entity.index, label = track.entity_label(entity), entity = entity,
				names = { record and record.name or "", entity.targetname or "", entity.classname },
			})
		end
	end
	return list
end

-- By its number, or by its label, own name, name from the map or type, in this order.
local function find_monsters(wanted)
	local list = all_monsters()
	local function having(test)
		local found = {}
		for _, one in list do
			if test(one) then
				table.insert(found, one)
			end
		end
		return found
	end

	local number = if string.find(wanted, "^%d+$") then tonumber(wanted) else nil
	local found = having(function(one)
		return one.index == number
	end)
	wanted = string.lower(wanted)
	if #found == 0 then
		found = having(function(one)
			return string.lower(one.label) == wanted
		end)
	end
	for kind = 1, 3 do
		if #found == 0 then
			found = having(function(one)
				return string.lower(one.names[kind]) == wanted
			end)
		end
	end
	return found
end

bxt.command("hli_npc_rename", function(wanted, ...)
	local name = table.concat({ ... }, " ")
	if not wanted or wanted == "" then
		bxt.print("Usage: hli_npc_rename <number or name> <new name>")
		bxt.print("Without a new name, removes the name. If the old name has spaces, put it in quotes.")
		return
	elseif no_data() then
		return
	end

	local found = find_monsters(wanted)
	if #found == 0 then
		bxt.print(`There's no monster "{wanted}" here. hli_npc_track_all 1 and hli_npc_track_list show their numbers.`)
		return
	elseif #found > 1 then
		bxt.print(`There are {#found} of "{wanted}". Use the number of one of them:`)
		for _, one in found do
			bxt.print(`{one.index}: {one.label}`)
		end
		return
	end

	local one = found[1]
	local label
	host.rename(one, name)
	if one.monster then
		label = demo.label(one.monster)
	else
		label = track.entity_label(one.entity)
	end
	bxt.print(`{one.index}: {one.label} is now {label}`)
end)

bxt.command("hli_npc_track_del", function()
	if in_demo() then
		demo.track_none()
	else
		track.clear()
	end
	if track_all:bool() then
		bxt.print("hli_npc_track_all is still 1, so the monsters are shown.")
	end
end)

bxt.command("hli_npc_track_list", function()
	if no_data() then
		return
	end
	local shown = shown_monsters()
	for _, one in shown do
		bxt.print(if track_all:bool() then one.label else `{one.index}: {one.label}`)
	end
	local count = #shown
	if not in_demo() then
		for _, record in track.all() do
			if not (record.entity and record.entity.valid) then
				bxt.print(`{track.label(record)} (not here, last seen on {record.last.map})`)
				count += 1
			elseif not record.shown and not track_all:bool() then
				bxt.print(`{record.entity.index}: {track.label(record)} (only named, not tracked)`)
				count += 1
			end
		end
	end
	if count == 0 then
		bxt.print("No monsters are tracked.")
	end
end)

bxt.command("hli_npc_track_exclude", function(...)
	local name = table.concat({ ... }, " ")
	if not filter.valid(name) then
		bxt.print("Usage: hli_npc_track_exclude <type or name>")
		bxt.print("* is any text, such as monster_human_*. The name can't have | in it.")
		return
	end
	if not filter.add(name) then
		bxt.print(`"{name}" is already left out.`)
		return
	end
	local count, pattern = 0, filter.pattern(name)
	for _, one in all_monsters() do
		if filter.matches(pattern, table.unpack(one.names)) then
			count += 1
		end
	end
	bxt.print(`hli_npc_track_all, routes and sound lines leave out "{name}". Monsters like that here now: {count}`)
end)

bxt.command("hli_npc_track_exclude_del", function(...)
	local name = table.concat({ ... }, " ")
	if filter.remove(name) then
		bxt.print(`"{name}" isn't left out anymore.`)
	else
		bxt.print(`"{name}" isn't in the list. hli_npc_track_exclude_list shows it.`)
	end
end)

bxt.command("hli_npc_track_exclude_list", function()
	local names = filter.names()
	for _, name in names do
		bxt.print(name)
	end
	if #names == 0 then
		bxt.print("Nothing is left out.")
	end
end)

bxt.command("hli_npc_track_exclude_clear", function()
	filter.clear()
end)

bxt.command("hli_npc_track_exclude_defaults", function()
	filter.add_defaults()
	bxt.print("Left out: " .. table.concat(filter.names(), ", "))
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

-- The menu.

host = {
	vars = {
		hide = hide, track_all = track_all, spawnflags = spawnflags, dead = dead, squads = squads, routes = routes, bbox = bbox,
		sounds = sounds, sound_range = sound_range, sound_links = sound_links, cine = cine, cine_possess = cine_possess,
		nodes = nodes, node_links = node_links, bigmomma = bigmomma, demo = demo.enabled,
	},
	monsters = all_monsters,
	thinking = function(one)
		return one.monster or scene.monster(one.entity)
	end,
	state = function(one)
		if one.monster then
			return one.monster.state
		end
		return scene.state(one.entity)
	end,
	leader = function(one)
		if one.monster then
			return one.monster.leader
		end
		local leader = game.leader(one.entity)
		return leader and leader.index
	end,
	tracked = function(one)
		if one.monster then
			return demo.is_tracked(one.monster)
		end
		local record = track.find(one.entity)
		return record ~= nil and record.shown == true
	end,
	track = function(one, on)
		if one.monster then
			if on then
				demo.track(one.monster)
			else
				demo.hide(one.monster)
			end
		elseif on then
			track.add(one.entity)
		else
			local record = track.find(one.entity)
			if record then
				track.hide(record)
			end
		end
	end,
	name = function(one)
		return if one.names[1] ~= "" then one.names[1] else nil
	end,
	-- Typing takes a while, and the monster can be gone after it.
	rename = function(one, name)
		if one.monster then
			demo.rename(one.monster, name)
		elseif one.entity.valid then
			if name ~= "" then
				track.rename(track.remember(one.entity), name)
			else
				local record = track.find(one.entity)
				if record then
					track.rename(record, name)
				end
			end
		end
	end,
	radius_all = function()
		return radius_all
	end,
	set_radius_all = function(on)
		radius_all = on
		if not on then
			table.clear(shown_radius())
		end
	end,
	problem = function()
		if in_demo() then
			return if demo.has_data() then nil else "This demo has no data from hlinspect."
		end
		return if bxt.player_entity() then nil else "There are no monsters to see on other servers."
	end,
}
pages.add(host)
bxt.command("hli_menu", menu.toggle)
bxt.on("map", pages.forget)
bxt.on("demo_play", pages.forget)
bxt.on("demo_stop", pages.forget)

bxt.command("hli_status", function()
	if hide:bool() then
		bxt.print("Everything is hidden. hli_hide 0 shows it again.")
	end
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
	bxt.print("Squads: " .. found.squads)
	bxt.print("Nihilanth: " .. found.nihilanth)
end)
