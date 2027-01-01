-- GEM, a tool for Ground Entity Manipulation. It started as the features which Tankfird added to Bunnymod XT.
-- Original: https://github.com/Tankfird/BunnymodXT/tree/testing
--
-- The commands and variables from the original have the same names here, except for bxt_hud_entities_range.

local push = require("push")
local setup = require("setup")

local MOVETYPE_PUSH = 7
local SOLID_NOT = 0

-- Bunnymod XT already has a list of all entities, bxt_hud_entities. This one only shows a range of them, at the same
-- position, which is set with bxt_hud_entities_offset and bxt_hud_entities_anchor.
local hud_entities_range = bxt.cvar("bxt_hud_entities_range", "0")
local hud_entities_min = bxt.cvar("bxt_hud_entities_min", "0")
local hud_entities_max = bxt.cvar("bxt_hud_entities_max", "900")

local hud_entities_avel = bxt.cvar("bxt_hud_entities_avel", "0")
local hud_entities_avel_offset = bxt.cvar("bxt_hud_entities_avel_offset", "")
local hud_entities_avel_anchor = bxt.cvar("bxt_hud_entities_avel_anchor", "0 0")

local hud_physents = bxt.cvar("bxt_hud_physents", "0")

local hud_rotate_trace = bxt.cvar("bxt_hud_rotate_trace", "0")
local hud_rotate_trace_offset = bxt.cvar("bxt_hud_rotate_trace_offset", "")
local hud_rotate_trace_anchor = bxt.cvar("bxt_hud_rotate_trace_anchor", "0 0")
local show_rotate_trace = bxt.cvar("bxt_show_rotate_trace", "0")

-- Whether the push stops at the entity's next think, like in the engine.
local rot_limit = bxt.cvar("bxt_ch_rot_limit", "1")

local set_groundentity = bxt.cvar("bxt_ch_set_groundentity", "0")

-- The rotating entity for the push trace.
local rot = {
	pos = vector.create(0, 0, 0),
	ang = vector.create(0, 0, 0),
	avel = vector.create(0, 0, 0),
	frametime = 0.01,
	time_left = nil, -- Until the entity's next think. Not known if the values were typed.
}
local follow = nil -- Number of the entity whose values are used in every frame.
local save_trace = false
local saved_trace = nil

local function place(hud, offset, anchor)
	return hud:place(2, hud.line_height * 3 + 2, offset, anchor)
end

local function format_vector(v)
	return string.format("%g %g %g", v.x, v.y, v.z)
end

local function describe(entity)
	local line = `{entity.index}: {entity.classname or ""}`
	if entity.targetname then
		line ..= " - " .. entity.targetname
	end
	return line
end

-- Entity list with a range.

local function draw_entities(hud)
	local lines = {}
	for i, entity in bxt.entities({ min = hud_entities_min:int(), max = hud_entities_max:int() }) do
		lines[i] = describe(entity)
	end

	local x, y = place(hud, bxt.getcvar("bxt_hud_entities_offset") or "", bxt.getcvar("bxt_hud_entities_anchor") or "0 0")
	hud:list(x, y, lines)
end

-- Entities that rotate.

local function draw_rotating_entities(hud)
	local with_time = hud_entities_avel:int() > 1
	local lines = {}
	for i, entity in bxt.entities({ rotating = true, movetype = MOVETYPE_PUSH, not_solid = SOLID_NOT }) do
		local line = describe(entity) .. " " .. format_vector(entity.avelocity)
		if with_time then
			local nextthink, ltime = entity.nextthink, entity.ltime
			line ..= string.format(" | %g %g | %g", nextthink, ltime, nextthink - ltime)
		end
		lines[i] = line
	end

	local x, y = place(hud, hud_entities_avel_offset:string(), hud_entities_avel_anchor:string())
	hud:list(x, y, lines)
end

-- Entities which the player movement code checks for collisions.

