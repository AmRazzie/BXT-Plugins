-- Monsters move about 10 times a second, and the game draws their models smoothly between the last two places. This does the
-- same as the game's StudioSetUpTransform, so that texts stay with the models.
--
-- The step is the time of the monster's last move, from its animtime. Without it, such as in demos from before version 1.6.1,
-- the time when the new place is seen has to do.

local THINK = 0.1 -- Seconds between the moves of a monster.
local LOST = 0.3 -- After this long without being shown, the old place is of no use.
local FORGOTTEN = 1 -- The game doesn't finish older moves.
local FURTHEST = 2 -- The next move can come a bit late, and the model goes on until then.
local JUMP = 128 -- Nothing walks this far at once, so it was teleported.
local MOVETYPE_STEP = 4

local smooth = {}

local moves = {} -- By any number that stays with the monster.

-- The step of an entity, or nil if the game doesn't move it in steps. Clients get this time in hundredths of a second.
function smooth.step(entity)
	local time = entity.animtime
	return if entity.movetype == MOVETYPE_STEP and time then math.floor(time * 100) / 100 else nil
end

-- Where the model of the monster is drawn now. Can be called many times in a frame, such as once for each view.
function smooth.origin(id, origin, step, time)
	local move = moves[id]
	if not move or time < move.seen or time - move.seen > LOST then
		moves[id] = { from = origin, to = origin, start = step or time, seconds = THINK, step = step, seen = time }
		return origin
	end
	move.seen = time

	if (step and step ~= move.step) or (not step and origin ~= move.to) then
		local start = step or time
		local seconds = start - move.start
		-- What stood still isn't slow now.
		move.seconds = if seconds > 0 and seconds <= LOST then seconds else THINK
		move.from = if vector.magnitude(origin - move.to) > JUMP then origin else move.to
		move.to, move.start, move.step = origin, start, step
	elseif origin ~= move.to then
		-- Something else moved it, such as a teleporter.
		move.from, move.to = origin, origin
	end

	if time - move.start >= FORGOTTEN then
		-- The game then draws the model at the older place. It's the same one, unless the last thing it did was to move.
		return if step then move.from else origin
	end
	-- Without the step it isn't known when the monster stops, so the text doesn't go further than it.
	local part = math.clamp((time - move.start) / move.seconds, 0, if step then FURTHEST else 1)
	return move.from + (move.to - move.from) * part
end

-- The numbers can belong to other monsters from now on.
function smooth.forget()
	table.clear(moves)
end

return smooth
