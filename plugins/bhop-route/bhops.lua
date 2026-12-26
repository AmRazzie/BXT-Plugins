-- Calculates the fastest bunnyhops along a way.
--
-- It simulates many possible jumps from the player's position and speed, continues from the most promising landings, and
-- keeps the one that gets to the end first. So the result is the fastest that it found, not a proven optimum.

local level = require("level")
local way = require("way")

local bhops = {}

local JUMP_SPEED = math.sqrt(2 * 800 * 45) -- The game always uses these numbers, also with another sv_gravity.
local AIR_SPEED_CAP = 30 -- The limit of the speed that a move in the air can add in one direction.
local MIN_FLOOR = 0.7
local STEP_HEIGHT = 18
local DUCK_LIFT = level.STAND_HEIGHT - level.DUCK_HEIGHT

local CHUNK_TIME = 0.045 -- Collisions are checked this often.
local MAX_AIR_TIME = 3
local MIN_SPEED = 60 -- Slower than this after hitting a wall isn't worth continuing.
local WALK_SPEED = 280
local LADDER_SPEED, DUCK_WALK_SPEED, SWIM_SPEED, RIDE_SPEED = 200, 100, 200, 100

-- Which jumps are tried from each landing: how far ahead on the way to aim, how many degrees next to it, and whether
-- to only turn as much as gains the most speed.
local AIMS = {
	{ 64, 0 }, { 128, 0 }, { 256, 0 }, { 400, 0 }, { 640, 0 },
	{ 128, 0, true }, { 256, 0, true }, { 400, 0, true },
	{ 128, 25 }, { 128, -25 }, { 256, 15 }, { 256, -15 }, { 400, 35 }, { 400, -35 },
}
local RUNS = { 0.12, 0.4 } -- Seconds of running instead of a jump.
local SLICE_TIME = 0.2
local STATES = 5 -- How many states are continued from in each slice of time.
local HURT_TIME = 0.15 -- How many seconds slower a jump may be to avoid one more touch of something that hurts.
local MAX_TIME = 200
local MAX_DETOUR = 1.2 -- Seconds without getting closer to the goal.

local SPECIAL = { duck = true, ladder = true, swim = true, ride = true }

local function angle_difference(a, b)
	local difference = (a - b) % (2 * math.pi)
	return if difference > math.pi then difference - 2 * math.pi else difference
end

-- The speed after one frame of strafing, how much the direction turned, and the sharpest turn that is possible without
-- gaining speed. The game adds at most accel to the speed, and only up to the cap in the direction of the movement keys.
-- Part is how fast the player turns compared with the turn that gains the most speed.
local function strafe(speed, part, accel, cap)
	local add = part * math.min(cap, accel)
	if speed < cap then
		return speed + add, math.pi, math.pi
	end
	local along = cap - add -- The part of the speed that is already in the direction of the movement keys.
	local gained = math.sqrt(speed * speed + 2 * add * along + add * add)
	local turn = math.atan2(add * math.sqrt(math.max(1 - (along / speed) ^ 2, 0)), speed + add * along / speed)
	return gained, turn, accel / speed
end

-- Roughly how long the rest takes, when the speed keeps growing like it does on a straight.
local function time_left(distance, speed, move)
	local growth = move.growth
	speed = math.max(speed, 100)
	local time = ((1.5 * growth * distance + speed ^ 3) ^ (2 / 3) - speed * speed) / growth
	local limit = move.bhopcap
	if limit and speed * speed + growth * time > limit * limit then
		local until_limit = math.max(limit * limit - speed * speed, 0) / growth
		local covered = (math.max(limit, speed) ^ 3 - speed ^ 3) / (1.5 * growth)
		time = until_limit + math.max(distance - covered, 0) / math.max(limit, speed)
	end
	return time
end

-- The point on the way that is some distance ahead of the player. If the way turns back before that, it's the point
-- where it turns, because aiming behind a corner would miss it.
local function look_ahead(maps, leg, place, x, y, distance)
	local map = maps[leg]
	local farthest, farthest_place = 0, place
	while true do
		local dx, dy = place.origin.x - x, place.origin.y - y
		local away = math.sqrt(dx * dx + dy * dy)
		if away >= distance then
			return place.origin
		elseif away >= farthest then
			farthest, farthest_place = away, place
		elseif farthest > 48 and away < farthest - 24 then
			return farthest_place.origin
		end
		local next = place.next
		if not next then
			leg += 1
			map = maps[leg]
			if not map then
				return place.origin
			end
			next = map.first
		elseif SPECIAL[place.kind] then
			return place.origin
		end
		place = next
	end
