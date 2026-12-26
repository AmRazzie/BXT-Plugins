-- Shows the fastest bunnyhops through the checkpoints to the exit of the level.
--
-- level.lua reads the level, way.lua finds where the player can go, and bhops.lua simulates the jumps. All of that is
-- too slow for one frame, so it runs in a coroutine for a few milliseconds of each frame.

local level = require("level")
local way = require("way")
local bhops = require("bhops")

local enabled = bxt.cvar("bxt_route", "1")
local find_exit = bxt.cvar("bxt_route_find_exit", "1")
local quality = bxt.cvar("bxt_route_strafe_quality", "60")
local ground_frames = bxt.cvar("bxt_route_ground_frames", "0.7")
local strafes = bxt.cvar("bxt_route_strafes", "3")
local shown_jumps = bxt.cvar("bxt_route_jumps", "5")
local show_speeds = bxt.cvar("bxt_route_speeds", "1")
local max_damage = bxt.cvar("bxt_route_max_damage", "30")
local milliseconds = bxt.cvar("bxt_route_time", "5")
local traces_per_frame = bxt.cvar("bxt_route_traces", "400") -- Only used before API 4, which has a clock.

local hud_enabled = bxt.cvar("bxt_hud_route", "1")
local hud_offset = bxt.cvar("bxt_hud_route_offset", "")
local hud_anchor = bxt.cvar("bxt_hud_route_anchor", "0 0.5")

-- From const.h.
local FL_ONGROUND, FL_DUCKING = 512, 16384
local MOVETYPE_WALK = 3

local SAFE_FALL_SPEED, FATAL_FALL_SPEED = 580, 1024
local FEET = vector.create(0, 0, 34) -- The route is drawn just above the floor.

local MAX_DISTANCE = 96 -- Farther than this from the route, a new one is calculated.
local MAX_SPEED_DIFFERENCE = 0.2 -- The same for the speed when jumping, compared with the speed of the route.
local MIN_TIME_BETWEEN = 0.5
local MIN_TIMED_FRAMES = 5
local GUIDE_TIME = 0.5 -- How many seconds ahead the strafe guide shows the strafes.
local MIN_GUIDE_SPEED = 50
local MAX_ANGLE = math.rad(30)
local MAX_PLACES = 30000 -- The checkpoints after this many places wait until the player is closer to them.

local LEFT, RIGHT, GROUND = { 60, 150, 255 }, { 255, 140, 0 }, { 230, 230, 230 }
local LANDING, REST, CHECKPOINT = { 80, 255, 80 }, { 110, 110, 110 }, { 255, 255, 0 }

local map_name
local variable -- Has the checkpoints of the map.
local variable_text
local checkpoints = {}
local inside = {} -- By number, whether the player is in the checkpoint now.
local passed = 0 -- The number of the last checkpoint that the player went through.
local history = {} -- When each of them was passed, for going back to a save.

local spawn -- Where the player came to the map.
local chosen_exit -- Set by bxt_route_next_exit.

local ways = {} -- By the name of the goal.
local route, lines, position
local job, job_started
local job_limit -- A time of the clock, or a number of traces without a clock.
local job_origin = vector.zero -- Where the player was when it started.
local message
local broken = false -- Whether the calculation had an error.
local was_on_ground
local last_time = 0
local frame_time
local timed_frames = 0 -- How many frames it is an average of.

local function has(flags, flag)
	return bit32.band(flags or 0, flag) ~= 0
end

local function number(name, default)
	return tonumber(bxt.getcvar(name) or "") or default
end

local function forget_route()
	route, lines, position, job, message = nil, nil, nil, nil, nil
end

local function forget_ways()
	ways = {}
	forget_route()
end

-- What a way depends on. If it's the same after loading a save, the way can be used again.
local function describe(boxes, move)
	local parts = { `{level.state()} {move.max_fall // 1}` }
	for _, box in boxes do
		table.insert(parts, `{box.min} {box.max}`)
	end
	return table.concat(parts, " ")
end

-- Checkpoints are saved as "x y z, x y z" in a variable for each map.

