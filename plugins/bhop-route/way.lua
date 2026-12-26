-- Finds where the player can go: a map of places about one step apart, and how far each of them is from the goal.
--
-- It searches from the start towards the goal, and then goes back from the goal through the same steps. So every place
-- that was found knows the next step on its shortest way, and bunnyhops can use that also when they leave the way.

local level = require("level")

local way = {}

local STEP = 32 -- Units between two places.
local STEP_HEIGHT = 18
local KNEE_HEIGHT = 20 -- The player can walk over things that are lower than this.
local WATER_JUMP = 24 -- How far above the water the player can climb out of it.
local JUMP_HEIGHT = 44 -- A jump goes 45 units up.
local DUCK_JUMP_HEIGHT = 62 -- Ducking in the air lifts the feet 18 units more.
local WINDOW_HEIGHT = 48
local GAP = 288 -- The longest gap to jump over. The bunnyhops check if they are fast enough for it.
local SAME_HEIGHT = 40 -- Two places on top of each other are at least this far apart.
local MAX_PLACES = 12000
local MIN_FLOOR = 0.7 -- Steeper floors than this can't be stood on.

-- How much longer than its real length each kind of step is, compared with bunnyhopping.
local DUCK_COST, SWIM_COST, LADDER_COST, RIDE_COST = 4, 3, 2.5, 4
local JUMP_COST, DUCK_JUMP_COST, GAP_COST = 40, 90, 40
local WAIT_COST = 400 -- For something that moves to come.
local BREAK_COST = 120
-- For places that hurt the player a bit: once for going in, and how much longer the way is there.
local HURT_COST, HURT_LENGTH = 250, 1.5
local LADDER_REACH = 300 -- A jump to a ladder.

local UP = vector.create(0, 0, 1)
local DEEP = 4096
local SLIDE = 48

local DIRECTIONS = {}
for x = -1, 1 do
	for y = -1, 1 do
		if x ~= 0 or y ~= 0 then
			table.insert(DIRECTIONS, vector.create(x, y, 0))
		end
	end
end

-- The number of the direction that goes back is this minus the number of the direction.
local OPPOSITE = #DIRECTIONS + 1

-- A binary heap of places, the smallest value first.
local function push(heap, value, place)
	local i = #heap + 1
	while i > 1 do
		local parent = i // 2
		if heap[parent].value <= value then
			break
		end
		heap[i] = heap[parent]
		i = parent
	end
	heap[i] = { value = value, place = place }
end

local function pop(heap)
	local top = heap[1]
	local last = table.remove(heap)
	local count = #heap
	if count > 0 then
		local i = 1
		while true do
			local child = i * 2
			if child > count then
				break
			end
			if child < count and heap[child + 1].value < heap[child].value then
				child += 1
			end
			if heap[child].value >= last.value then
				break
			end
			heap[i] = heap[child]
			i = child
		end
		heap[i] = last
	end
	return top.value, top.place
end