local function draw_physents(hud)
	local player = bxt.player_entity()
	local move = bxt.move()
	if not player or not move then
		return
	end

	local lines = {}
	local ground = player.groundentity
	if ground then
		table.insert(lines, ground.classname or "")
	end
	table.insert(lines, `gEnt#: {if ground then ground.index else "none"}`)
	table.insert(lines, `onground: {move.on_ground}`)

	for _, physent in move.physents do
		local mark = "-|"
		if physent.index == move.on_ground then
			mark = "=|"
		elseif physent.active then
			mark = "+|"
		end

		local line = `{mark}{physent.index}: {physent.name} | {physent.info}`
		if physent.entity then
			line ..= ": " .. (physent.entity.classname or "")
		end
		table.insert(lines, line)
	end

	local x, y = place(hud, bxt.getcvar("bxt_hud_entities_offset") or "", bxt.getcvar("bxt_hud_entities_anchor") or "0 0")
	hud:list(x, y, lines)
end

local function draw_physent_boxes(world)
	local move = bxt.move()
	if not move then
		return
	end

	for _, physent in move.physents do
		-- The first one is the world.
		local entity = physent.entity
		if physent.index > 0 and physent.active and entity then
			local mins, maxs = entity.absmin, entity.absmax
			world:mode("color")
			world:color(255, 191, 204)
			world:wirebox(mins, maxs)
			if hud_physents:int() > 2 then
				world:mode("add")
				world:color(255, 191, 204, 25)
				world:box(mins, maxs)
			end
		end
	end
end

-- Where the rotating entity would push the player.

local function copy_rotation(entity)
	rot.pos = entity.origin
	rot.ang = entity.angles
	rot.avel = entity.avelocity
	rot.time_left = push.time_left(entity)
end

local function push_time()
	if rot_limit:bool() and rot.time_left then
		return math.min(rot.frametime, rot.time_left)
	end
	return rot.frametime
end

local function trace_rotation()
	local player = bxt.player_entity()
	if not player then
		return nil
	end

	if follow then
		local entity = bxt.entity(follow)
		if not entity or not entity.valid then
			return nil
		end
		copy_rotation(entity)
	end
	return push.rotate(player, rot, push_time())
end

local function draw_rotate_trace_info(hud)
	local x, y = place(hud, hud_rotate_trace_offset:string(), hud_rotate_trace_anchor:string())

	local trace = trace_rotation()
	if not trace then
		hud:text(x, y, if follow then `Trace:\nEntity {follow} not found` else "Trace:\nNot found")
		return
	end

	local function flag(value)
		return if value then 1 else 0
	end

	local frametime = string.format("Frametime: %g", rot.frametime)
	local time = push_time()
	if time < rot.frametime then
		frametime ..= string.format(", moves for %g", time)
	end

	local tr = trace.result
	local lines = {
		"Trace:",
		"Push: " .. format_vector(trace.push),
		"EndPos: " .. format_vector(trace.target),
		frametime,
		`fAllSolid: {flag(tr.all_solid)}`,
		`fStartSolid: {flag(tr.start_solid)}`,
		`fInOpen: {flag(tr.in_open)}`,
		`fInWater: {flag(tr.in_water)}`,
		string.format("flFraction: %g", tr.fraction),
		"vecEndPos: " .. format_vector(tr.endpos),
		string.format("flPlaneDist: %g", tr.plane_distance),
		"vecPlaneNormal: " .. format_vector(tr.normal),
		"pHit: " .. (if tr.entity then `{tr.entity.classname or ""} {tr.entity.index}` else "N/A"),
		`iHitgroup: {tr.hitgroup}`,
	}
	local entity = follow and bxt.entity(follow)
	if entity then
		table.insert(lines, 2, "Entity: " .. describe(entity))
	end
	hud:list(x, y, lines)
end

local function draw_trace(world, trace)
	local tr = trace.result
	local red, green = 0, 255
	if tr.all_solid then
		red, green = 255, 0
	end

	world:mode("add")
	world:color(red, green, 0)
	world:line(trace.origin, tr.endpos)
	world:color(red, green, 0, 127)
	world:wirebox(tr.endpos + trace.mins, tr.endpos + trace.maxs)
	if tr.fraction ~= 1 then
		world:color(204, 0, 0)
		world:line(tr.endpos, trace.target)
		world:color(255, 0, 0, 127)
		world:wirebox(trace.target + trace.mins, trace.target + trace.maxs)
	end