local function read_checkpoints()
	variable_text = variable:string()
	checkpoints = {}
	for part in string.gmatch(variable_text, "[^,]+") do
		local x, y, z = string.match(part, "^%s*(%S+)%s+(%S+)%s+(%S+)%s*$")
		x, y, z = tonumber(x or ""), tonumber(y or ""), tonumber(z or "")
		if x and y and z then
			table.insert(checkpoints, vector.create(x, y, z))
		end
	end
	passed = math.min(passed, #checkpoints)
	inside = nil
	forget_ways()
end

local function write_checkpoints()
	local parts = {}
	for _, origin in checkpoints do
		table.insert(parts, string.format("%d %d %d", math.round(origin.x), math.round(origin.y), math.round(origin.z)))
	end
	variable:set(table.concat(parts, ", "))
	read_checkpoints()
end

local function set_map(name)
	if name == map_name then
		return
	end
	map_name = name
	checkpoints, variable = {}, nil
	passed, history = 0, {}
	spawn, chosen_exit = nil, nil
	forget_ways()
	if name ~= "" then
		local safe_name = string.sub(string.gsub(string.lower(name), "[^%w_]", "_"), 1, 40)
		variable = bxt.cvar("bxt_route_checkpoints_" .. safe_name, "")
		read_checkpoints()
	end
end

local function checkpoint_goal(origin)
	return {
		min = origin - vector.create(48, 48, 40),
		max = origin + vector.create(48, 48, 80),
		center = origin,
	}
end

local function exit_goals()
	local exits = level.exits()
	if chosen_exit and #exits > 0 then
		return { exits[(chosen_exit - 1) % #exits + 1] }
	end
	-- The nearest exit at the start of a map is nearly always the way back.
	local function from_spawn(exit)
		return vector.magnitude(vector.clamp(spawn, exit.min, exit.max) - spawn)
	end
	local nearest = math.huge
	for _, exit in exits do
		nearest = math.min(nearest, from_spawn(exit))
	end
	local open, closed = {}, {}
	for _, exit in exits do
		if from_spawn(exit) > math.max(nearest, 256) then
			table.insert(if exit.closed then closed else open, exit)
		end
	end
	return if #open > 0 then open elseif #closed > 0 then closed else exits
end

local function movement(player)
	local maxspeed = number("sv_maxspeed", 320)
	if player.maxspeed and player.maxspeed > 0 then
		maxspeed = math.min(maxspeed, player.maxspeed)
	end
	local gravity = number("sv_gravity", 800)
	if player.gravity and player.gravity > 0 then
		gravity *= player.gravity
	end
	local bhopcap = number("bxt_bhopcap", 1) ~= 0
	local fall_speed = SAFE_FALL_SPEED + (FATAL_FALL_SPEED - SAFE_FALL_SPEED) * math.clamp(max_damage:number(), 0, 99) / 100
	return {
		frame_time = math.clamp(frame_time or 0.01, 0.002, 0.03),
		airaccelerate = number("sv_airaccelerate", 10),
		accelerate = number("sv_accelerate", 10),
		friction = number("sv_friction", 4),
		stopspeed = number("sv_stopspeed", 100),
		maxvelocity = number("sv_maxvelocity", 2000),
		maxspeed = maxspeed,
		gravity = gravity,
		bhopcap = bhopcap and maxspeed * 1.7 or nil,
		quality = quality:number() / 100,
		ground_frames = math.clamp(ground_frames:number(), 0, 10),
		max_fall_speed = fall_speed,
		max_fall = fall_speed ^ 2 / (2 * gravity) - 45,
	}
end

local function pause()
	if (if bxt.clock then bxt.clock() else level.traces) > job_limit then
		coroutine.yield()
	end
end

local function set_job_limit()
	if bxt.clock then
		job_limit = bxt.clock() + math.clamp(milliseconds:number(), 0.5, 100) / 1000
	else
		job_limit = level.traces + math.clamp(traces_per_frame:number(), 50, 5000)
	end
end

-- Makes a list of points from the plan, with the direction of the strafe at each of them.
local function make_route(plan, complete)
	local points, landings = {}, {}
	local side, swing = 1, 0
	for _, part in plan.parts do
		local total = 0
		for _, point in part.points do
			total += point.turn
		end
		-- The player turns left and right of the route, and more to one side in curves.
		local widest = total / math.clamp(strafes:number(), 1, 20) / 2
		local heading = part.parent.heading
		local takeoff = part.takeoff
		if takeoff then
			table.insert(landings, { index = #points + takeoff.point, pos = takeoff.pos, speed = takeoff.speed, duck = part.points[takeoff.point + 1].duck })
		end
		for _, point in part.points do
			local turned = (point.heading - heading + math.pi) % (2 * math.pi) - math.pi
			heading = point.heading
			if point.ground then
				table.insert(points, { pos = point.pos, time = point.time, speed = point.speed, side = 0, kind = point.kind })
			else
				swing += side * point.turn - turned
				if swing * side > widest then
					side = -side
				end
				swing = math.clamp(swing, -widest * 1.5, widest * 1.5)
				table.insert(points, { pos = point.pos, time = point.time, speed = point.speed, side = side, duck = point.duck })
			end
		end
	end
	return {
		start = plan.parts[1] and plan.parts[1].parent.pos,
		points = points,
		landings = landings,
		time = if plan.finished then plan.time else plan.value,
		jumps = plan.jumps,
		finished = plan.finished,
		complete = complete, -- Whether it goes to the last goal.
	}
end

local function show(new_route)
	route, lines, position = new_route, nil, 0
end

local function calculate(start, move)
	level.refresh(math.clamp(max_damage:number(), 0, 99))

	local names, boxes = {}, {}
	for i = passed + 1, #checkpoints do
		table.insert(names, `checkpoint {i}`)
		table.insert(boxes, { checkpoint_goal(checkpoints[i]) })
	end
	if find_exit:bool() then
		local exits = exit_goals()
		if #exits > 0 then
			table.insert(names, "exit")
			table.insert(boxes, exits)
		end
	end
	for name in ways do
		if not table.find(names, name) then
			ways[name] = nil
		end
	end
	if #names == 0 then
		message = if #checkpoints > 0 and passed == #checkpoints then "End of the route"
			else "No exit found, add a checkpoint"
		route = nil
		return
	end

	start.landing = bhops.landing(start, move)

	local maps, goals = {}, {}
	local places = 0
	local blocked
	local complete = true
	for i, name in names do
		local from = if i == 1 then start.landing else boxes[i - 1][1].center
		local map = ways[name]
		local description = describe(boxes[i], move)
		if map and (map.description ~= description or (i == 1 and not way.at(map, start.landing))) then
			map = nil
		end
		if not map then
			map = way.find(from, boxes[i], move.max_fall, pause)
			if map and not map.goal and level.closed_walls then
				-- Perhaps something in the level opens it.
				level.open_walls, map = true, nil
				map = way.find(from, boxes[i], move.max_fall, pause)
			end
			if not map then
				if i == 1 then
					message = "Can't find the floor"
					return
				end
				blocked = name
				break
			end
			map.description = description
			ways[name] = map
		end
		-- The jumps have to go through the same walls as the way.
		level.open_walls = level.open_walls or map.open_walls
		table.insert(maps, map)
		table.insert(goals, map.goal or false)
		if not map.goal then
			blocked = name
			break
		end
		places += map.places
		if places > MAX_PLACES and i < #names then
			complete = false
			break
		end
	end

	-- An old route is of no use if the player has left it, so show the beginning of the new one as soon as possible.
	local plan = bhops.find(start, maps, goals, move, pause, function(plan)
		show(make_route(plan, true))
	end)
	if plan then
		show(make_route(plan, complete))
		message = blocked and `No way to {if blocked == "exit" then "the exit" else blocked}, add a checkpoint`
	else
		message = "No route from here"
		route = nil
	end
end

local function start_job(player, time)
	local flags = player.flags
	local start = {
		pos = player.origin,
		vel = player.velocity,
		on_ground = has(flags, FL_ONGROUND),
		hull = if has(flags, FL_DUCKING) then "duck" else "stand",
	}
	job = coroutine.create(calculate)
	job_started = time
	set_job_limit()
	return coroutine.resume(job, start, movement(player))
end

local function run_job(player, time)
	local ok, problem
	if job then
		set_job_limit()
		ok, problem = coroutine.resume(job)
	else
		ok, problem = start_job(player, time)
	end
	if not ok then
		-- An error here would unload the whole plugin, but the strafe guide still works without the route.
		forget_ways()
		broken = true
		message = "The route stopped because of an error, see the console"
		bxt.print(`The route stopped because of an error: {problem}`)
		bxt.print("Run bxt_route_restart to try again.")
		return
	end
	if job and coroutine.status(job) == "dead" then
		job = nil
	end
end

-- Goes back to the checkpoint that was next when a save was made.
local function update_history(time)
	local count = #history
	while count > 0 and history[count].time >= time do
		table.remove(history)
		count -= 1
	end
	local before = if count > 0 then history[count].passed else 0
	if before ~= passed then
		passed = math.min(before, #checkpoints)
		forget_route()
	end
end

local function update_checkpoints(origin, time)
	local before = inside
	inside = {}
	local entered
	for i, checkpoint in checkpoints do
		inside[i] = level.enters(checkpoint_goal(checkpoint), origin, origin) ~= nil
		-- Only when coming in, because a checkpoint that was just added has the player in it.
		if before and inside[i] and not before[i] and i > passed then
			entered = entered or i
		end
	end
	if entered then
		local expected = entered == passed + 1
		passed = entered
		table.insert(history, { time = time, passed = passed })
		if not expected or not route or not route.complete then
			forget_route()
		end
	end
end

-- Finds the player on the route. Returns the distance from it.
local function update_position(origin)
	local points = route.points
	local nearest, nearest_index = math.huge, position
	for i = math.max(position - 5, 1), math.min(position + 60, #points) do
		local distance = vector.magnitude(points[i].pos - origin)
		if distance < nearest then
			nearest, nearest_index = distance, i
		end
	end
	if route.start and position == 0 and vector.magnitude(route.start - origin) <= nearest then
		return vector.magnitude(route.start - origin)
	end
	if nearest_index ~= position then
		position = nearest_index
		lines = nil
	end
	return nearest
end

bxt.on("frame", function()
	if not enabled:bool() then
		if route or job then
			forget_route()
		end
		return
	end
	set_map(bxt.map())
	if broken then
		return
	end
	local player = bxt.player_entity()
	if not variable or not player or player.movetype ~= MOVETYPE_WALK or player.health <= 0 then
		job = nil
		return
	end
	if variable:string() ~= variable_text then
		read_checkpoints()
	end

	local time = bxt.time()
	local elapsed = time - last_time
	last_time = time
	if elapsed < 0 then
		update_history(time)
		job, job_started = nil, nil
	elseif elapsed > 0 and elapsed < 0.1 and not job then -- The calculation can make the frames longer.
		timed_frames += 1
		frame_time = if frame_time then frame_time + (elapsed - frame_time) * math.max(0.05, 1 / timed_frames) else elapsed
	end

	local origin = player.origin
	spawn = spawn or origin
	update_checkpoints(origin, time)

	local on_ground = has(player.flags, FL_ONGROUND)
	local distance = if route then update_position(origin) else 0
	if job then
		run_job(player, time)
	else
		local elapsed_since = if job_started then time - job_started else math.huge
		local wanted
		if route then
			wanted = distance > MAX_DISTANCE
			-- The speed only matters when jumping. On the ground it changes all the time.
			local point = route.points[position]
			if was_on_ground and not on_ground and point and point.side ~= 0 then
				local velocity = player.velocity
				local speed = math.sqrt(velocity.x ^ 2 + velocity.y ^ 2)
				wanted = wanted or math.abs(speed - point.speed) > point.speed * MAX_SPEED_DIFFERENCE
			end
		else
			-- If it didn't work, it may work from another place, or when something in the level has changed.
			wanted = not message or elapsed_since > 2 or vector.magnitude(origin - job_origin) > 48
		end
		if wanted and elapsed_since >= MIN_TIME_BETWEEN and timed_frames >= MIN_TIMED_FRAMES then
			job_origin = origin
			run_job(player, time)
		end
	end
	was_on_ground = on_ground
end)

-- For the strafe guide: which way to strafe now, 1 for left and -1 for right, and for how many seconds. Returns nil when
-- there's no strafe soon.
local function next_strafe()
	local player = if enabled:bool() and route then bxt.player_entity() else nil
	if not player or player.health <= 0 then
		return nil
	end
	local velocity = player.velocity
	if velocity.x ^ 2 + velocity.y ^ 2 < MIN_GUIDE_SPEED ^ 2 then
		return nil
	end
	local points = route.points
	local now = if position > 0 then points[position].time else 0
	local side, ahead
	local left = GUIDE_TIME
	for i = position + 1, #points do
		local point = points[i]
		local time = point.time - now
		if point.side ~= 0 then
			if side and point.side ~= side then
				left = time
				break
			end
			side = point.side
		end
		if time > GUIDE_TIME then
			break
		end
		if time > 0.3 then
			ahead = ahead or point.pos
		end
	end
	if not side then
		return nil
	end
	if ahead then
		-- Far from the direction of the route, getting back to it is more important.
		local offset = ahead - player.origin
		local angle = math.atan2(offset.y, offset.x) - math.atan2(velocity.y, velocity.x)
		angle = math.atan2(math.sin(angle), math.cos(angle))
		if math.abs(angle) > MAX_ANGLE then
			return math.sign(angle), GUIDE_TIME
		end
	end
	return side, left
end

local function make_lines()
	lines = { left = {}, right = {}, ground = {}, rest = {}, landings = {} }
	local last_index = #route.points
	local count = 0
	for _, landing in route.landings do
		if landing.index >= position then
			count += 1
			if count > shown_jumps:number() then
				last_index = landing.index
				break
			end
			table.insert(lines.landings, landing)
		end
	end
	local points = route.points
	local previous = if position > 0 then points[position].pos else route.start
	for i = position + 1, #points do
		local point = points[i]
		local list = if i > last_index then lines.rest
			elseif point.side > 0 then lines.left
			elseif point.side < 0 then lines.right
			else lines.ground
		table.insert(list, previous - FEET)
		table.insert(list, point.pos - FEET)
		previous = point.pos
	end
end

local function draw_box(world, origin, half, height)
	world:wirebox(origin - vector.create(half, half, 0), origin + vector.create(half, half, height))
end

bxt.on("world", function(world)
	if not enabled:bool() then
		return
	end
	world:line_width(2)
	world:color(CHECKPOINT[1], CHECKPOINT[2], CHECKPOINT[3])
	for i, origin in checkpoints do
		if i > passed then
			draw_box(world, origin - vector.create(0, 0, level.STAND_HEIGHT - 1), 32, 72)
		end
	end
	if not route or not route.start then
		return
	end
	if not lines then
		make_lines()
	end

	for _, part in {
		{ lines.rest, REST, 1 },
		{ lines.ground, GROUND, 3 },
		{ lines.left, LEFT, 4 },
		{ lines.right, RIGHT, 4 },
	} do
		if #part[1] > 0 then
			world:color(part[2][1], part[2][2], part[2][3])
			world:line_width(part[3])
			world:lines(part[1])
		end
	end
	world:color(LANDING[1], LANDING[2], LANDING[3])
	world:line_width(2)
	for _, landing in lines.landings do
		draw_box(world, landing.pos - FEET, 16, 2)
	end
	world:line_width(1)
end)

bxt.on("hud", function(hud)
	if not enabled:bool() then
		return
	end
	for i, origin in checkpoints do
		local x, y = bxt.to_screen(origin)
		if i > passed and x then
			hud:text(x, y, tostring(i), CHECKPOINT[1], CHECKPOINT[2], CHECKPOINT[3])
		end
	end
	if route and lines and show_speeds:bool() then
		for _, landing in lines.landings do
			local x, y = bxt.to_screen(landing.pos - FEET)
			if x then
				hud:text(x, y, string.format(if landing.duck then "%d, duck" else "%d", landing.speed), LANDING[1], LANDING[2], LANDING[3])
			end
		end
	end

	if not hud_enabled:bool() then
		return
	end
	local text = {}
	if route then
		local point = route.points[position]
		local jumps = 0
		for _, landing in route.landings do
			if landing.index >= position then
				jumps += 1
			end
		end
		local left = route.time - (if point then point.time else 0)
		table.insert(text, string.format("Route: %.1f s, %d jumps", math.max(left, 0), jumps))
	end
	if message then
		table.insert(text, message)
	elseif job and not route then
		table.insert(text, "Calculating the route...")
	end
	if #text > 0 then
		local x, y = hud:place(0, 0, hud_offset:string(), hud_anchor:string())
		for i, line in text do
			hud:text(x, y + (i - 1) * hud.line_height, line)
		end
	end
end)

bxt.on("map", function()
	-- The entities of the old map are gone. The time tells later if this is a save.
	forget_route()
	was_on_ground, job_started = nil, nil
	broken = false
end)

local function command(name, handler)
	bxt.command(name, function(...)
		local player = bxt.player_entity()
		if not player or not variable then
			bxt.print("Start a map first.")
			return
		end
		handler(player, ...)
	end)
end

command("bxt_route_checkpoint_add", function(player)
	table.insert(checkpoints, player.origin)
	write_checkpoints()
	bxt.print(`Added checkpoint {#checkpoints}.`)
end)

command("bxt_route_checkpoint_remove", function(_, text)
	local index = if text then tonumber(text) else #checkpoints
	if not index or not checkpoints[index] then
		bxt.print(if #checkpoints == 0 then "There are no checkpoints." else `There's no checkpoint {text}.`)
		return
	end
	table.remove(checkpoints, index)
	if passed >= index then
		passed -= 1
	end
	write_checkpoints()
	bxt.print(`Removed checkpoint {index}.`)
end)

command("bxt_route_checkpoint_clear", function()
	checkpoints = {}
	write_checkpoints()
	bxt.print("Removed all checkpoints of this map.")
end)

command("bxt_route_next_exit", function()
	level.refresh(max_damage:number())
	local count = #level.exits()
	if count == 0 then
		bxt.print("This map has no exits.")
		return
	end
	chosen_exit = (chosen_exit or 0) % count + 1
	ways.exit = nil
	forget_route()
	bxt.print(`The route goes to exit {chosen_exit} of {count}.`)
end)

command("bxt_route_restart", function()
	passed, history = 0, {}
	broken = false
	forget_ways()
	bxt.print("The route starts from the first checkpoint again.")
end)

return { next_strafe = next_strafe }
