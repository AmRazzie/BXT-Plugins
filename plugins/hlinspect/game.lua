-- Reads the monsters, scripted sequences, sounds and nodes from the memory of the game's server library.
-- From HLInspect, licensed under the GNU GPL version 3. See LICENSE.txt.

local flags = require("flags")

local memory = bxt.memory
local FIELD_EHANDLE, FIELD_INTEGER = 4, 10
local EDICT_ENTVARS = 0x80 -- Where the variables of an entity are in edict_t.
local NODE_LIMIT = 4096
local LINK_LIMIT = 65536
local ROUTE_SIZE = 8
local WAYPOINT_IS_GOAL = 128
local SOUND_COUNT = 64
local SOUND_SIZE = 0x20

local game = {}

-- Where things are, counted from the monster's m_MonsterState. This is the same in all games that didn't change the
-- monster code much, only the place of m_MonsterState differs.
local SCHEDULE = 0xc
local SCHEDULE_INDEX = 0x10

-- CBaseMonster::ChangeSchedule, which has the offset of m_pSchedule in it.
local CHANGE_SCHEDULE = {
	{ pattern = "8B 44 24 04 33 D2 89 81 74 01 00 00 89 91 78 01 00 00 89 91 70 01 00 00 89 91 7C 01 00 00 89 91 88 02 00 00",
		name = "Condition Zero Deleted Scenes", state = 0x168, cine = 0x148, audible = 0xd4, radius = 0x34c, node_size = 0x60 },
	{ pattern = "8B 44 24 04 53 57 8B F9 33 DB 89 87 4C 01 00 00 89 9F 50 01 00 00 89 9F 48 01 00 00 89 9F BC 00 00 00",
		name = "Gunman Chronicles", state = 0x140, radius = 0x284, interruptible = 0x2a4 },
	{ pattern = "8B 81 84 01 00 00 33 D2 3B C2 56 74 55 8B 00 3B C2 74 4F 8B B1 88 01 00 00 57 8B 3C F0",
		name = "Opposing Force", state = 0x178, radius = 0x2d8 },
	{ pattern = "8B 81 48 01 00 00 33 D2 3B C2 56 74 55 8B 00 3B C2 74 4F 8B B1 4C 01 00 00 57 8B 3C F0",
		name = "Opposing Force (WON)", state = 0x13c, radius = 0x29c },
	-- Half-Life and mods based on it. The first number in the pattern is the offset of m_pSchedule.
	{ pattern = "8B 44 24 04 33 D2 89 81 ?? ?? 00 00 89 91 ?? ?? 00 00 89 91 ?? ?? 00 00 89 91 ?? ?? 00 00 89 91 ?? ?? 00 00",
		name = "Half-Life", schedule_at = 8 },
}

-- CBasePlayer::ForceClientDllUpdate in the versions where m_flRadius is somewhere else.
local FORCE_UPDATE = {
	{ pattern = "83 C8 FF C7 81 70 04 00 00 01 00 00 00 89 81 9C 04 00 00 89 81 A0 04 00 00 8B 81 78 04 00 00", radius = 0x2ac },
	{ pattern = "83 C8 FF 89 81 D0 04 00 00 89 81 D4 04 00 00 8B 81 AC 04 00 00 0C C0 89 81 AC 04 00 00", radius = 0x2dc },
	{ pattern = "8B D1 83 C9 FF 57 8B 82 CC 05 00 00 89 8A 64 06 00 00 0C C0 89 8A 68 06 00 00", radius = 0x350 },
}

-- CBaseMonster::RouteNew followed by FRouteClear.
local ROUTE_NEW = {
	"33 C0 89 81 ?? ?? ?? ?? 89 81 ?? ?? ?? ?? C3 90 8B 81 ?? ?? ?? ?? C1 E0 04",
	"33 C0 89 81 ?? ?? ?? ?? 89 81 ?? ?? ?? ?? C3 90 8B 81 ?? ?? ?? ?? 83 C0 14",
	"33 C0 89 81 ?? ?? ?? ?? 89 81 ?? ?? ?? ?? C3 90 8B 81 ?? ?? ?? ?? 83 C0 16",
}