end

local function draw_rotate_traces(world)
	local trace = trace_rotation()
	if not trace then
		return
	end
	draw_trace(world, trace)

	if save_trace then
		save_trace = false
		saved_trace = trace
	end
	if saved_trace and show_rotate_trace:int() == 2 then
		draw_trace(world, saved_trace)
	end
end

local function print_rotation()
	bxt.print("Origin: " .. format_vector(rot.pos))
	bxt.print("Angles: " .. format_vector(rot.ang))
	bxt.print("AVelocity: " .. format_vector(rot.avel))
	bxt.print(string.format("Frametime: %g", rot.frametime))
end

local function vector_command(name, key)
	bxt.command(name, function(...)
		local x, y, z = tonumber((...)), tonumber((select(2, ...))), tonumber((select(3, ...)))
		if not (x and y and z) then
			bxt.print(`Usage: {name} <x> <y> <z>`)
			return
		end
		rot[key] = vector.create(x, y, z)
		rot.time_left = nil
		follow = nil
	end)
end

vector_command("bxt_ch_rot_pos", "pos")
vector_command("bxt_ch_rot_ang", "ang")
vector_command("bxt_ch_rot_avel", "avel")

bxt.command("bxt_ch_rot_ft", function(value)
	local frametime = tonumber(value)
	if not frametime then
		bxt.print("Usage: bxt_ch_rot_ft <frametime>")
		return
	end
	-- Longer or shorter frames aren't possible in the game.
	rot.frametime = math.clamp(frametime, 0.001, 0.25)
end)

-- The entity with the number, or the one in front of the camera if there's no number.
local function choose_entity(name, text)
	if text then
		local number = tonumber(text)
		local entity = number and bxt.entity(number)
		if not entity or not entity.valid then
			bxt.print(`There's no entity {text}. Usage: {name} [number]`)
			return nil
		end
		return entity
	end

	local origin, angles = bxt.view()
	local tr = bxt.trace(origin, origin + bxt.angle_vectors(angles) * 8192)
	if not tr or not tr.entity then
		bxt.print("There's no entity in front of the camera.")
		return nil
	end
	return tr.entity
end

bxt.command("bxt_ch_rot_ent", function(text)
	local entity = choose_entity("bxt_ch_rot_ent", text)
	if entity then
		follow = nil
		copy_rotation(entity)
		print_rotation()
	end
end)

bxt.command("bxt_ch_rot_follow", function(text)
	if text == "0" then
		follow = nil
		bxt.print("The push trace keeps the values that it has now.")
		return
	end

	local entity = choose_entity("bxt_ch_rot_follow", text)
	if not entity then
		return
	end
	if entity.index == 0 then
		bxt.print("That's the world. Look at an entity, or give its number.")
		return
	end
	follow = entity.index
	copy_rotation(entity)
	bxt.print("The push trace follows " .. describe(entity))
end)

bxt.command("bxt_ch_rot_trace", function()
	save_trace = true
end)

bxt.on("hud", function(hud)
	if hud_entities_range:bool() then
		draw_entities(hud)
	end
	if hud_entities_avel:bool() then
		draw_rotating_entities(hud)
	end
	if hud_physents:bool() and hud_physents:int() <= 3 then
		draw_physents(hud)
	end
	if hud_rotate_trace:bool() then
		draw_rotate_trace_info(hud)
	end
	setup.draw_hud(hud, place, rot.frametime, rot_limit:bool())
end)

bxt.on("world", function(world)
	if hud_physents:int() >= 2 then
		draw_physent_boxes(world)
	end
	if show_rotate_trace:bool() then
		draw_rotate_traces(world)
	end
	setup.draw_world(world)
end)

bxt.on("map", setup.on_map)

bxt.on("stuck", function()
	setup.on_stuck()
	local index = set_groundentity:int()
	if index > 0 then
		bxt.set_ground_entity(index)
	end
end)
