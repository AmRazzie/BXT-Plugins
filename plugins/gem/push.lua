-- How far a pusher, such as a rotating blade or a door, moves in the next frame, and where that puts the player.
--
-- The source of the engine isn't public. This follows SV_Physics_Pusher() and SV_PushRotate() in Quake, which the
-- engine is based on.

local push = {}

local MOVETYPE_PUSH = 7

local ZERO = vector.create(0, 0, 0)

function push.is_pusher(entity)
	return entity.movetype == MOVETYPE_PUSH
end

-- Seconds until the entity's next think. A pusher can't move further than that in one frame.
function push.time_left(entity)
	return math.max((entity.nextthink or 0) - (entity.ltime or 0), 0)
end

-- "rotating", "straight" or nil. An entity that has a speed but no time left doesn't move.
function push.movement(entity)
	if not push.is_pusher(entity) or push.time_left(entity) <= 0 then
		return nil
	end
	if (entity.avelocity or ZERO) ~= ZERO then
		return "rotating"
	end
	if (entity.velocity or ZERO) ~= ZERO then
		return "straight"
	end
	return nil
end

-- rot has the pos, ang and avel of the rotating entity.
function push.rotate(player, rot, frametime)
	local forward, right, up = bxt.angle_vectors(rot.ang)
	local f, r, u = bxt.angle_vectors(rot.ang + rot.avel * frametime)

	local origin = player.origin
	local start = origin - rot.pos
	local x, y, z = vector.dot(forward, start), -vector.dot(right, start), vector.dot(up, start)
	local finish = vector.create(
		f.x * x - r.x * y + u.x * z,
		f.y * x - r.y * y + u.y * z,
		f.z * x - r.z * y + u.z * z
	)

	local move = finish - start
	local target = origin + move
	return {
		push = move,
		origin = origin,
		target = target,
		mins = player.mins,
		maxs = player.maxs,
		result = bxt.trace(origin, target, { entity = player }),
	}
end

-- Whether the player isn't inside anything after the push. If they are, the engine cancels the push.
function push.gets_out(player, trace)
	local tr = trace.result
	if not tr or tr.all_solid then
		return false
	end
	local there = bxt.trace(tr.endpos, tr.endpos, { entity = player })
	return there ~= nil and not there.start_solid
end

return push
