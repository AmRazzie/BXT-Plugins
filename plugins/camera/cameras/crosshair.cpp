// The crosshair while the camera covers the screen. The player looks from somewhere else, so they don't aim at the middle.

#include "scene.hpp"

#include <cmath>

namespace camera
{
	namespace
	{
		constexpr float FARTHEST = 8192; // How far bullets go.

		float projection[16] = {};
		// For bxt_camera_status.
		float last_distance = 0;
		bool projected = false;

		Vec3 Along(const Vec3& from, const float* way, float distance)
		{
			return { from.x + way[0] * distance, from.y + way[1] * distance, from.z + way[2] * distance };
		}

		// Where the engine draws a point, from -1 to 1 to the right and up. Returns how far in front of the camera it is.
		float Project(const Vec3& point, float& right, float& up)
		{
			const auto row = [&](int i) {
				return projection[i] * point.x + projection[4 + i] * point.y + projection[8 + i] * point.z + projection[12 + i];
			};
			const float depth = row(3);
			if (depth <= 0)
				return 0;
			right = row(0) / depth;
			up = row(1) / depth;
			return depth;
		}

		// Whether the engine's numbers are for this view. Something in front of the camera has to be in the middle of it.
		bool CanProject(const Vec3& eye, const float* forward)
		{
			float right, up;
			const float depth = Project(Along(eye, forward, 100), right, up);
			return std::abs(depth - 100) < 5 && std::abs(right) < 0.02f && std::abs(up) < 0.02f;
		}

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
		return Enabled(cvars.crosshair) && whole_screen && Enabled(cvars.show) && !control::enabled && !freecam::camera && shown && Selected();
	}

	void KeepProjection()
	{
		if (MovesCrosshair())
			game->GetProjection(projection);
	}

	bool CrosshairOffset(int width, int height, float& x, float& y)
	{
		const Place from = { player_head, player_view.angles };
		const float aims[] = { from.angles.x, from.angles.y, from.angles.z };
		const float looks[] = { shown->place.angles.x, shown->place.angles.y, shown->place.angles.z };
		float forward[3], right[3], up[3];
		AngleVectors(aims, forward, right, up);
		last_distance = AimDistance(from, { forward[0], forward[1], forward[2] });
		const auto aimed = Along(from.origin, forward, last_distance);
		const auto& eye = shown->place.origin;
		const float way[] = { aimed.x - eye.x, aimed.y - eye.y, aimed.z - eye.z };
		AngleVectors(looks, forward, right, up);
		const auto along = [&](const float* axis) { return way[0] * axis[0] + way[1] * axis[1] + way[2] * axis[2]; };
		const float depth = along(forward);
		if (depth < 1)
			return false;
		projected = CanProject(eye, forward);
		if (projected) {
			if (!Project(aimed, x, y))
				return false;
			x *= width / 2.0f;
			y *= -height / 2.0f;
			return true;
		}
		const float scale = width / 2.0f / std::tan(shown->fov / 2 / 57.29578f) / depth;
		x = along(right) * scale;
		y = -along(up) * scale;
		return true;
	}

	std::string AimStatus()
	{
		return "aims " + NumberText(last_distance) + " far, from the engine: " + (projected ? "yes" : "no")
			+ ", player: " + NumberText(player_view.angles.x) + " " + NumberText(player_view.angles.y)
			+ ", camera: " + (shown ? NumberText(shown->place.angles.x) + " " + NumberText(shown->place.angles.y) : "none");
	}
}