-- CSoundEnt::ActiveList. The last number is the offset of m_iActiveSound.
local ACTIVE_LIST = {
	"A1 ?? ?? ?? ?? 85 C0 75 04 83 C8 FF C3 8B 40 58 C3",
	"A1 ?? ?? ?? ?? 85 C0 75 04 83 C8 FF C3 8B 40 24 C3",
	"A1 ?? ?? ?? ?? 85 C0 75 04 83 C8 FF C3 8B 40 64 C3",
	"A1 ?? ?? ?? ?? 85 C0 75 04 83 C8 FF C3 8B 40 50 C3",
}

local function read_u32(address)
	local data = memory.read(address, 4)
	return if data then buffer.readu32(data, 0) else nil
end

local function read_vector(data, offset)
	return vector.create(
		buffer.readf32(data, offset),
		buffer.readf32(data, offset + 4),
		buffer.readf32(data, offset + 8)
	)
end

local function find_layout()
	for _, version in CHANGE_SCHEDULE do
		local address = memory.find("server", version.pattern)
		if not address then
			continue
		end

		local layout = table.clone(version)
		if version.schedule_at then
			local data = memory.read(address + version.schedule_at, 16)
			if not data then
				continue
			end
			local schedule, index, conditions = buffer.readu32(data, 0), buffer.readu32(data, 6), buffer.readu32(data, 12)
			if index ~= schedule + 4 or conditions ~= schedule - 4 then
				continue
			end
			layout.state = schedule - SCHEDULE
			layout.radius = layout.state + 0x13c
		end
		layout.cine = layout.cine or 0x124
		layout.audible = layout.audible or 0xb0

		for _, update in FORCE_UPDATE do
			if memory.find("server", update.pattern) then
				layout.radius = update.radius
				layout.interruptible = nil
				break
			end
		end
		layout.interruptible = layout.interruptible or layout.radius + 0x1c

		for _, pattern in ROUTE_NEW do
			local route = memory.find("server", pattern)
			local data = route and memory.read(route, 16)
			if data then
				-- Both must be inside of the part of the monster that is read below.
				local first = buffer.readu32(data, 4) - 0xc - layout.state
				local index = buffer.readu32(data, 10) - layout.state
				if first >= 0 and first < 0x180 and index >= 0 and index < 0x200 then
					layout.route, layout.route_index = first, index
					break
				end
			end
		end

		return layout
	end
	return nil
end

local function find_sounds()
	for _, pattern in ACTIVE_LIST do
		local address = memory.find("server", pattern)
		local data = address and memory.read(address, 17)
		if data then
			local active = buffer.readu8(data, 15)
			-- m_iActiveSound is followed by m_cLastActiveSounds and m_fShowReport, and then by the sounds.
			return { pointer = buffer.readu32(data, 1), active = active, pool = active + 12 }
		end
	end
	return nil
end

-- The game has a list of what it saves of every class, with the names and places of the variables. This returns the place of the
-- first variable with this name, or nil.
local function saved_field(name, kind)
	local function pattern(bytes)
		return (string.gsub(bytes, ".", function(byte)
			return string.format("%02X ", string.byte(byte))
		end))
	end
	local text = memory.find("server", pattern(`\0{name}\0`))
	-- TYPEDESCRIPTION: kind, name, offset.
	local field = text and memory.find("server", pattern(string.pack("<I4I4", kind, text + 1)))
	local offset = field and read_u32(field + 8)
	return if offset and offset < 0x2000 then offset else nil
end

-- Finding takes a while, so it's done once for every loaded server library.
local library, library_size, layout, sounds, squad, irritation

local function update()
	local base, size = memory.module("server")
	if base == library and size == library_size then
		return
	end
	library, library_size, layout, sounds, squad, irritation = base, size, nil, nil, nil, nil
	if not base then
		return
	end

	layout = find_layout()
	sounds = find_sounds()
	squad = saved_field("m_hSquadLeader", FIELD_EHANDLE)
	irritation = saved_field("m_irritation", FIELD_INTEGER)
	if not layout then
		bxt.print("hlinspect: this version of the game isn't supported, so monsters and scripts have no details.")
	elseif not layout.route then
		bxt.print("hlinspect: couldn't find the monster routes in this version of the game.")
	end
	if not sounds then
		bxt.print("hlinspect: couldn't find the sounds in this version of the game.")
	end
end

