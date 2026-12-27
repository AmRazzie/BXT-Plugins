// The crosshair while the camera covers the screen. The player looks from somewhere else, so they don't aim at the middle.

#include "scene.hpp"

#include <cmath>

namespace camera
{
	namespace
	{
		constexpr float FARTHEST = 8192; // How far bullets go.

		// How far away the thing is that the player would hit.
		float AimDistance(const Place& from, const Vec3& forward)
		{
			const auto at = [&](float distance) {
				return Vec3{ from.origin.x + forward.x * distance, from.origin.y + forward.y * distance, from.origin.z + forward.z * distance };
			};
			const auto end = at(FARTHEST);
			float distance = FARTHEST * game->Trace(from.origin, end);
			if (!game->PlayingDemo())
				return std::min(distance, FARTHEST * game->TraceSolid(from.origin, end));
			// The engine doesn't know what's solid in a demo.
			Target target;
			const int entity = FindAimed(from);
			if (entity && game->FindTarget(entity, target) && !target.brush && MissAngle(from, target) == 0) {
				const float along = (target.center.x - from.origin.x) * forward.x + (target.center.y - from.origin.y) * forward.y
					+ (target.center.z - from.origin.z) * forward.z;
				distance = std::min(distance, along);
			}
			return distance;
		}
	}

	bool MovesCrosshair()
	{
		return Enabled(cvars.crosshair) && whole_screen && Enabled(cvars.show) && !control::enabled && shown && Selected();
	}

	bool CrosshairOffset(int width, float& x, float& y)
	{
		const Place from = { player_head, player_view.angles };
		const float aims[] = { from.angles.x, from.angles.y, from.angles.z };
		const float looks[] = { shown->place.angles.x, shown->place.angles.y, shown->place.angles.z };
		float forward[3], right[3], up[3];
		AngleVectors(aims, forward, right, up);
		const Vec3 aim = { forward[0], forward[1], forward[2] };
		const float distance = AimDistance(from, aim);
		const auto& eye = shown->place.origin;
		const float way[] = { from.origin.x + aim.x * distance - eye.x, from.origin.y + aim.y * distance - eye.y,
			from.origin.z + aim.z * distance - eye.z };
		AngleVectors(looks, forward, right, up);
		const auto along = [&](const float* axis) { return way[0] * axis[0] + way[1] * axis[1] + way[2] * axis[2]; };
		const float depth = along(forward);
		if (depth < 1)
			return false;
		const float scale = width / 2.0f / std::tan(shown->fov / 2 / 57.29578f) / depth;
		x = along(right) * scale;
		y = -along(up) * scale;
		return true;
	}
}
