// The crosshair while the camera covers the screen. The player looks from somewhere else, so they don't aim at the middle.

#include "scene.hpp"

#include <cmath>

#include "HLSDK/common/triangleapi.h"

namespace camera
{
	namespace
	{
		constexpr float FARTHEST = 8192; // How far bullets go.

		float projection[16] = {};
		// The same of the view that is in the video, and where it was looked from.
		float video_projection[16] = {};
		bool video_known = false;
		bool in_video = false;
		int (*original_WorldToScreen)(float*, float*);
		// For bxt_camera_status.
		float last_distance = 0;
		bool projected = false;

		Vec3 Along(const Vec3& from, const float* way, float distance)
		{
			return { from.x + way[0] * distance, from.y + way[1] * distance, from.z + way[2] * distance };
		}

		// Where the engine draws a point, from -1 to 1 to the right and up. Returns how far in front of the camera it is.
		float Project(const Vec3& point, float& right, float& up, const float* matrix = projection)
		{
			const auto row = [&](int i) {
				return matrix[i] * point.x + matrix[4 + i] * point.y + matrix[8 + i] * point.z + matrix[12 + i];
			};
			const float depth = row(3);
			if (depth <= 0)
				return 0;
			right = row(0) / depth;
			up = row(1) / depth;
			return depth;
		}

		// Whether the engine's numbers are for this view. Something in front of the camera has to be in the middle of it.
		bool CanProject(const Vec3& eye, const float* forward, const float* matrix = projection)
		{
			float right, up;
			const float depth = Project(Along(eye, forward, 100), right, up, matrix);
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

	namespace
	{
		int WorldToScreen(float* world, float* screen)
		{
			// In the grid, there's no place on the screen for them.
			if (!in_video && view && view->HasGrid())
				return 1;
			if (!in_video || !video_known)
				return original_WorldToScreen(world, screen);
			float right, up;
			if (Project({ world[0], world[1], world[2] }, right, up, video_projection) <= 0)
				return 1;
			screen[0] = right;
			screen[1] = up;
			return 0;
		}
	}

	void HookWorldToScreen()
	{
		static bool tried = false;
		const auto client = game->Client();
		if (tried || !client || !client->pTriAPI || !client->pTriAPI->WorldToScreen)
			return;
		tried = true;
		Hook(client->pTriAPI->WorldToScreen, WorldToScreen, &original_WorldToScreen);
	}

	HudInVideo::HudInVideo()
	{
		in_video = true;
	}

	HudInVideo::~HudInVideo()
	{
		in_video = false;
	}

	bool MovesCrosshair()
	{
		return Enabled(cvars.crosshair) && whole_screen && !view->HasGrid() && Enabled(cvars.show) && !control::enabled && !freecam::camera && shown && Selected();
	}

	void KeepProjection()
	{
		if (MovesCrosshair())
			game->GetProjection(projection);
		if (view->DrawingVideo() && recording->HasCameraHud()) {
			game->GetProjection(video_projection);
			video_known = false;
			if (shown) {
				const float looks[] = { shown->place.angles.x, shown->place.angles.y, shown->place.angles.z };
				float forward[3], right[3], up[3];
				AngleVectors(looks, forward, right, up);
				video_known = CanProject(shown->place.origin, forward, video_projection);
			}
		}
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
