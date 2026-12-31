-- Remembers the tracked monsters, and the ones that only have a name from the player. Loading a level or a save makes all entities anew, so the monsters are found again
-- by what they are and where they've been.

local CLOSE = 128 -- How far a monster can be from where it was seen.
local STEP = 32 -- A position is remembered after the monster has moved this much.
local SAMPLE_LIMIT = 2000 -- For every monster on every map.
local ATTEMPTS = 30 -- Frames to look for the monsters after loading.

local track = {}

local records = {}
local attempts = 0
local map -- Where the monsters were last seen.
local player_origin
local before -- The map and the position of the player before loading.

local function same_entity(a, b)
	return a ~= nil and a.valid and a.index == b.index
end

-- The remembered monster of the entity, or nil.
function track.find(entity)
	for _, record in records do
		if same_entity(record.entity, entity) then
			return record
		end
	end
	return nil
end

-- These don't change while the monster is alive.
local function matches(record, entity)
	return entity.classname == record.classname and entity.targetname == record.targetname
		and entity.globalname == record.globalname and entity.model == record.model
end

local function observe(record, map_name, time)
	local origin = record.entity.origin
	record.body, record.skin = record.entity.body, record.entity.skin
	record.last = { map = map_name, origin = origin }

	local samples = record.samples[map_name]
	if not samples then
		samples = {}
		record.samples[map_name] = samples
	end
	local newest = samples[#samples]
	if newest and vector.magnitude(origin - newest.origin) < STEP and time >= newest.time and time - newest.time < 1 then
		return
	end
	table.insert(samples, { origin = origin, time = time })
	if #samples > SAMPLE_LIMIT then
		table.remove(samples, 1)
	end
end

-- How unlikely it is that the entity is the remembered monster. Lower is better, nil is no.
local function score(record, entity, map_name, time, shift)
	local origin = entity.origin
	local best = math.huge
	for _, sample in record.samples[map_name] or {} do
		local distance = vector.magnitude(origin - sample.origin)
		if distance <= CLOSE then
			-- A position from about the same game time is the best, as after loading a save.
			best = math.min(best, distance + (if math.abs(sample.time - time) > 2 then CLOSE else 0))
		end
	end
	-- After a level change, the monsters that came with you are where they were next to you.
	local last = record.last
	if shift and last and before and last.map == before.map then
		local distance = vector.magnitude(origin - (last.origin + shift))
		if distance <= CLOSE then
			best = math.min(best, distance)
		end
	end
	if best == math.huge then
		return nil
	end
	-- These can change, but usually tell identical looking monsters apart.
	if entity.body ~= record.body then
		best += CLOSE
	end
	if entity.skin ~= record.skin then
		best += CLOSE / 4
	end
	return best
end

local function bind(map_name, time, player)
	local shift = nil
	if player and before and before.player and before.map ~= map_name then
		shift = player - before.player
	end

	local pairs_found, taken = {}, {}
	for number, record in records do
		if record.entity then
			taken[record.entity.index] = true
			continue
		end
		for _, entity in bxt.entities(record.classname) do
			if matches(record, entity) then
				local value = score(record, entity, map_name, time, shift)
				if value then
					table.insert(pairs_found, { record = record, entity = entity, score = value, number = number })
				end
			end
		end
	end
	table.sort(pairs_found, function(a, b)
		if a.score ~= b.score then
			return a.score < b.score
		end
		return a.number < b.number
	end)
	for _, pair in pairs_found do
		if not pair.record.entity and not taken[pair.entity.index] then
			pair.record.entity = pair.entity
			taken[pair.entity.index] = true
		end
	end

	-- A monster with a name from the map that only one monster has can be anywhere.
	for _, record in records do
		if record.entity or not record.targetname then
			continue
		end
		local only, count = nil, 0
		for _, entity in bxt.entities(record.classname) do
			if matches(record, entity) then
				only, count = entity, count + 1
			end
		end
		local alike = 0
		for _, other in records do
			if other.classname == record.classname and other.targetname == record.targetname then
				alike += 1
			end
		end
		if count == 1 and alike == 1 and not taken[only.index] then
			record.entity = only
			taken[only.index] = true
		end
	end
end

-- Call when the server has loaded a map.
function track.loaded()
	-- The numbers of the old entities can be given to other ones.
	for _, record in records do
		record.entity = nil
	end
	if map then
		before = { map = map, player = player_origin }
		map = nil
	end
	attempts = ATTEMPTS
end

-- Call every frame of the game.
function track.update()
	local map_name, time = bxt.map(), bxt.time()
	local player = bxt.player_entity()
	if not player then
		return
	end

	if attempts > 0 then
		attempts -= 1
		bind(map_name, time, player.origin)
	end

	map, player_origin = map_name, player.origin
	for _, record in records do
		if record.entity and not record.entity.valid then
			record.entity = nil
		end
		if record.entity then
			observe(record, map_name, time)
		end
	end
end

-- Remembers the monster. It's only shown on its own after setting record.shown.
function track.remember(entity)
	local record = track.find(entity)
	if not record then
		record = {
			entity = entity,
			classname = entity.classname,
			targetname = entity.targetname,
			globalname = entity.globalname,
			model = entity.model,
			samples = {},
		}
		observe(record, bxt.map(), bxt.time())
		table.insert(records, record)
	end
	return record
end

function track.add(entity)
	local record = track.remember(entity)
	record.shown = true
	return record
end

function track.rename(record, name)
	record.name = if name ~= "" then name else nil
	-- Without a name, there's nothing left to remember about the ones that aren't tracked.
	if not record.name and not record.shown then
		table.remove(records, table.find(records, record))
	end
end

-- It's still remembered if it has a name.
function track.hide(record)
	record.shown = false
	track.rename(record, record.name or "")
end

function track.clear()
	table.clear(records)
end

function track.all()
	return records
end

local function game_label(thing)
	return if thing.targetname then `{thing.classname} - {thing.targetname}` else thing.classname
end

local function base_label(record)
	return if record.name then `{record.name} ({record.classname})` else game_label(record)
end

-- The name of the monster, with a number if there are more with the same one.
function track.label(record)
	local label = base_label(record)
	local number, count = 0, 0
	for _, other in records do
		if base_label(other) == label then
			count += 1
			if other == record then
				number = count
			end
		end
	end
	return if count > 1 then `{label} #{number}` else label
end

-- Also for monsters that aren't remembered.
function track.entity_label(entity)
	local record = track.find(entity)
	return if record then track.label(record) else game_label(entity)
end

return track
