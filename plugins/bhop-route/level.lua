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
-- Walls that something in the level can remove. They only count as open when there's no way without them.
local REMOVABLE = { func_wall_toggle = true }

local MOVING = { "func_door", "func_plat", "func_platrot", "func_trackchange", "func_train", "func_tracktrain" }
local MIN_FLOOR = 0.7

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

level.open_walls = false
level.closed_walls = false -- Whether one of them was in the way.

local passable = {}
local hurts, ladders, movers = {}, {}, {}

local function boxes(classname, use)
	local found = {}
	for _, entity in bxt.entities(classname) or {} do
		local min, max = entity.absmin, entity.absmax
		if min and max and (not use or use(entity)) then
			table.insert(found, { min = min, max = max, entity = entity })
		end
	end
	return found
end

-- Entities can change at any time, so this is called before each calculation.
function level.refresh(max_damage)
	level.open_walls, level.closed_walls = false, false
	passable = {}
	hurts = boxes("trigger_hurt", function(entity)
		return entity.solid ~= SOLID_NOT and (entity.dmg or 0) > max_damage
	end)
	ladders = boxes("func_ladder")

	movers = {}
	for _, classname in MOVING do
		for _, box in boxes(classname, function(entity)
			local size = entity.absmax - entity.absmin
			local direction = entity.movedir
			-- Sliding and swinging doors aren't elevators.
			return size.x >= 48 and size.y >= 48 and (classname ~= "func_door" or (direction and math.abs(direction.z) > 0.9))
		end) do
			table.insert(movers, box)
		end
	end
end

-- Elevators, trains and other things that carry the player.
function level.movers()
	return movers
end

-- The places where the player's origin touches an exit. Closed exits only work when something in the level uses them.
function level.exits()
	local exits = boxes("trigger_changelevel")
	local size = vector.create(level.HALF_WIDTH, level.HALF_WIDTH, level.STAND_HEIGHT)
	for _, exit in exits do
		exit.min -= size
		exit.max += size
		exit.center = (exit.min + exit.max) * 0.5
		exit.closed = bit32.band(exit.entity.spawnflags or 0, CHANGELEVEL_USE_ONLY) ~= 0 or exit.entity.solid == SOLID_NOT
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
		local classname = entity.classname
		known = PASSABLE[classname] and "door" or REMOVABLE[classname] and (entity.targetname or "") ~= "" and "wall" or false
		passable[index] = known
	end
	level.closed_walls = level.closed_walls or known == "wall"
	return known == "door" or (known == "wall" and level.open_walls)
end

local function hit_passable(result)
	local entity = result.entity
	return if entity and (result.fraction < 1 or result.start_solid) and is_passable(entity) then entity else nil
end

-- The rest of a trace, without the entity that it hit. Only one entity can be ignored, so with two of them, for example a
-- double door, the walls behind them are found with a line instead of the size of the player.
local function without(result, entity, from, to, hull)
	local start = if result.start_solid then from else result.endpos
	local rest = trace(start, to, { hull = hull, ignore_monsters = true, ignore = entity })
	local other = hit_passable(rest)
	if other and other ~= entity then
		local line = trace(start, to, { hull = "point", ignore_monsters = true, ignore = other })
		if line.fraction == 1 or line.entity == entity or hit_passable(line) then
			rest = { fraction = 1, endpos = to, normal = vector.zero }
		else
			local length = vector.magnitude(to - start)
			local flat = math.abs(line.normal.z) < MIN_FLOOR
			local size = if flat then level.HALF_WIDTH elseif hull == "stand" then level.STAND_HEIGHT else level.DUCK_HEIGHT
			local fraction = math.max(line.fraction - size / math.max(length, 1), 0)
			rest = { fraction = fraction, endpos = start + (to - start) * fraction, normal = line.normal, entity = line.entity }
		end
	end
	if start ~= from then
		-- As a part of the whole way.
		local fraction = result.fraction + (1 - result.fraction) * rest.fraction
		rest = { fraction = fraction, endpos = rest.endpos, normal = rest.normal, entity = rest.entity, start_solid = rest.start_solid }
	end
	return rest
end

-- Goes through doors and things that break, because they are usually open or broken when the player gets there. But they
-- are solid from above, unless the player wants to fall through them.
function level.trace(from, to, hull, falling, ignore)
	local result = trace(from, to, if ignore then { hull = hull, ignore_monsters = true, ignore = ignore } else HULLS[hull])
	local entity = hit_passable(result)
	if not entity or (not falling and not result.start_solid and result.normal.z > MIN_FLOOR) then
		return result
	end
	return without(result, entity, from, to, hull)
end

-- For floors and ceilings, where doors are solid. Except when the player is in the door, because then it must be open.
function level.trace_solid(from, to, hull)
	local result = trace(from, to, HULLS[hull])
	if result.start_solid then
		local entity = hit_passable(result)
		if entity then
			return without(result, entity, from, to, hull)
		end
	end
	return result
end

-- The thing under the player that can open or break, if there is one.
function level.trapdoor(origin, hull)
	return hit_passable(trace(origin, origin - vector.create(0, 0, 4), HULLS[hull]))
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

-- The ladders that aren't farther away than this.
function level.ladders_near(origin, distance)
	local found = {}
	for _, box in ladders do
		if vector.magnitude(vector.clamp(origin, box.min, box.max) - origin) < distance then
			table.insert(found, box)
		end
	end
	return found
end

function level.in_water(origin)
	return trace(origin, origin - vector.create(0, 0, 1), HULLS.point).in_water
end

-- Whether a fall that ends here is harmless, however deep it is. It's enough if the feet are in the water.
function level.soft(origin, hull)
	local feet = (if hull == "duck" then level.DUCK_HEIGHT else level.STAND_HEIGHT) - 2
	return level.ladder(origin) ~= nil or level.in_water(origin - vector.create(0, 0, feet))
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
