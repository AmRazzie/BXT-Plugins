-- Finds where the player can go: a map of places about one step apart, and how far each of them is from the goal.
--
-- It searches from the start towards the goal, and then goes back from the goal through the same steps. So every place
-- that was found knows the next step on its shortest way, and bunnyhops can use that also when they leave the way.

local level = require("level")

local way = {}

local STEP = 32 -- Units between two places.
local STEP_HEIGHT = 18
local JUMP_HEIGHT = 44 -- A jump goes 45 units up.
local DUCK_JUMP_HEIGHT = 62 -- Ducking in the air lifts the feet 18 units more.
local GAP = 288 -- The longest gap to jump over. The bunnyhops check if they are fast enough for it.
local SAME_HEIGHT = 40 -- Two places on top of each other are at least this far apart.
local MAX_PLACES = 12000
local MIN_FLOOR = 0.7 -- Steeper floors than this can't be stood on.

-- How much longer than its real length each kind of step is, compared with bunnyhopping.
local DUCK_COST, SWIM_COST, LADDER_COST = 4, 3, 2.5
local JUMP_COST, DUCK_JUMP_COST, GAP_COST = 40, 90, 40

local UP = vector.create(0, 0, 1)

local DIRECTIONS = {}
for x = -1, 1 do
	for y = -1, 1 do
		if x ~= 0 or y ~= 0 then
			table.insert(DIRECTIONS, vector.create(x, y, 0))
		end
	end
end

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

local function find(cells, origin)
	local list = cells[cell(origin.x, origin.y)]
	if list then
		for _, place in list do
			if math.abs(place.origin.z - origin.z) < SAME_HEIGHT then
				return place
			end
		end
	end
	return nil
end

-- The floor under a point, or nil if there isn't one to stand on. Also returns where the fall ended.
local function floor_under(origin, depth, hull)
	local down = level.trace_solid(origin, origin - UP * depth, hull)
	if down.start_solid or down.fraction == 1 or down.normal.z < MIN_FLOOR then
		return nil, down.endpos
	end
	return down.endpos, down.endpos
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

