-- What the route needs to know about the level: traces that go through doors, dangerous places, ladders and exits.

local level = {}

local SOLID_NOT = 0
local CHANGELEVEL_USE_ONLY = 2

local PASSABLE = {
	func_door = true,
	func_door_rotating = true,
	momentary_door = true,
	func_breakable = true,
}

-- Monsters and the player aren't in the way, only the level itself.
local HULLS = {
	stand = { hull = "stand", ignore_monsters = true },
	duck = { hull = "duck", ignore_monsters = true },
	point = { hull = "point", ignore_monsters = true },
}

-- From the origin of the player to the sides of the hulls.
level.HALF_WIDTH = 16
level.STAND_HEIGHT = 36
level.DUCK_HEIGHT = 18

-- Scripts can't measure time. Traces take most of it, so counting them tells how long the calculation has run.
-- Other slow work adds to this number too.
level.traces = 0

local function trace(from, to, options)
	level.traces += 1
	return bxt.trace(from, to, options)
end

local passable = {}
local hurts, ladders = {}, {}

local function boxes(classname, use)
	local found = {}
	for _, entity in bxt.entities(classname) or {} do
		local min, max = entity.absmin, entity.absmax
		if min and max and (not use or use(entity)) then
			table.insert(found, { min = min, max = max })
		end
	end
	return found
end

-- Entities can change at any time, so this is called before each calculation.
function level.refresh()
	passable = {}
	hurts = boxes("trigger_hurt", function(entity)
		return entity.solid ~= SOLID_NOT and (entity.dmg or 0) > 0
	end)
	ladders = boxes("func_ladder")
end

-- The places where the player's origin touches an exit.
function level.exits()
	local exits = boxes("trigger_changelevel", function(entity)
		return bit32.band(entity.spawnflags or 0, CHANGELEVEL_USE_ONLY) == 0 and entity.solid ~= SOLID_NOT
	end)
	local size = vector.create(level.HALF_WIDTH, level.HALF_WIDTH, level.STAND_HEIGHT)
	for _, exit in exits do
		exit.min -= size
		exit.max += size
		exit.center = (exit.min + exit.max) * 0.5
	end
	return exits
end

local function is_passable(entity)
	local index = entity.index
	if index == 0 then
		return false
	end
	local known = passable[index]
	if known == nil then
		known = PASSABLE[entity.classname] == true
		passable[index] = known
	end
	return known
end

-- Goes through doors and things that break, because they are usually open or broken when the player gets there.
function level.trace(from, to, hull)
	local result = trace(from, to, HULLS[hull])
	local entity = result.entity
	if not entity or (result.fraction == 1 and not result.start_solid) or not is_passable(entity) then
		return result
	end

	local rest = trace(result.endpos, to, { hull = hull, ignore_monsters = true, ignore = entity })
	local other = rest.entity
	if other and (rest.fraction < 1 or rest.start_solid) and is_passable(other) then
		-- Only one entity can be ignored, so the second half of a double door counts as open.
		return { fraction = 1, endpos = to, normal = vector.zero }
	end
	-- As a part of the whole way.
	rest.fraction = result.fraction + (1 - result.fraction) * rest.fraction
	return rest
end

-- Only for floors and ceilings, where doors are solid.
function level.trace_solid(from, to, hull)
	return trace(from, to, HULLS[hull])
end

local function inside(list, origin, half_width, half_height)
	for _, box in list do
		local min, max = box.min, box.max
		if
			origin.x + half_width > min.x and origin.x - half_width < max.x
			and origin.y + half_width > min.y and origin.y - half_width < max.y
			and origin.z + half_height > min.z and origin.z - half_height < max.z
		then
			return box
		end
	end
	return nil
end

function level.hurts(origin)
	return #hurts > 0 and inside(hurts, origin, level.HALF_WIDTH, level.DUCK_HEIGHT) ~= nil
end

function level.ladder(origin)
	return #ladders > 0 and inside(ladders, origin, level.HALF_WIDTH + 2, level.STAND_HEIGHT) or nil
end

function level.in_water(origin)
	return trace(origin, origin - vector.create(0, 0, 1), HULLS.point).in_water
end

-- Whether a line goes through a box. Returns the point where it goes in.
function level.enters(box, from, to)
	local first, last = 0, 1
	local delta = to - from
	for _, axis in { "x", "y", "z" } do
		local start, move = from[axis], delta[axis]
		local min, max = box.min[axis], box.max[axis]
		if math.abs(move) < 1e-6 then
			if start < min or start > max then
				return nil
			end
		else
			local a, b = (min - start) / move, (max - start) / move
			first = math.max(first, math.min(a, b))
			last = math.min(last, math.max(a, b))
			if first > last then
				return nil
			end
		end
	end
	return from + delta * first
end

return level