end

-- Where a player in the air comes down if they don't turn. The way continues from there.
function bhops.landing(start, move)
	if start.on_ground then
		return start.pos
	end
	local pos, velocity = start.pos, start.vel
	for _ = 1, MAX_AIR_TIME / 0.1 do
		velocity -= vector.create(0, 0, move.gravity * 0.1)
		local moved = level.trace(pos, pos + velocity * 0.1, start.hull)
		pos = moved.endpos
		if moved.start_solid then
			break
		elseif moved.fraction < 1 then
			if moved.normal.z > MIN_FLOOR then
				break
			end
			velocity -= moved.normal * vector.dot(velocity, moved.normal)
		end
	end
	return pos
end

-- move has the frame time and the movement variables of the game. maps are the ways between the goals, in order.
-- The start has pos, vel and on_ground. on_progress(plan) is called with unfinished plans. Returns nil if the start isn't on the way.
function bhops.find(start, maps, goals, move, pause, on_progress)
	move.part = 1 - math.sqrt(1 - math.clamp(move.quality, 0.05, 1)) -- See strafe(): this part gains the given quality.
	local part = move.part
	local air_cap = math.min(AIR_SPEED_CAP, move.maxspeed)
	local air_accel = move.airaccelerate * move.maxspeed * move.frame_time
	local ground_accel = move.accelerate * move.maxspeed * move.frame_time
	move.growth = (strafe(400, part, air_accel, air_cap) ^ 2 - 400 ^ 2) / move.frame_time

	local frames = math.max(math.floor(CHUNK_TIME / move.frame_time + 0.5), 1)
	local gravity, frame_time = move.gravity, move.frame_time
	local run_speed = move.maxspeed * 0.93
	local takeoff_loss = math.min(move.friction * frame_time * move.ground_frames, 0.5)

	-- How far the end is from the end of each leg.
	local after = {}
	do
		local total = 0
		for leg = #maps, 1, -1 do
			after[leg] = total
			total += maps[leg].length
		end
	end

	-- Moves on to the next goal, if the player is at the current one.
	local function reached(leg, from, to)
		while maps[leg] do
			local goal = goals[leg]
			if not goal then
				-- There's no way to the goal, so the end is as near to it as possible.
				local offset = to - maps[leg].last
				if vector.magnitude(offset) > 72 then
					break
				end
			elseif not level.enters(goal, from, to) then
				break
			end
			leg += 1
		end
		return leg
	end

	-- Decides how good a state is. Returns false if it's outside of the way.
	local function rate(state)
		if not maps[state.leg] then
			state.value, state.finished = state.time + state.worse, true
			return true
		end
		local place = way.at(maps[state.leg], state.landing or state.pos)
		if not place then
			return false
		end
		state.place = place
		local ahead = look_ahead(maps, state.leg, place, state.pos.x, state.pos.y, 160)
		local wrong = math.abs(angle_difference(math.atan2(ahead.y - state.pos.y, ahead.x - state.pos.x), state.heading))
		local _, turn = strafe(math.max(state.speed, 100), part, air_accel, air_cap)
		local distance = place.left + after[state.leg]
			+ math.sqrt((place.origin.x - state.pos.x) ^ 2 + (place.origin.y - state.pos.y) ^ 2) * 0.5

		-- Without this it could go back and forth forever, because that keeps more speed than squeezing through a hole.
		local left = place.left + after[state.leg]
		local parent = state.parent
		if not parent or left < parent.nearest - 16 then
			state.nearest, state.nearest_time = left, state.time
		else
			state.nearest, state.nearest_time = parent.nearest, parent.nearest_time
			if state.time - parent.nearest_time > MAX_DETOUR and parent.parent then
				return false
			end
		end

		-- Half of the time of a turn is lost, and the grid makes the way a bit longer than it is.
		state.value = state.time + state.worse + time_left(distance * 0.95, state.speed, move) + wrong / turn * frame_time * 0.5
		return true
	end

	-- Damage that isn't deadly is only allowed where the way needs it. Returns whether the player can't go there, and how
	-- much worse it makes the route.
	local function hurts(pos, hull, place)
		local found = level.hurts(pos, hull)
		return found == "deadly" or (found and not place.hurts), if found then HURT_TIME else 0
	end

	-- A part of running on the ground. Returns the new position, speed and direction, and whether the player ran over an
	-- edge. Returns nil if a wall is in the way.
	local function run_step(pos, speed, heading, wanted)
		for _ = 1, frames do
			if speed > 0 then
				speed = math.max(speed - math.max(speed, move.stopspeed) * move.friction * frame_time, 0)
			end
			if speed < move.maxspeed then
				-- Straight towards the wanted direction.
				local x, y = speed * math.cos(heading), speed * math.sin(heading)
				local to_x, to_y = math.cos(wanted), math.sin(wanted)
				local add = math.clamp(move.maxspeed - (x * to_x + y * to_y), 0, ground_accel)
				x += to_x * add
				y += to_y * add
				speed, heading = math.sqrt(x * x + y * y), math.atan2(y, x)
			else
				local gained, turn = strafe(speed, part, ground_accel, move.maxspeed)
				speed = gained
				heading += math.clamp(angle_difference(wanted, heading), -turn, turn)
			end
		end

		local up = vector.create(0, 0, STEP_HEIGHT)
		local raised = level.trace_solid(pos, pos + up, "stand").endpos
		local across = vector.create(math.cos(heading), math.sin(heading), 0) * (speed * frames * frame_time)
		local moved = level.trace(raised, raised + across, "stand")
		if moved.start_solid then
			return nil
		end
		if moved.fraction < 1 then
			-- Slide along the wall.
			local normal = moved.normal
			local rest = across * (1 - moved.fraction)
			local x, y = speed * math.cos(heading), speed * math.sin(heading)
			local into = x * normal.x + y * normal.y
			x -= normal.x * into
			y -= normal.y * into
			speed, heading = math.sqrt(x * x + y * y), math.atan2(y, x)
			if speed < MIN_SPEED then
				return nil
			end
			moved = level.trace(moved.endpos, moved.endpos + rest - normal * vector.dot(rest, normal), "stand")
		end
		-- Down from the step, and the same again for going downstairs.
		local down = level.trace_solid(moved.endpos, vector.create(moved.endpos.x, moved.endpos.y, pos.z - STEP_HEIGHT), "stand")
		if down.fraction == 1 or down.normal.z < MIN_FLOOR then
			return vector.create(moved.endpos.x, moved.endpos.y, math.min(moved.endpos.z, math.max(pos.z, down.endpos.z))), speed, heading, true
		end
		return down.endpos, speed, heading, false
	end

	-- Running for a moment instead of jumping is faster on stairs, and it can also be needed to jump from the right place.
	local function run(from, distance, duration)
		local pos, speed, heading, leg, place = from.pos, from.speed, from.heading, from.leg, from.place
		local time, points = from.time, {}
		local worse = from.worse
		local fell = false
		while not fell and time - from.time < duration do
			local target = look_ahead(maps, leg, place, pos.x, pos.y, distance)
			local before = pos
			pos, speed, heading, fell = run_step(pos, speed, heading, math.atan2(target.y - pos.y, target.x - pos.x))
			if not pos then
				return nil
			end
			local impossible, more = hurts(pos, "stand", place)
			if impossible then
				return nil
			end
			worse += more
			time += frames * frame_time
			table.insert(points, { pos = pos, speed = speed, heading = heading, turn = 0, time = time, ground = true })
			local now = reached(leg, before, pos)
			if now ~= leg then
				leg = now
				if not maps[leg] then
					break
				end
			end
			place = way.at(maps[leg], pos) or if now ~= from.leg then maps[leg].first else place
		end
		return {
			pos = pos, speed = speed, heading = heading, zspeed = 0, on_ground = not fell, time = time, leg = leg,
			worse = worse, parent = from, points = points, jumps = from.jumps,
		}
	end

	-- One jump. Returns the state at the landing, or nil if it isn't possible.
	local function jump(from, distance, offset, gentle, duck)
		local pos, speed, heading, leg = from.pos, from.speed, from.heading, from.leg
		local time, points = from.time, {}
		local worse = from.worse
		local place = from.place
		local zspeed = from.zspeed
		local since = 0

		local function aim()
			-- Looking up the place is slow, so it only changes when the player has moved past it.
			local found = way.at(maps[leg], pos)
			place = found or place
			local target = look_ahead(maps, leg, place, pos.x, pos.y, distance)
			return math.atan2(target.y - pos.y, target.x - pos.x) + offset * math.max(1 - since / 0.4, 0)
		end

		if from.on_ground then
			-- Run first if the player is slower than running.
			if speed < run_speed * 0.95 then
				local started = time
				while speed < run_speed do
					local before, fell = pos, false
					pos, speed, heading, fell = run_step(pos, speed, heading, aim())
					if not pos or time - started > 1.5 then
						return nil
					end
					if fell then
						pos = before -- Jump before the edge.
						break
					end
					time += frames * frame_time
					table.insert(points, { pos = pos, speed = speed, heading = heading, turn = 0, time = time, ground = true })
					local now = reached(leg, before, pos)
					if now ~= leg then
						leg = now
						if not maps[leg] then
							return {
								pos = pos, speed = speed, heading = heading, zspeed = 0, on_ground = true, time = time,
								leg = leg, worse = worse, parent = from, points = points, jumps = from.jumps,
							}
						end
						place = maps[leg].first
					end
				end
			end
			-- Every frame on the ground between two jumps takes away some speed.
			if from.jumps > 0 then
				speed -= math.max(speed, move.stopspeed) * takeoff_loss
			end
			if move.bhopcap and speed > move.bhopcap then
				speed = move.bhopcap * 0.65
			end
			zspeed = JUMP_SPEED
		end

		-- What the player is already doing can't be avoided, however bad it is.
		local forced = not from.parent and not from.on_ground

		local hull = if duck then "duck" else "stand"
		if from.hull == "duck" and not from.on_ground then
			hull, duck = "duck", true
		end
		local takeoff = pos
		local takeoff_speed, takeoff_point = speed, #points
		local wanted = aim()
		local chunk = 0
		while true do
			chunk += 1
			if chunk % 3 == 0 then
				wanted = aim()
			end
			local x, y, z = 0, 0, 0
			local turned = 0
			for _ = 1, frames do
				local gained, turn, sharpest = strafe(speed, part, if duck then air_accel * 0.333 else air_accel, air_cap)
				if move.bhopcap and gained > move.bhopcap * 0.995 then
					-- Jumping faster than this would lose a third of the speed.
					gained = math.max(speed, math.min(gained, move.bhopcap * 0.995))
				end
				local difference = angle_difference(wanted, heading)
				if not gentle and math.abs(difference) > turn and sharpest > turn then
					-- Turning too fast is easy, but it gains less speed.
					local sharp = math.min(math.abs(difference), sharpest)
					gained = speed + (gained - speed) * (1 - (sharp - turn) / (sharpest - turn))
					turn = sharp
				end
				difference = math.clamp(difference, -turn, turn)
				speed = math.min(gained, move.maxvelocity)
				heading += difference
				turned += turn
				x += speed * math.cos(heading) * frame_time
				y += speed * math.sin(heading) * frame_time
				z += (zspeed - gravity * frame_time / 2) * frame_time
				zspeed -= gravity * frame_time
			end
			local step = frames * frame_time
			since += step
			time += step
			if since > MAX_AIR_TIME then
				return nil
			end

			local to = pos + vector.create(x, y, z)
			local before = pos
			local falling = place.kind == "break"
			local moved = level.trace(pos, to, hull, falling)
			if moved.start_solid then
				return nil
			end
			local landed = false
			for _ = 1, 3 do
				pos = moved.endpos
				if moved.fraction == 1 then
					break
				end
				local normal = moved.normal
				if normal.z > MIN_FLOOR then
					landed = true
					break
				end
				if normal.z < -0.1 and zspeed > 0 then
					zspeed = 0
				end
				-- Slide along the wall, which takes away the speed towards it.
				local vx, vy = speed * math.cos(heading), speed * math.sin(heading)
				local into = vx * normal.x + vy * normal.y + zspeed * normal.z
				if into < 0 then
					vx -= normal.x * into
					vy -= normal.y * into
					if normal.z > 0.05 then
						zspeed -= normal.z * into
					end
				end
				local slower = math.sqrt(vx * vx + vy * vy)
				if slower < MIN_SPEED and slower < speed and not forced then
					return nil
				end
				speed, heading = slower, math.atan2(vy, vx)
				local rest = to - pos
				to = pos + rest - normal * vector.dot(rest, normal) + normal * 0.05
				moved = level.trace(pos, to, hull, falling)
			end
			-- Between two steep slopes, for example in a pipe, there's no floor but the player doesn't fall either.
			landed = landed or (zspeed < -100 and before.z - pos.z < -zspeed * step * 0.1)
			local too_fast = landed and zspeed < -move.max_fall_speed and not level.soft(pos, hull)
			local impossible, more = hurts(pos, hull, place)
			if not forced and (too_fast or impossible) then
				return nil
			end
			worse += more

			table.insert(points, { pos = pos, speed = speed, heading = heading, turn = turned, time = time, duck = duck })
			local now = reached(leg, before, pos)
			if now ~= leg then
				leg = now
				if not maps[leg] then
					break
				end
				place = maps[leg].first
				wanted = aim()
			end
			if landed then
				break
			end
		end

		if duck then
			-- Stand up again. The feet stay on the ground.
			local standing = level.trace_solid(pos, pos + vector.create(0, 0, DUCK_LIFT), "duck").endpos
			if maps[leg] and level.trace_solid(standing, standing, "stand").start_solid then
				return nil
			end
			pos = standing
		end
		if maps[leg] and vector.magnitude(pos - takeoff) < 16 and not forced then
			return nil
		end
		return {
			pos = pos, speed = speed, heading = heading, zspeed = 0, on_ground = true, time = time, leg = leg,
			worse = worse, parent = from, points = points, jumps = from.jumps + (if from.on_ground then 1 else 0), takeoff = if from.on_ground then { pos = takeoff, speed = takeoff_speed, point = takeoff_point } else nil,
		}
	end

	-- The points between two places, if the player can't go straight from one to the other.
	local function corners(place, next)
		if place.via and place.via[next] then
			return place.via[next]
		end
		local from, to = place.origin, next.origin
		if place.kind == "drop" then
			return { vector.create(to.x, to.y, from.z) }
		elseif place.kind == "gap" then
			return { vector.create((from.x + to.x) / 2, (from.y + to.y) / 2, from.z + 40) }
		elseif (place.kind == "jump" or place.kind == "duckjump") and to.z > from.z then
			return { vector.create(from.x, from.y, to.z) }
		end
		return nil
	end

	-- Follows the way without bunnyhopping, for ladders, water and low places, and where no jump works.
	local function walk(from, only_special)
		local leg, place = from.leg, from.place
		local time, points = from.time, {}
		local pos, speed = from.pos, WALK_SPEED
		local walked = 0
		while true do
			local next = place.next
			if not next then
				leg += 1
				if not maps[leg] then
					break
				end
				place = maps[leg].first
				if only_special or walked >= 4 then
					break
				end
				continue
			end
			local special = SPECIAL[place.kind]
			if (only_special and not special) or walked >= (if special then 100 else 4) then
				break
			end
			speed = if place.kind == "duck" then DUCK_WALK_SPEED
				elseif place.kind == "ladder" then LADDER_SPEED
				elseif place.kind == "swim" then SWIM_SPEED
				elseif place.kind == "ride" then RIDE_SPEED
				else WALK_SPEED
			local via = corners(place, next)
			if walked == 0 and not via and pos.z - next.origin.z > 48 then
				-- The way is below the player.
				local over = vector.create(next.origin.x, next.origin.y, pos.z)
				if level.trace(pos, over, "point").fraction < 1 then
					return nil
				end
				via = { over }
			end
			for i = 1, if via then #via + 1 else 1 do
				local to = via and via[i] or next.origin
				time += vector.magnitude(to - (if i == 1 then place.origin else pos)) / speed
				pos = to
				table.insert(points, { pos = pos, speed = speed, heading = 0, turn = 0, time = time, ground = true, kind = place.kind })
			end
			walked += 1
			place = next
		end
		if walked == 0 then
			return nil
		end
		local previous = if #points > 1 then points[#points - 1].pos else from.pos
		return {
			pos = pos, speed = speed, heading = math.atan2(pos.y - previous.y, pos.x - previous.x), zspeed = 0, time = time,
			leg = leg, worse = from.worse, parent = from, points = points, jumps = from.jumps, on_ground = true, walked = true,
		}
	end

	local function plan(state, finished)
		local parts = {}
		local at = state
		while at.parent do
			table.insert(parts, 1, at)
			at = at.parent
		end
		return { parts = parts, time = state.time, jumps = state.jumps, finished = finished, value = state.value }
	end

	local first = {
		pos = start.pos, speed = math.sqrt(start.vel.x ^ 2 + start.vel.y ^ 2), zspeed = start.vel.z, on_ground = start.on_ground,
		hull = start.hull, landing = start.landing, heading = 0, time = 0, worse = 0, leg = 1, jumps = 0,
	}
	first.leg = reached(1, first.pos, first.pos)
	if first.speed > 1 then
		first.heading = math.atan2(start.vel.y, start.vel.x)
	elseif maps[first.leg] then
		local ahead = look_ahead(maps, first.leg, maps[first.leg].first, first.pos.x, first.pos.y, 128)
		first.heading = math.atan2(ahead.y - first.pos.y, ahead.x - first.pos.x)
	end
	if not rate(first) then
		return nil
	end
	if first.finished then
		return plan(first, true)
	end

	-- The states are continued in the order of their time, so that only states of about the same time are compared.
	-- Otherwise the ones that are behind would look better, because less has gone wrong for them yet.
	local slices = { [0] = { first } }
	local current_slice, last_slice = 0, 0
	local best
	local latest = first

	local function keep(state)
		if state and rate(state) then
			if state.finished then
				if not best or state.value < best.value then
					best = state
				end
			elseif state.time < MAX_TIME and not (best and state.value >= best.value) then
				local slice = math.max(state.time // SLICE_TIME, current_slice + 1)
				slices[slice] = slices[slice] or {}
				table.insert(slices[slice], state)
				last_slice = math.max(last_slice, slice)
			end
		end
		pause()
	end

	local function continue_from(state)
		if SPECIAL[state.place.kind] and (state.on_ground or state.pos.z - state.place.origin.z < STEP_HEIGHT) then
			keep(walk(state, true))
			if state.on_ground then
				return
			end
		end
		for _, target in AIMS do
			keep(jump(state, target[1], math.rad(target[2]), target[3], false))
		end
		if state.on_ground then
			for _, time in RUNS do
				keep(run(state, 96, time))
				keep(run(state, 256, time))
			end
		end
		-- Ducking in the air is only needed to get on top of things.
		local place = state.place
		for _ = 1, 12 do
			if not place then
				break
			end
			if place.kind == "duckjump" or place.kind == "jump" then
				keep(jump(state, 128, 0, false, true))
				keep(jump(state, 256, 0, false, true))
				break
			end
			place = place.next
		end
		-- This always gets forward, also where none of the above does.
		if state.on_ground then
			keep(walk(state, false))
		end
	end

	while current_slice <= last_slice do
		local states = slices[current_slice]
		slices[current_slice] = nil
		if states then
			table.sort(states, function(a, b)
				return a.value < b.value
			end)
			-- Almost equal states would fill the list, so only the best of them is kept.
			local count, taken = 0, {}
			for _, state in states do
				if count >= STATES or (best and state.value >= best.value) then
					break
				end
				local pos = state.pos
				local key = `{state.leg} {pos.x // 40} {pos.y // 40} {pos.z // 40} {state.heading // 0.5}`
				if not taken[key] then
					taken[key] = true
					count += 1
					if count == 1 then
						latest = state
					end
					continue_from(state)
				end
			end
			if on_progress and not best and latest.parent and current_slice % 4 == 3 then
				on_progress(plan(latest, false))
			end
		end
		current_slice += 1
	end

	return if best then plan(best, true) elseif latest.parent then plan(latest, false) else nil
end

return bhops
