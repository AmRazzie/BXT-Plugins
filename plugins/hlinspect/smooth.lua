-- Monsters move about 10 times a second, and the game draws their models smoothly between the last two places. This does the
-- same, so that texts stay with the models.

local THINK = 0.1 -- Seconds between the moves of a monster.
local EVERY_FRAME = 0.04 -- What moves more often than this is already smooth.
local LOST = 0.3 -- After this long without being shown, the old place is of no use.
local JUMP = 128 -- Nothing walks this far at once, so it was teleported.

local smooth = {}

local moves = {} -- By any number that stays with the monster.

local function place(move, time)
	if move.seconds <= 0 then
		return move.to
	end
	local part = math.clamp((time - move.start) / move.seconds, 0, 1)
	return move.from + (move.to - move.from) * part
end

-- Where the monster looks to be now. Can be called many times in a frame, such as once for each view.
function smooth.origin(id, origin, time)
	local move = moves[id]
	if not move or time < move.seen or time - move.seen > LOST then
		moves[id] = { from = origin, to = origin, start = time, seconds = 0, changed = time, seen = time }
		return origin
	end
	move.seen = time
	if origin ~= move.to then
		local since = time - move.changed
		if vector.magnitude(origin - move.to) > JUMP then
			move.from, move.seconds = origin, 0
		else
			move.from = place(move, time)
			move.seconds = if since < EVERY_FRAME then 0 else THINK
		end
		move.to, move.start, move.changed = origin, time, time
	end
	return place(move, time)
end

-- The numbers can belong to other monsters from now on.
function smooth.forget()
	table.clear(moves)
end

return smooth
