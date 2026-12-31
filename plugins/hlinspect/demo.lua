-- Saves what the plugin knows about the game in demos, and has it again when they are played.
--
-- The data in a demo starts with one byte for its version. Then there are changes, one after another:
--   1: a new start, with a name that no other start has. Everything from before is forgotten.
--   2: a part of a thing: its kind, number, part, length and contents.
--   3: a thing is gone: its kind and number.
-- Only the parts that have changed are saved. To add something, add a new part. Older versions of the plugin skip the parts
-- that they don't know. Change the version only if the old parts change.

local game = require("game")
local scene = require("scene")
local smooth = require("smooth")
local track = require("track")

local VERSION = 1
local START, SET, REMOVE = 1, 2, 3
local MONSTER, SCRIPT, LEVEL = 1, 2, 3
local INTERVAL = 0.05 -- Monsters think 10 times a second.
local MESSAGE_SIZE = 256 * 1024 -- Longer messages are split between the changes.
local EVERYTHING = { mind = true, route = true, script = true, sound = true, squad = true }
local YES, NO = 1, 2

local demo = {}

local function text(value)
	return string.sub(value or "", 1, 255)
end

local function pack_points(points)
	local packed = table.create(#points)
	for i, point in points do
		packed[i] = string.pack("<fff", point.x, point.y, point.z)
	end
	return table.concat(packed)
end

local function unpack_points(data)
	local points = {}
	for at = 1, #data - 11, 12 do
		table.insert(points, vector.create(string.unpack("<fff", data, at)))
	end
	return points
end

-- True, false or nil in a number.
local function pack_answer(value)
	return if value == nil then 0 elseif value then YES else NO
end

local function unpack_answer(value)
	if value == 0 then
		return nil
	end
	return value == YES
end

-- How the parts are saved and read. An empty string means that there's nothing to show.
local PARTS = {
	[MONSTER] = {
		{ -- What it is.
			pack = function(m)
				local mins, maxs = m.mins, m.maxs
				return string.pack("<I2s1s1ffffff", m.index, text(m.classname), text(m.targetname),
					mins.x, mins.y, mins.z, maxs.x, maxs.y, maxs.z)
			end,
			unpack = function(m, data)
				local a, b, c, d, e, f
				m.index, m.classname, m.targetname, a, b, c, d, e, f = string.unpack("<I2s1s1ffffff", data)
				m.targetname = if m.targetname ~= "" then m.targetname else nil
				m.mins, m.maxs = vector.create(a, b, c), vector.create(d, e, f)
			end,
		},
		{ -- Where it is.
			pack = function(m)
				return pack_points({ m.origin })
			end,
			unpack = function(m, data)
				m.origin = unpack_points(data)[1]
			end,
		},
		{
			pack = function(m)
				return if m.angles then pack_points({ m.angles }) else ""
			end,
			unpack = function(m, data)
				m.angles = unpack_points(data)[1]
			end,
		},
		{ -- What it's thinking. Missing if the plugin doesn't know this version of the game.
			pack = function(m)
				if not m.state then
					return ""
				end
				return string.pack("<i4BBBs1i4f", m.state, pack_answer(m.interruptible), pack_answer(m.pvs),
					(if m.schedule then 1 else 0) + (if m.task then 2 else 0), text(m.schedule), m.task or 0, m.task_data or 0)
			end,
			unpack = function(m, data)
				m.state, m.interruptible, m.pvs, m.schedule, m.task, m.task_data = nil, nil, nil, nil, nil, nil
				if data == "" then
					return
				end
				local state, interruptible, pvs, has, schedule, task, task_data = string.unpack("<i4BBBs1i4f", data)
				m.state, m.interruptible, m.pvs = state, unpack_answer(interruptible), unpack_answer(pvs)
				if bit32.btest(has, 1) then
					m.schedule = schedule
				end
				if bit32.btest(has, 2) then
					m.task, m.task_data = task, task_data
				end
			end,
		},
		{ -- Where it's going. The route starts from the monster, so that point isn't saved.
			pack = function(m)
				return if m.route then pack_points({ table.unpack(m.route, 2) }) else ""
			end,
			unpack = function(m, data)
				m.waypoints = if data ~= "" then unpack_points(data) else nil
			end,
		},
		{
			pack = function(m)
				return if m.script then pack_points({ m.script }) else ""
			end,
			unpack = function(m, data)
				m.script = unpack_points(data)[1]
			end,
		},
		{
			pack = function(m)
				return if m.sound then pack_points({ m.sound }) else ""
			end,
			unpack = function(m, data)
				m.sound = unpack_points(data)[1]
			end,
		},
		{ -- Its name, if it was tracked while recording.
			pack = function(m)
				return text(m.label)
			end,
			unpack = function(m, data)
				m.label = if data ~= "" then data else nil
			end,
		},
		{ -- The name that the player gave it, also if it wasn't tracked. Demos from before version 1.4 don't have it.
			pack = function(m)
				return text(m.name)
			end,
			unpack = function(m, data)
				m.name = if data ~= "" then data else nil
			end,
		},
		{ -- When it moved, for smooth.lua. Demos from before version 1.6.1 don't have it.
			pack = function(m)
				return if m.step then string.pack("<d", m.step) else ""
			end,
			unpack = function(m, data)
				m.step = if data ~= "" then string.unpack("<d", data) else nil
			end,
		},
		{ -- Whether it's dead. Demos from before version 1.7 don't have it.
			pack = function(m)
				return if m.dead then "1" else ""
			end,
			unpack = function(m, data)
				m.deadflag = data ~= ""
			end,
		},
		-- Demos from before version 2.0 don't have the ones below.
		{
			pack = function(m)
				return if m.spawnflags then string.pack("<I4", bit32.band(m.spawnflags, 0xffffffff)) else ""
			end,
			unpack = function(m, data)
				m.spawnflags = if data ~= "" then string.unpack("<I4", data) else nil
			end,
		},
		{ -- The number of the leader of its squad.
			pack = function(m)
				return if m.leader then string.pack("<I2", m.leader) else ""
			end,
			unpack = function(m, data)
				m.leader = if data ~= "" then string.unpack("<I2", data) else nil
			end,
		},
		{
			pack = function(m)
				local n = m.nihilanth
				return if n then string.pack("<i4i4i4", n.irritation, n.level, n.spheres) else ""
			end,
			unpack = function(m, data)
				m.nihilanth = nil
				if data ~= "" then
					local irritation, level, spheres = string.unpack("<i4i4i4", data)
					m.nihilanth = { irritation = irritation, level = level, spheres = spheres }
				end
			end,
		},
	},
	[SCRIPT] = {
		{
			pack = function(s)
				return string.pack("<I2s1", s.index, text(s.targetname))
			end,
			unpack = function(s, data)
				s.index, s.targetname = string.unpack("<I2s1", data)
				s.targetname = if s.targetname ~= "" then s.targetname else nil
			end,
		},
		{
			pack = function(s)
				return pack_points({ s.origin })
			end,
			unpack = function(s, data)
				s.origin = unpack_points(data)[1]
			end,
		},
		{
			pack = function(s)
				return if s.radius then string.pack("<Bf", pack_answer(s.interruptible), s.radius) else ""
			end,
			unpack = function(s, data)
				s.interruptible, s.radius = nil, nil
				if data ~= "" then
					local interruptible, radius = string.unpack("<Bf", data)
					s.interruptible, s.radius = unpack_answer(interruptible), radius
				end
			end,
		},
	},
	-- There's one of this.
	[LEVEL] = {
		{
			pack = function(level)
				return pack_points({ level.player })
			end,
			unpack = function(level, data)
				level.player = unpack_points(data)[1]
			end,
		},
		{
			pack = function(level)
				local packed = {}
				for i, sound in level.sounds do
					packed[i] = string.pack("<fffi4", sound.origin.x, sound.origin.y, sound.origin.z, sound.kind)
				end
				return table.concat(packed)
			end,
			unpack = function(level, data)
				level.sounds = {}
				for at = 1, #data - 15, 16 do
					local x, y, z, kind = string.unpack("<fffi4", data, at)
					table.insert(level.sounds, { origin = vector.create(x, y, z), kind = kind })
				end
			end,
		},
		{
			pack = function(level)
				return pack_points(level.bigmomma)
			end,
			unpack = function(level, data)
				level.bigmomma = unpack_points(data)
			end,
		},
		{
			pack = function(level)
				return pack_points(level.boxes)
			end,
			unpack = function(level, data)
				level.boxes = unpack_points(data)
			end,
		},
		{
			pack = function(level)
				return level.nodes
			end,
			unpack = function(level, data)
				level.nodes = unpack_points(data)
			end,
		},
		{ -- Two numbers of nodes for each link. This comes after the nodes.
			pack = function(level)
				return level.pairs
			end,
			unpack = function(level, data)
				level.links = game.links(level.nodes or {}, buffer.fromstring(data))
			end,
		},
		{ -- How far the sounds are heard, in the same order. Demos from before version 2.0 don't have it.
			pack = function(level)
				local packed = {}
				for i, sound in level.sounds do
					packed[i] = string.pack("<i4", sound.volume)
				end
				return table.concat(packed)
			end,
			unpack = function(level, data)
				level.volumes = {}
				for at = 1, #data - 3, 4 do
					table.insert(level.volumes, (string.unpack("<i4", data, at)))
				end
			end,
		},
	},
}

-- Recording.

local enabled = bxt.cvar("hli_demo", "1")
demo.enabled = enabled

local recording = false -- The demo has a start.
local starts = 0
local last_sample
local sent = {} -- The saved parts, by kind and number.
local numbers = {} -- Entities get a new number when another one takes their place, so numbers are never used again.
local next_number = 1
local steps = {} -- By the index of the monster.
local graph, packed_nodes, packed_pairs

local function start_name()
	starts += 1
	return `{bxt.date()} {bxt.map()} {starts} {math.random(1, 1000000)}`
end

local function forget_sent()
	sent = { [MONSTER] = {}, [SCRIPT] = {}, [LEVEL] = {} }
	numbers = {}
	next_number = 1
	steps = {}
	graph = nil
	last_sample = nil
end

local function write(changes)
	local message, size = {}, 0
	local function flush()
		if #message == 0 then
			return true
		end
		local done = bxt.demo.write(string.char(VERSION) .. table.concat(message))
		table.clear(message)
		size = 0
		return done
	end
	for _, change in changes do
		if size + #change > MESSAGE_SIZE and not flush() then
			return false
		end
		table.insert(message, change)
		size += #change
	end
	return flush()
end

local function add_changes(changes, kind, number, thing)
	local parts = sent[kind][number]
	if not parts then
		parts = {}
		sent[kind][number] = parts
	end
	for i, part in PARTS[kind] do
		local data = part.pack(thing)
		if parts[i] ~= data then
			-- What isn't there at first doesn't have to be saved.
			if parts[i] or data ~= "" then
				table.insert(changes, string.pack("<BBI4Bs4", SET, kind, number, i, data))
			end
			parts[i] = data
		end
	end
end

local function number_of(entity)
	local known = numbers[entity.index]
	if not known or not known.entity.valid then
		known = { entity = entity, number = next_number }
		numbers[entity.index] = known
		next_number += 1
	end
	return known.number
end

local function add_things(changes, kind, things)
	local here = {}
	for _, thing in things do
		local number = number_of(thing.entity)
		here[number] = true
		add_changes(changes, kind, number, thing)
	end
	for number in sent[kind] do
		if not here[number] then
			table.insert(changes, string.pack("<BBI4", REMOVE, kind, number))
			sent[kind][number] = nil
		end
	end
end

-- When the monster last moved, or stopped. All monsters have a new step 10 times a second, also the ones that stand still, and
-- saving all of them would make demos bigger for nothing.
local function step_to_save(monster)
	local step = smooth.step(monster.entity)
	local known = steps[monster.index]
	if not step or not known or not known.entity.valid then
		steps[monster.index] = { entity = monster.entity, origin = monster.origin, step = step, saved = step, moves = false }
		return step
	end
	if step ~= known.step then
		local moved = monster.origin ~= known.origin
		if moved or known.moves then
			known.saved = step
		end
		known.origin, known.step, known.moves = monster.origin, step, moved
	end
	return known.saved
end

local function sample(player)
	local changes = {}

	local records = {}
	for _, record in track.all() do
		if record.entity and record.entity.valid then
			records[record.entity.index] = record
		end
	end
	local monsters = scene.monsters(EVERYTHING)
	for _, monster in monsters do
		monster.step = step_to_save(monster)
		local record = records[monster.index]
		if record then
			monster.label = if record.shown then track.label(record) else nil
			monster.name = record.name
		end
	end
	add_things(changes, MONSTER, monsters)

	local scripts = {}
	for _, script in scene.scripts() do
		if script.origin then
			table.insert(scripts, script)
		end
	end
	add_things(changes, SCRIPT, scripts)

	local now = game.graph()
	if now ~= graph then
		graph = now
		packed_nodes, packed_pairs = pack_points(now.nodes), buffer.tostring(now.pairs)
	end
	add_changes(changes, LEVEL, 0, {
		player = player.origin,
		sounds = game.sounds(),
		bigmomma = scene.bigmomma(),
		boxes = scene.node_boxes(now),
		nodes = packed_nodes,
		pairs = packed_pairs,
	})
	return changes
end

local function start()
	forget_sent()
	recording = write({ string.pack("<Bs1", START, text(start_name())) })
	return recording
end

bxt.on("demo_record", function()
	recording = false
end)

-- Call from "hud" and not from "frame". While a level loads, frames go on and the server already has the new monsters, but the
-- game crashes if it's asked what the player can see, because the client doesn't have the new map yet.
function demo.record()
	if not bxt.demo.recording() then
		recording = false
		return
	end
	if not enabled:bool() then
		if recording then
			-- So that the last moment doesn't stay there when the demo is played.
			start()
			recording = false
		end
		return
	end
	local player = bxt.player_entity()
	if not player then
		return
	end
	if not recording and not start() then
		return
	end

	local time = bxt.time()
	-- The time goes back after loading a save.
	if last_sample and time >= last_sample and time - last_sample < INTERVAL then
		return
	end
	last_sample = time
	if not write(sample(player)) then
		recording = false
	end
end

-- Playing.

local things -- By kind and number, or nil if the demo has no data.
local warned = false
-- What the player has chosen to see while the demo plays. The demo can start again, for example to go back in it, so this is
-- remembered by the name of the start.
local all_choices = {}
local no_choices = { shown = {}, names = {}, radius = {} }
local choices = no_choices

bxt.on("demo_play", function()
	things = nil
	choices = no_choices
end)

bxt.on("demo_stop", function()
	things = nil
	choices = no_choices
	warned = false
end)

local function new_start(name)
	things = { [MONSTER] = {}, [SCRIPT] = {}, [LEVEL] = {} }
	choices = all_choices[name]
	if not choices then
		choices = { shown = {}, names = {}, radius = {} }
		all_choices[name] = choices
	end
end

local function set(kind, number, part, contents)
	local parts = PARTS[kind]
	if not things or not parts or not parts[part] then
		return
	end
	local thing = things[kind][number]
	if not thing then
		thing = { id = number }
		things[kind][number] = thing
	end
	parts[part].unpack(thing, contents)
end

local function read(data)
	local at = 2
	while at <= #data do
		local what
		what, at = string.unpack("<B", data, at)
		if what == START then
			local name
			name, at = string.unpack("<s1", data, at)
			new_start(name)
		elseif what == SET then
			local kind, number, part, contents
			kind, number, part, contents, at = string.unpack("<BI4Bs4", data, at)
			set(kind, number, part, contents)
		elseif what == REMOVE then
			local kind, number
			kind, number, at = string.unpack("<BI4", data, at)
			if things and things[kind] then
				things[kind][number] = nil
			end
		else
			error("unknown change " .. what)
		end
	end
end

bxt.on("demo_data", function(data)
	local message = buffer.tostring(data)
	local problem
	if string.byte(message, 1) ~= VERSION then
		problem = "hlinspect: the data in this demo is from another version of the plugin, so it can't be shown."
	elseif not pcall(read, message) then
		problem = "hlinspect: some of the data in this demo couldn't be read."
	end
	if problem and not warned then
		warned = true
		bxt.print(problem)
	end
end)

function demo.has_data()
	return things ~= nil
end

local function by_number(kind)
	local list = {}
	for _, thing in if things then things[kind] else {} do
		-- Everything has a place, unless something went wrong.
		if thing.origin and thing.index then
			table.insert(list, thing)
		end
	end
	table.sort(list, function(a, b)
		return a.id < b.id
	end)
	return list
end

function demo.monsters()
	local list = by_number(MONSTER)
	for _, monster in list do
		-- Older demos only have what it's thinking, where 8 is dead.
		monster.dead = monster.deadflag or monster.state == 8
		monster.route = if monster.waypoints then { monster.origin, table.unpack(monster.waypoints) } else nil
	end
	return list
end

function demo.scripts()
	return by_number(SCRIPT)
end

-- The rest of the level: player, sounds, bigmomma, boxes, nodes and links. Any of them can be missing.
function demo.level()
	return if things then things[LEVEL][0] or {} else {}
end

-- The name that the player gave it, now or while recording.
function demo.name(monster)
	return choices.names[monster.id] or monster.name
end

function demo.label(monster)
	local name = choices.names[monster.id]
	if not name and monster.label then
		return monster.label
	end
	name = name or monster.name
	if name then
		return `{name} ({monster.classname})`
	end
	return if monster.targetname then `{monster.classname} - {monster.targetname}` else monster.classname
end

-- Whether it was tracked while recording, or chosen now.
function demo.is_tracked(monster)
	local chosen = choices.shown[monster.id]
	if chosen ~= nil then
		return chosen
	end
	return monster.label ~= nil and not choices.hide_recorded
end

function demo.track(monster)
	choices.shown[monster.id] = true
end

function demo.hide(monster)
	choices.shown[monster.id] = false
end

function demo.rename(monster, name)
	choices.names[monster.id] = if name ~= "" then name else nil
end

function demo.track_none()
	table.clear(choices.shown)
	table.clear(choices.names)
	choices.hide_recorded = true
end

-- The scripted sequences with their radius, by id.
function demo.radius()
	return choices.radius
end

return demo