-- The name of the found monster code, for hli_status.
function game.describe()
	update()
	return {
		monsters = if layout then string.format("%s, m_MonsterState at 0x%x", layout.name, layout.state) else "not found",
		routes = if layout and layout.route then "found" else "not found",
		sounds = if sounds then "found" else "not found",
		squads = if squad then string.format("m_hSquadLeader at 0x%x", squad) else "not found",
		nihilanth = if irritation then string.format("m_irritation at 0x%x", irritation) else "not found",
		nodes = if memory.world_graph() then "found" else "not found, load a map first",
	}
end

game.STATES = {
	[0] = "None", "Idle", "Combat", "Alert", "Hunt", "Prone", "Script", "Playdead", "Dead",
}

-- Returns nil if it can't be read. The other functions for monsters take this table.
function game.monster(entity)
	update()
	local address = entity.private_data
	if not layout or not address then
		return nil
	end
	local data = memory.read(address + layout.state, 0x210)
	if not data then
		return nil
	end

	return {
		entity = entity,
		data = data,
		state = buffer.readi32(data, 0),
		cine = buffer.readu32(data, layout.cine),
		audible = buffer.readi32(data, layout.audible),
	}
end

-- The leader of the monster's squad, which can be the monster itself. Nil if it isn't in a squad.
function game.leader(entity)
	update()
	local further, address = flags.SQUADS[entity.classname or ""], entity.private_data
	if not squad or not further or not address then
		return nil
	end
	-- EHANDLE: edict_t and its serial number, which changes when another entity takes the place.
	local handle = memory.read(address + squad + further, 8)
	local edict = if handle then buffer.readu32(handle, 0) else 0
	if edict == 0 or read_u32(edict + 4) ~= buffer.readu32(handle, 4) then
		return nil
	end
	local leader = bxt.entity_from_address(edict + EDICT_ENTVARS)
	return if leader and flags.SQUADS[leader.classname or ""] then leader else nil
end

-- Nihilanth has no schedules or tasks, and does what these tell.
function game.nihilanth(entity)
	update()
	local address = entity.private_data
	if not irritation or not address or entity.classname ~= "monster_nihilanth" then
		return nil
	end
	-- m_irritation, m_iLevel, m_iTeleport, m_hRecharger, m_hSphere[20], m_iActiveSpheres.
	local data = memory.read(address + irritation, 0xb8)
	if not data then
		return nil
	end
	return {
		irritation = buffer.readi32(data, 0), level = buffer.readi32(data, 4), spheres = buffer.readi32(data, 0xb4),
	}
end

-- Name of the schedule, number of the current task and its data.
function game.schedule(monster)
	local address = buffer.readu32(monster.data, SCHEDULE)
	local index = buffer.readi32(monster.data, SCHEDULE_INDEX)
	-- Schedule_t: task list, number of tasks, two masks, name.
	local schedule = address ~= 0 and memory.read(address, 20)
	if not schedule then
		return nil
	end

	local name = memory.string(buffer.readu32(schedule, 16), 128) or "?"
	if index < 0 or index >= buffer.readi32(schedule, 4) then
		return name
	end
	local task = memory.read(buffer.readu32(schedule, 0) + index * 8, 8)
	if not task then
		return name
	end
	return name, buffer.readi32(task, 0), buffer.readf32(task, 4)
end

-- The points where the monster is going to, starting with its own position, or nil if it isn't going anywhere.
function game.route(monster)
	if not layout.route then
		return nil
	end
	local data = monster.data
	local index = buffer.readi32(data, layout.route_index)
	if index < 0 then
		return nil
	end

	local points = { monster.entity.origin }
	for i = index, ROUTE_SIZE - 1 do
		local waypoint = layout.route + i * 0x10
		local kind = buffer.readi32(data, waypoint + 12)
		if kind == 0 then
			break
		end
		table.insert(points, read_vector(data, waypoint))
		if bit32.btest(kind, WAYPOINT_IS_GOAL) then
			break
		end
	end
	return if #points > 1 then points else nil
end

-- Whether monsters can interrupt the scripted sequence, and its radius.
function game.script(address)
	update()
	if not layout or not address or address == 0 then
		return nil
	end
	local data = memory.read(address + layout.radius, 0x24)
	if not data then
		return nil
	end
	return buffer.readi32(data, layout.interruptible - layout.radius) ~= 0, buffer.readf32(data, 0)
end

local function read_sounds()
	local address = sounds and read_u32(sounds.pointer)
	if not address or address == 0 then
		return nil
	end
	return memory.read(address + sounds.active, sounds.pool - sounds.active + SOUND_COUNT * SOUND_SIZE)