-- Calls add(origin, kind, cost, hull, goal) for every step that can be taken from the place.
local function steps(place, goals, max_fall, add)
	local origin, hull = place.origin, place.hull

	-- Returns where the player lands, or nil if they can't land there.
	local function land(from, lift, kind, extra, new_hull)
		-- Going down slopes and stairs is common, so the fall is measured from the place and not from the lift.
		local floor, bottom = floor_under(from, lift + max_fall, new_hull)
		local goal, point = goal_on(goals, from, bottom)
		if goal then
			add(point, kind, vector.magnitude(point - origin) + extra, new_hull, goal)
			return point
		end
		if not floor or level.hurts(floor) then
			return nil
		end
		local across = vector.create(floor.x - origin.x, floor.y - origin.y, 0)
		local distance = vector.magnitude(across)
		if distance < 4 then
			return nil
		end
		if kind == "walk" and origin.z - floor.z > STEP_HEIGHT * 2 then
			kind = "drop"
		end
		local cost = distance + extra
		if new_hull == "duck" then
			kind = "duck"
			cost = distance * DUCK_COST
		elseif level.in_water(floor) then
			kind = "swim"
			cost = distance * SWIM_COST
		end
		add(floor, kind, cost, new_hull)
		return floor
	end

	-- Moves up, across and down with one height and hull. Returns whether nothing was in the way, and the landing.
	local function move(from, across, lift, kind, extra, new_hull)
		local start = from
		if new_hull ~= hull then
			-- The middle of the hull is lower while ducking.
			start += UP * (if new_hull == "duck" then level.DUCK_HEIGHT - level.STAND_HEIGHT else level.STAND_HEIGHT - level.DUCK_HEIGHT)
			if level.trace_solid(start, start, new_hull).start_solid then
				return false
			end
		end
		local up = level.trace_solid(start, start + UP * lift, new_hull)
		if up.start_solid then
			return false
		end
		local raised = up.endpos
		local forward = level.trace(raised, raised + across, new_hull)
		if forward.start_solid then
			return false
		end
		local goal, point = goal_on(goals, raised, forward.endpos)
		if goal then
			add(point, kind, vector.magnitude(point - origin) + extra, new_hull, goal)
			return true, point
		end
		if forward.fraction < 1 then
			-- Places next to walls are useful too, because doors and corners are there.
			if forward.fraction * vector.magnitude(across) >= 8 and lift == STEP_HEIGHT then
				land(forward.endpos, raised.z - start.z, kind, extra, new_hull)
			end
			return false
		end
		return true, land(forward.endpos, raised.z - start.z, kind, extra, new_hull)
	end

	for _, direction in DIRECTIONS do
		local across = direction * STEP
		local clear, landed = move(origin, across, STEP_HEIGHT, "walk", 0, "stand")

		if not clear then
			local straight = direction.x == 0 or direction.y == 0
			if straight and level.trace(origin, origin + across * 1.5, "point").fraction == 1 then
				-- Low places have no room for lifting the player over steps.
				clear, landed = move(origin, across, 1, "walk", 0, "stand")
				if not clear then
					clear, landed = move(origin, across, 1, "duck", 0, "duck")
				end
				-- There may be a narrow opening that this place isn't exactly in front of.
				local side = vector.create(direction.y, direction.x, 0)
				for _, offset in { 6, -6, 12, -12, 18, -18 } do
					if clear then
						break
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
			if not clear then
				clear, landed = move(origin, across, STEP_HEIGHT, "duck", 0, "duck")
			end
			if not clear and hull == "stand" then
				clear, landed = move(origin, across, DUCK_JUMP_HEIGHT, "duckjump", DUCK_JUMP_COST, "stand")
			end
		end

		-- Jump over the hole, or from a high place to another.
		local hole = clear and (not landed or place.origin.z - landed.z > STEP_HEIGHT * 2)
		if hole and hull == "stand" then
			local up = level.trace_solid(origin, origin + UP * JUMP_HEIGHT, "stand").endpos
			local length = vector.magnitude(across)
			for distance = length * 2, GAP, length do
				local over = up + direction * (STEP * distance / length)
				if level.trace(up, over, "stand").fraction < 1 then
					break
				end
				local floor = floor_under(over, up.z - origin.z + STEP_HEIGHT, "stand")
				if floor then
					if not level.hurts(floor) then
						add(floor, "gap", distance + GAP_COST, "stand")
					end
					break
				end
			end
		end
	end

	local ladder = level.ladder(origin)
	if ladder and ladder.max.z > origin.z then
		local top = level.trace_solid(origin, vector.create(origin.x, origin.y, ladder.max.z + level.STAND_HEIGHT + 4), "stand")
		local height = top.endpos.z - origin.z
		if height > STEP_HEIGHT then
			for _, direction in DIRECTIONS do
				local over = level.trace(top.endpos, top.endpos + direction * 48, "stand").endpos
				local floor = floor_under(over, 64, "stand")
				if floor and floor.z > origin.z + STEP_HEIGHT then
					add(floor, "ladder", height * LADDER_COST + 48, "stand")
				end
			end
		end
	end
end

-- Finds the way from the start to the nearest of the goals. Returns nil if the start isn't in a place that the
-- player can be in. Each goal is a box for the player's origin. It calls pause() often, so that the game keeps running.
function way.find(start, goals, max_fall, pause)
	local cells, places, heap = {}, {}, {}
	local reached, best
	local best_value = math.huge

	local function to_goal(origin)
		local nearest = math.huge
		for _, goal in goals do
			nearest = math.min(nearest, vector.magnitude(goal.center - origin))
		end
		return nearest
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
			table.insert(place.into, { from = places[1], kind = "walk", cost = 0 })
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
			steps(place, goals, max_fall, function(origin, kind, cost, new_hull, goal)
				local total = place.cost + cost
				local target = not goal and find(cells, origin)
				if target == place then
					return
				end
				if not target then
					target = new_place(origin, new_hull, total, goal)
				elseif total < target.cost and not target.done then
					target.cost = total
				elseif total >= target.cost or target.done then
					table.insert(target.into, { from = place, kind = kind, cost = cost })
					return
				end
				table.insert(target.into, { from = place, kind = kind, cost = cost })
				if goal then
					if total < best_value then
						best_value, reached = total, goal
					end
				else
					push(heap, total + target.guess, target)
				end
			end)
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
			for _, step in place.into do
				local from = step.from
				if left + step.cost < from.left then
					from.left = left + step.cost
					from.next, from.kind = place, step.kind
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