local function cell(x, y)
	return (x // STEP + 4096) * 8192 + (y // STEP + 4096)
end

local function find(cells, origin, hull)
	local list = cells[cell(origin.x, origin.y)]
	if list then
		for _, place in list do
			local offset = place.origin - origin
			if
				math.abs(offset.z) < SAME_HEIGHT
				-- Vents can have corners that are smaller than a step.
				and (hull ~= "duck" or place.hull ~= "duck" or offset.x * offset.x + offset.y * offset.y < 256)
			then
				return place
			end
		end
	end
	return nil
end

-- The floor under a point, or nil if there isn't one to stand on. Also returns where the fall ended.
local function floor_under(origin, depth, hull)
	local down = level.trace_solid(origin, origin - UP * depth, hull)
	if down.start_solid or down.fraction == 1 or down.normal.z <= 0 then
		return nil, down.endpos
	end
	-- Slide down a steep slope for a bit. The player can stay in the groove between two of them, for example in a pipe.
	local normal, bottom = down.normal, down.endpos
	for _ = 1, 3 do
		if normal.z >= MIN_FLOOR then
			return bottom, bottom
		end
		local slope = vector.create(normal.x * normal.z, normal.y * normal.z, normal.z * normal.z - 1)
		local slid = level.trace_solid(bottom + normal * 0.1, bottom + normal * 0.1 + slope * SLIDE, hull)
		if slid.start_solid or slid.fraction == 1 or slid.normal.z < 0 then
			return nil, down.endpos
		end
		bottom = slid.endpos
		if normal.x * slid.normal.x + normal.y * slid.normal.y < 0 and slid.normal.z > 0 then
			return bottom, bottom
		end
		normal = slid.normal
	end
	return nil, down.endpos
end

-- The same, but the fall can be deeper if it ends in water or at a ladder.
local function safe_floor_under(origin, depth, hull)
	local floor, bottom = floor_under(origin, depth, hull)
	if floor or bottom.z > origin.z - depth + 1 then
		return floor, bottom
	end
	floor = floor_under(bottom, DEEP, hull)
	if floor and level.soft(floor, hull) then
		return floor, floor
	end
	return nil, bottom
end

-- The floors next to a column, for getting off a ladder or an elevator, or out of the water.
local function floors_beside(x, y, bottom, top, reach_x, reach_y, ignore)
	local floors = {}
	for z = bottom, top, STEP * 0.75 do
		local from = vector.create(x, y, math.min(z, top))
		for _, direction in DIRECTIONS do
			if direction.x == 0 or direction.y == 0 then
				local side = level.trace(from, from + vector.create(direction.x * reach_x, direction.y * reach_y, 0), "stand", false, ignore)
				if side.fraction == 1 then
					local floor = floor_under(side.endpos, 40, "stand")
					if floor and level.hurts(floor, "stand") ~= "deadly" then
						local known = false
						for _, other in floors do
							known = known or vector.magnitude(other - floor) < 20
						end
						if not known then
							table.insert(floors, floor)
						end
					end
				end
			end
		end
	end
	return floors
end

local function goal_on(goals, from, to)
	for _, goal in goals do
		local point = level.enters(goal, from, to)
		if point then
			return goal, point
		end
	end
	return nil
end

-- Calls add(origin, kind, cost, hull, options) for every step that can be taken from the place. It returns the place there.
-- known(origin, hull) returns a place that is already there, or nil.
local function steps(place, goals, max_fall, stops_of, known, add)
	local origin, hull = place.origin, place.hull
	local room = {} -- How far up the player can go from here with each hull. Negative if the hull doesn't fit.

	local function room_for(start, new_hull)
		if not room[new_hull] then
			local up = level.trace_solid(start, start + UP * DUCK_JUMP_HEIGHT, new_hull)
			room[new_hull] = if up.start_solid then -1 else up.endpos.z - start.z
		end
		return room[new_hull]
	end

	-- What is special about a floor, or about a place that is already there. Most of them are found from many sides.
	local function look_at(floor, new_hull)
		local there = known(floor, new_hull)
		local water, hurts
		if there and math.abs(there.origin.z - floor.z) < 8 then
			water = there.water
		else
			water = level.in_water(floor)
		end
		if there and vector.magnitude(there.origin - floor) < 1 then
			hurts = there.hurts
		else
			hurts = level.hurts(floor, new_hull)
		end
		return water, hurts
	end

	-- Returns where the player lands, or nil if they can't or shouldn't land there. Index is the number of the direction, if
	-- the player can also come back the same way.
	local function land(from, lift, kind, extra, new_hull, index)
		-- Going down slopes and stairs is common, so the fall is measured from the place and not from the lift.
		local floor, bottom = safe_floor_under(from, lift + max_fall, new_hull)
		local goal, point = goal_on(goals, from, bottom)
		if goal then
			add(point, kind, vector.magnitude(point - origin) + extra, new_hull, { goal = goal })
			return point
		end
		if not floor then
			return nil
		end
		local across = vector.create(floor.x - origin.x, floor.y - origin.y, 0)
		local distance = vector.magnitude(across)
		if distance < 4 then
			return nil
		end
		local water, hurts = look_at(floor, new_hull)
		if hurts == "deadly" then
			return nil
		end
		if kind == "walk" and origin.z - floor.z > STEP_HEIGHT * 2 then
			kind = "drop"
		end
		local cost = distance + extra
		if new_hull == "duck" and kind ~= "duckjump" then
			kind = "duck"
			cost = distance * DUCK_COST
		elseif water then
			kind = "swim"
			cost = distance * SWIM_COST
		end
		if hurts then
			cost += distance * HURT_LENGTH + (if place.hurts then 0 else HURT_COST)
		end
		local target = add(floor, kind, cost, new_hull, { water = water, hurts = hurts })
		if hurts then
			return nil -- It's better to jump over it.
		end
		if
			index and target and not target.done and hull == "stand" and (kind == "walk" or kind == "swim") and not place.hurts
			and vector.magnitude(target.origin - floor) < 0.5 and math.abs(floor.z - origin.z) <= STEP_HEIGHT
		then
			target.back = target.back or {}
			target.back[OPPOSITE - index] = place
		end
		return floor
	end

	-- Moves up, across and down with one height and hull. Returns whether nothing was in the way, and the landing.
	local function move(from, across, lift, kind, extra, new_hull, index)
		local start = from
		if new_hull ~= hull then
			-- The middle of the hull is lower while ducking.
			start += UP * (if new_hull == "duck" then level.DUCK_HEIGHT - level.STAND_HEIGHT else level.STAND_HEIGHT - level.DUCK_HEIGHT)
		end
		local raised
		if from == origin then
			local height = room_for(start, new_hull)
			if height < 0 then
				return false
			end
			raised = start + UP * math.min(lift, height)
		else
			local up = level.trace_solid(start, start + UP * lift, new_hull)
			if up.start_solid then
				return false
			end
			raised = up.endpos
		end
		local forward = level.trace(raised, raised + across, new_hull)
		if forward.start_solid then
			return false
		end
		local goal, point = goal_on(goals, raised, forward.endpos)
		if goal then
			add(point, kind, vector.magnitude(point - origin) + extra, new_hull, { goal = goal })
			return true, point
		end
		if forward.fraction < 1 then
			-- Places next to walls are useful too, because doors and corners are there.
			if lift <= STEP_HEIGHT then
				local normal = forward.normal
				local rest = across * (1 - forward.fraction)
				local slid = level.trace(forward.endpos, forward.endpos + rest - normal * vector.dot(rest, normal), new_hull).endpos
				if vector.magnitude(slid - raised) >= 8 then
					land(slid, raised.z - start.z, kind, extra, new_hull)
				end
			end
			return false
		end
		return true, land(forward.endpos, raised.z - start.z, kind, extra, new_hull, index)
	end

	local blocked = false
	for index, direction in DIRECTIONS do
		local across = direction * STEP
		local clear, landed
		local back = place.back and place.back[index]
		if back then
			-- The player came from there.
			clear, landed = true, back.origin
			local water = back.water
			add(landed, if water then "swim" else "walk", vector.magnitude(across) * (if water then SWIM_COST else 1), "stand", {})
		else
			clear, landed = move(origin, across, STEP_HEIGHT, "walk", 0, "stand", index)
		end
		blocked = blocked or not clear

		local straight = direction.x == 0 or direction.y == 0
		if not clear then
			-- Whether there's nothing in front of the player's knees, also when moving a bit to the side.
			local knees = origin - UP * ((if hull == "duck" then level.DUCK_HEIGHT else level.STAND_HEIGHT) - KNEE_HEIGHT)
			local function open(offset)
				return level.trace(knees + offset, knees + offset + across * 1.5, "point").fraction == 1
			end
			if straight and open(vector.zero) then
				-- Low places have no room for lifting the player over steps.
				clear, landed = move(origin, across, 1, "walk", 0, "stand")
				if not clear then
					clear, landed = move(origin, across, 1, "duck", 0, "duck")
				end
				-- There may be a narrow opening that this place isn't exactly in front of.
				local side = vector.create(direction.y, direction.x, 0)
				local open_sides = {}
				for _, offset in { 6, -6, 12, -12, 18, -18 } do
					if clear then
						break
					end
					local sign = math.sign(offset)
					if open_sides[sign] == nil then
						open_sides[sign] = open(side * (sign * (level.HALF_WIDTH - 1)))
					end
					if not open_sides[sign] then
						continue
					end
					local moved = level.trace(origin, origin + side * offset, hull)
					if moved.fraction == 1 then
						clear, landed = move(moved.endpos, across, STEP_HEIGHT, "walk", 0, "stand")
						if not clear then
							clear, landed = move(moved.endpos, across, 1, "duck", 0, "duck")
						end
					end
				end
			end
			if not clear then
				clear, landed = move(origin, across, JUMP_HEIGHT, "jump", JUMP_COST, "stand")
			end
			-- Next to walls the rest is a lot of work, and it finds nearly the same places as the straight directions.
			if not clear and (straight or hull == "duck") then
				clear, landed = move(origin, across, STEP_HEIGHT, "duck", 0, "duck")
			end
			if not clear and hull == "stand" then
				clear, landed = move(origin, across, DUCK_JUMP_HEIGHT, "duckjump", DUCK_JUMP_COST, "stand")
				if not clear and straight then
					-- Through a window.
					clear, landed = move(origin, across, DUCK_JUMP_HEIGHT, "duckjump", DUCK_JUMP_COST, "duck")
				end
				if not clear and straight then
					clear, landed = move(origin, across, WINDOW_HEIGHT, "duckjump", DUCK_JUMP_COST, "duck")
				end
			end
		end

		-- Jump over the hole or something that hurts, or from a high place to another.
		local hole = clear and (not landed or origin.z - landed.z > STEP_HEIGHT * 2) and not place.hurts
		if hole and hull == "stand" then
			local up = origin + UP * math.clamp(room_for(origin, "stand"), 0, JUMP_HEIGHT)
			local length = vector.magnitude(across)
			for distance = length * 2, GAP, length do
				local over = up + direction * (STEP * distance / length)
				if level.trace(up, over, "stand").fraction < 1 or level.hurts(over, "stand") then
					break
				end
				local floor = floor_under(over, up.z - origin.z + STEP_HEIGHT, "stand")
				if floor then
					local water, hurts = look_at(floor, "stand")
					if not hurts then
						add(floor, "gap", distance + GAP_COST, "stand", { water = water })
						break
					end
				end
			end
		end
	end

	for _, ladder in level.ladders_near(origin, LADDER_REACH) do
		-- Where the player would hold on to it. That can also be across a gap.
		local min, max = ladder.min, ladder.max
		local hold = vector.create(
			math.clamp(origin.x, min.x - level.HALF_WIDTH, max.x + level.HALF_WIDTH),
			math.clamp(origin.y, min.y - level.HALF_WIDTH, max.y + level.HALF_WIDTH),
			math.max(origin.z + STEP_HEIGHT, min.z)
		)
		local above = vector.create(origin.x, origin.y, hold.z)
		if
			hold.z < max.z + level.STAND_HEIGHT and hold.z < origin.z + JUMP_HEIGHT + level.STAND_HEIGHT
			and level.trace_solid(origin, above, "stand").fraction == 1 and level.trace(above, hold, "stand").fraction == 1
		then
			local floors = ladder.floors
			-- From the other side of the ladder there can be other floors.
			if not floors or vector.magnitude((floors.hold - hold) * vector.create(1, 1, 0)) > 48 then
				local top = level.trace(hold, vector.create(hold.x, hold.y, math.max(max.z + level.STAND_HEIGHT + 4, hold.z)), "stand")
				local bottom = level.trace_solid(hold, vector.create(hold.x, hold.y, min.z), "stand")
				floors = floors_beside(hold.x, hold.y, bottom.endpos.z, top.endpos.z, 48, 48)
				if bottom.fraction < 1 then
					table.insert(floors, bottom.endpos)
				end
				floors = { hold = hold, list = floors }
				ladder.floors = floors
			end
			for _, floor in floors.list do
				local height = math.abs(floor.z - origin.z)
				if height > STEP_HEIGHT then
					add(floor, "ladder", height * LADDER_COST + vector.magnitude(hold - origin) + 48, "stand", {
						via = { hold, vector.create(hold.x, hold.y, floor.z) },
					})
				end
			end
		end
	end

	if blocked and level.in_water(origin) then
		local surface = origin.z
		while surface < origin.z + 1024 and level.in_water(vector.create(origin.x, origin.y, surface)) do
			surface += STEP
		end
		local top = level.trace_solid(origin, vector.create(origin.x, origin.y, surface + level.STAND_HEIGHT + WATER_JUMP), "stand").endpos.z
		if top > origin.z + STEP_HEIGHT then
			for _, floor in floors_beside(origin.x, origin.y, origin.z + STEP_HEIGHT, top, 48, 48) do
				if floor.z > origin.z + STEP_HEIGHT then
					add(floor, "swim", (floor.z - origin.z) * SWIM_COST + 48, "stand", {
						via = { vector.create(origin.x, origin.y, floor.z) },
					})
				end
			end
		end
	end

	-- Fall through something that opens or breaks.
	local trapdoor = level.trapdoor(origin, hull)
	if trapdoor then
		local below = level.trace(origin, origin - UP * DEEP, hull, true)
		local floor = below.endpos
		local depth = origin.z - floor.z
		local goal, point = goal_on(goals, origin, floor)
		if goal then
			add(point, "break", origin.z - point.z + BREAK_COST, hull, { goal = goal })
		elseif depth > 4 and below.fraction < 1 and below.normal.z >= MIN_FLOOR and level.hurts(floor, hull) ~= "deadly"
			and (depth < max_fall or level.soft(floor, hull)) then
			add(floor, "break", depth + BREAK_COST, hull, {})
		end
	end

	stops_of(origin, function(stop, height, goal, via)
		add(stop, "ride", height * RIDE_COST + WAIT_COST, "stand", { goal = goal, via = via })
	end)
end

-- Where elevators and other things that move can take the player. Returns a function that calls add(stop, height, goal, via)
-- for every place that can be reached from the origin with one of them.
local function find_stops(goals)
	local movers = level.movers()
	local known = {}

	-- Everything above and below a mover is where it can move.
	local function stops_of(mover, z)
		local min, max, entity = mover.min, mover.max, mover.entity
		local x, y = (min.x + max.x) / 2, (min.y + max.y) / 2
		local start = vector.create(x, y, z)
		local up = level.trace(start, start + UP * DEEP, "stand", true, entity)
		if up.start_solid then
			return nil
		end
		local down = level.trace(start, start - UP * DEEP, "stand", true, entity)
		local bottom, top = down.endpos.z, up.endpos.z
		if mover.low then
			bottom = math.max(bottom, min.z + mover.low)
			top = math.min(top, max.z + mover.high + level.STAND_HEIGHT + JUMP_HEIGHT)
		end
		local stops = floors_beside(x, y, bottom, top, (max.x - min.x) / 2 + 40, (max.y - min.y) / 2 + 40, entity)
		-- The exit can also be in the way of the elevator.
		for _, goal in goals do
			local half = vector.create((max.x - min.x) / 2, (max.y - min.y) / 2, 0)
			local wide = { min = goal.min - half, max = goal.max + half }
			local point = level.enters(wide, start, up.endpos) or level.enters(wide, start, down.endpos)
			if point then
				stops.goal, stops.point = goal, vector.clamp(point, goal.min, goal.max)
			end
		end
		return stops
	end

	return function(origin, add)
		for _, mover in movers do
			local min, max = mover.min, mover.max
			if origin.x > min.x - 64 and origin.x < max.x + 64 and origin.y > min.y - 64 and origin.y < max.y + 64 then
				known[mover] = known[mover] or stops_of(mover, origin.z + STEP_HEIGHT)
				local stops = known[mover] or {}
				local near = false
				for _, stop in ipairs(stops) do
					near = near or (math.abs(stop.z - origin.z) < SAME_HEIGHT and vector.magnitude(stop - origin) < 160)
				end
				-- Get on it, but not through a wall.
				local side = level.HALF_WIDTH
				local on = vector.create(math.clamp(origin.x, min.x + side, max.x - side), math.clamp(origin.y, min.y + side, max.y - side), origin.z)
				local lift = UP * STEP_HEIGHT
				if near and level.trace(origin + lift, on + lift, "stand", false, mover.entity).fraction == 1 then
					local function ride(stop, goal)
						add(stop, math.abs(stop.z - origin.z), goal, { on, vector.create(on.x, on.y, stop.z) })
					end
					for _, stop in ipairs(stops) do
						if math.abs(stop.z - origin.z) >= SAME_HEIGHT then
							ride(stop)
						end
					end
					if stops.goal then
						ride(stops.point, stops.goal)
					end
				end
			end
		end
	end
end

-- One table for all steps into a place needs much less memory than a table for each of them.
-- The points between the places are only needed for steps that don't go straight.
local function step_into(place, from, kind, cost, via)
	local into = place.into
	local count = #into
	into[count + 1], into[count + 2], into[count + 3] = from, kind, cost
	if via then
		from.via = from.via or {}
		from.via[place] = via
	end
end

-- Finds the way from the start to the nearest of the goals. Returns nil if the start isn't in a place that the
-- player can be in. Each goal is a box for the player's origin. It calls pause() often, so that the game keeps running.
function way.find(start, goals, max_fall, pause)
	local cells, places, heap = {}, {}, {}
	local stops_of = find_stops(goals)
	local reached, best
	local best_value = math.huge

	local function to_goal(origin)
		local nearest = math.huge
		for _, goal in goals do
			nearest = math.min(nearest, vector.magnitude(goal.center - origin))
		end
		return nearest
	end

	local function known(origin, hull)
		return find(cells, origin, hull)
	end

	local function new_place(origin, hull, cost, goal)
		local place = { origin = origin, hull = hull, cost = cost, goal = goal, into = {}, left = math.huge }
		place.guess = if goal then 0 else to_goal(origin)
		table.insert(places, place)
		if not goal then
			local key = cell(origin.x, origin.y)
			cells[key] = cells[key] or {}
			table.insert(cells[key], place)
		end
		return place
	end

	local hull = "stand"
	if level.trace_solid(start, start, "stand").start_solid then
		hull = "duck"
	end
	local first = floor_under(start + UP, 4096, hull)
	if not first then
		return nil
	end
	push(heap, 0, new_place(first, hull, 0))
	-- The start can be inside a goal, for example when two checkpoints are close to each other.
	for _, goal in goals do
		if level.enters(goal, first, first) then
			local place = new_place(first, hull, 0, goal)
			step_into(place, places[1], "walk", 0)
			best_value = 0
			reached = goal
		end
	end

	while #heap > 0 and #places < MAX_PLACES do
		local value, place = pop(heap)
		-- A bit more than the shortest way is needed, because the fastest bunnyhops are often not on it.
		if value > best_value * 1.15 + 160 then
			break
		end
		if not place.done and not place.goal then
			place.done = true
			steps(place, goals, max_fall, stops_of, known, function(origin, kind, cost, new_hull, options)
				local total = place.cost + cost
				local goal = options.goal
				local target = not goal and known(origin, new_hull)
				if target == place then
					return nil
				end
				if not target then
					target = new_place(origin, new_hull, total, goal)
					target.water, target.hurts = options.water, options.hurts
				elseif total < target.cost and not target.done then
					target.cost = total
				elseif total >= target.cost or target.done then
					step_into(target, place, kind, cost, options.via)
					return target
				end
				step_into(target, place, kind, cost, options.via)
				if goal then
					if total < best_value then
						best_value, reached = total, goal
					end
				else
					push(heap, total + target.guess, target)
				end
				return target
			end)
			place.back = nil
			pause()
		end
	end

	-- Without a way to the goal, go as near to it as possible.
	heap = {}
	if not reached then
		for _, place in places do
			if not best or place.guess < best.guess then
				best = place
			end
		end
		best.left = 0
		push(heap, 0, best)
	else
		for _, place in places do
			if place.goal == reached then
				place.left = 0
				push(heap, 0, place)
			end
		end
	end
	local finished = {}
	local count = 0
	while #heap > 0 do
		local left, place = pop(heap)
		if not finished[place] then
			finished[place] = true
			local into = place.into
			for i = 1, #into, 3 do
				local from, kind, cost = into[i], into[i + 1], into[i + 2]
				if left + cost < from.left then
					from.left = left + cost
					from.next, from.kind = place, kind
					push(heap, from.left, from)
				end
			end
			count += 1
			if count % 50 == 0 then
				level.traces += 50
				pause()
			end
		end
	end

	for _, place in places do
		place.into = nil -- It takes the most memory.
	end
	level.traces += #places // 20
	pause()
	return {
		cells = cells,
		first = places[1],
		last = if best then best.origin else nil,
		goal = reached, -- Nil if there's no way to it.
		length = places[1].left,
		places = #places,
		open_walls = level.open_walls,
	}
end

-- The place of a player who is standing or in the air. Returns nil if they are outside of what was searched.
function way.at(map, origin)
	local best
	local best_drop = 700
	local list = map.cells[cell(origin.x, origin.y)]
	if list then
		for _, place in list do
			local drop = origin.z - place.origin.z
			if drop > -SAME_HEIGHT and drop < best_drop and place.left < math.huge then
				best, best_drop = place, drop
			end
		end
	end
	if best then
		return best
	end

	-- Next to it, but not on the other side of a wall.
	local best_left = math.huge
	for _, direction in DIRECTIONS do
		list = map.cells[cell(origin.x + direction.x * STEP, origin.y + direction.y * STEP)]
		if list then
			for _, place in list do
				local drop = origin.z - place.origin.z
				if drop > -SAME_HEIGHT and drop < 700 and place.left < best_left then
					local target = vector.create(place.origin.x, place.origin.y, math.max(origin.z, place.origin.z))
					if level.trace(origin, target, "point").fraction == 1 then
						best, best_left = place, place.left
					end
				end
			end
		end
	end
	return best
end

return way