end

-- All sounds that monsters can hear at the moment.
function game.sounds()
	update()
	local list = {}
	local data = read_sounds()
	if not data then
		return list
	end

	local index = buffer.readi32(data, 0)
	while index >= 0 and index < SOUND_COUNT and #list < SOUND_COUNT do
		local at = 12 + index * SOUND_SIZE
		table.insert(list, {
			origin = read_vector(data, at),
			kind = buffer.readi32(data, at + 0xc),
			volume = buffer.readi32(data, at + 0x10),
		})
		index = buffer.readi32(data, at + 0x18)
	end
	return list
end

-- Positions of all sounds by their number, for the monster's audible.
function game.sound_positions()
	update()
	local data = read_sounds()
	return function(index)
		if not data or index < 0 or index >= SOUND_COUNT then
			return nil
		end
		return read_vector(data, 12 + index * SOUND_SIZE)
	end
end

-- The node graph. Reading it takes a while, so it's only done after something in its header changes.
-- Links are a buffer with the positions of both ends, which is the fastest to draw. Pairs has the numbers of their nodes.
local NO_LINKS = buffer.create(0)
local function empty_graph()
	return { nodes = {}, links = NO_LINKS, pairs = NO_LINKS, entities = {} }
end
local NO_GRAPH = empty_graph()
local graph = NO_GRAPH
local graph_header

-- Makes the positions from a buffer with two 16-bit numbers of nodes for each link.
function game.links(nodes, pairs_of_nodes)
	local count = buffer.len(pairs_of_nodes) // 4
	local used, ends = 0, buffer.create(count * 24)
	for i = 0, count - 1 do
		local from = nodes[buffer.readu16(pairs_of_nodes, i * 4) + 1]
		local to = nodes[buffer.readu16(pairs_of_nodes, i * 4 + 2) + 1]
		if from and to then
			for _, point in { from, to } do
				buffer.writef32(ends, used, point.x)
				buffer.writef32(ends, used + 4, point.y)
				buffer.writef32(ends, used + 8, point.z)
				used += 12
			end
		end
	end
	local links = buffer.create(used)
	buffer.copy(links, 0, ends, 0, used)
	return links
end

-- The same graph can come back after loading a map, but with new entities.
function game.forget_graph()
	graph_header = nil
end

function game.graph()
	local address = memory.world_graph()
	local data = address and memory.read(address, 0x20)
	if not data then
		return NO_GRAPH
	end

	local header = buffer.tostring(data)
	if header == graph_header then
		return graph
	end
	graph_header = header
	graph = empty_graph()

	local node_count, link_count = buffer.readi32(data, 0x18), buffer.readi32(data, 0x1c)
	if node_count <= 0 or node_count > NODE_LIMIT then
		return graph
	end
	update()
	local node_size = if layout and layout.node_size then layout.node_size else 0x58
	local nodes = memory.read(buffer.readu32(data, 0xc), node_count * node_size)
	if not nodes then
		return graph
	end
	for i = 0, node_count - 1 do
		graph.nodes[i + 1] = read_vector(nodes, i * node_size)
	end

	if link_count <= 0 or link_count > LINK_LIMIT then
		return graph
	end
	local links = memory.read(buffer.readu32(data, 0x10), link_count * 0x18)
	if not links then
		return graph
	end
	local found, used, numbers = {}, 0, buffer.create(link_count * 4)
	for i = 0, link_count - 1 do
		local from, to = buffer.readi32(links, i * 0x18), buffer.readi32(links, i * 0x18 + 4)
		if graph.nodes[from + 1] and graph.nodes[to + 1] then
			buffer.writeu16(numbers, used, from)
			buffer.writeu16(numbers, used + 2, to)
			used += 4
		end

		-- Something in the way, for example a door.
		local blocker = buffer.readu32(links, i * 0x18 + 8)
		if blocker ~= 0 and not found[blocker] then
			found[blocker] = true
			local entity = bxt.entity_from_address(blocker)
			if entity then
				table.insert(graph.entities, entity)
			end
		end
	end
	graph.pairs = buffer.create(used)
	buffer.copy(graph.pairs, 0, numbers, 0, used)
	graph.links = game.links(graph.nodes, graph.pairs)
	return graph
end

return game
