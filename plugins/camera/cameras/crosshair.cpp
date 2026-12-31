// The crosshair while the camera covers the screen. The player looks from somewhere else, so they don't aim at the middle.

#include "scene.hpp"

#include <cmath>
#include <vector>

#include "HLSDK/common/triangleapi.h"

namespace camera
{
	namespace
	{
		constexpr float FARTHEST = 8192; // How far bullets go.

		float projection[16] = {};
		LabelView video_view; // The view that is in the video, and where it was looked from.
		LabelView player_drawn;
		bool video_known = false;
		std::vector<LabelView> label_views; // Of this frame.
		const LabelView* labelled = nullptr; // Gets labels now.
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
		void Keep(LabelView& kept, const CameraView& of)
		{
			kept.view = of;
			game->GetProjection(kept.matrix);
			const float looks[] = { of.angles.x, of.angles.y, of.angles.z };
			float forward[3], right[3], up[3];
			AngleVectors(looks, forward, right, up);
			kept.from_engine = CanProject(of.origin, forward, kept.matrix);
		}

		// Where the view shows a point, from -1 to 1 to the right and up. Returns false if it's behind.
		bool InView(const LabelView& kept, const Vec3& point, const bxt_screen& screen, float& right, float& up)
		{
			if (kept.from_engine)
				return Project(point, right, up, kept.matrix) > 0;
			const auto& of = kept.view;
			const float looks[] = { of.angles.x, of.angles.y, of.angles.z };
			float forward[3], to_right[3], to_up[3];
			AngleVectors(looks, forward, to_right, to_up);
			const float way[] = { point.x - of.origin.x, point.y - of.origin.y, point.z - of.origin.z };
			const auto along = [&](const float* axis) { return way[0] * axis[0] + way[1] * axis[1] + way[2] * axis[2]; };
			const float depth = along(forward);
			if (depth <= 0 || screen.height <= 0)
				return false;
			const float scale = 1 / std::tan(of.fov / 2 / 57.29578f) / depth;
			right = along(to_right) * scale;
			up = along(to_up) * scale * screen.width / screen.height;
			return true;
		}

		bool Covers(const CameraView& of, const bxt_screen& screen)
		{
			return of.width >= screen.width && of.height >= screen.height;
		}

		int WorldToScreen(float* world, float* screen)
		{
			bxt_screen size;
			api->screen(plugin, &size);
			const LabelView* from = labelled;
			if (in_video) {
				from = video_known ? &video_view : nullptr;
			} else if (!from) {
				// In the grid, there's no place on the screen for the player's own ones.
				if (view && view->HasGrid())
					return 1;
				if (label_views.size() == 1 && Covers(label_views.front().view, size))
					from = &label_views.front();
			}
			if (!from)
				return original_WorldToScreen(world, screen);

			float right, up;
			if (!InView(*from, { world[0], world[1], world[2] }, size, right, up))
				return 1;
			if (in_video || size.width <= 0 || size.height <= 0) {
				screen[0] = right;
				screen[1] = up;
				return 0;
			}
			// Into the rectangle of the view. What isn't in its picture has no place.
			if (std::abs(right) > 1 || std::abs(up) > 1)
				return 1;
			const auto& of = from->view;
			const float x = of.x + (1 + right) / 2 * of.width, y = of.y + (1 - up) / 2 * of.height;
			screen[0] = x / size.width * 2 - 1;
			screen[1] = 1 - y / size.height * 2;
			return 0;
		}
	}

	void ForgetLabelViews()
	{
		label_views.clear();
	}

	void KeepLabelView()
	{
		const auto& of = view->Drawn();
		for (auto& kept : label_views)
			if (kept.view.x == of.x && kept.view.y == of.y) {
				Keep(kept, of);
				return;
			}
		label_views.emplace_back();
		Keep(label_views.back(), of);
	}

	void KeepPlayerView()
	{
		bxt_screen screen;
		api->screen(plugin, &screen);
		CameraView of;
		of.width = screen.width;
		of.height = screen.height;
		of.origin = player_view.origin;
		of.angles = player_view.angles;
		if (const auto fov = static_cast<const float*>(api->get_interface(plugin, "engine:scr_fov_value")))
			of.fov = *fov;
		Keep(player_drawn, of);
	}

	const LabelView* ViewAt(float x, float y)
	{
		const LabelView* smallest = nullptr;
		for (const auto& kept : label_views) {
			const auto& of = kept.view;
			if (x >= of.x && y >= of.y && x < of.x + of.width && y < of.y + of.height && (!smallest || of.width < smallest->view.width))
				smallest = &kept;
		}
		if (smallest)
			return smallest;
		// Something else covers the player's view then.
		return view->HasGrid() || whole_screen || freecam::camera || player_drawn.view.width == 0 ? nullptr : &player_drawn;
	}

	bool IsPlayerView(const LabelView& view)
	{
		return &view == &player_drawn;
	}

	bool PlaceInView(const LabelView& from, const Vec3& point, float& x, float& y)
	{
		bxt_screen screen;
		api->screen(plugin, &screen);
		float right, up;
		if (!InView(from, point, screen, right, up))
			return false;
		const auto& of = from.view;
		x = of.x + (1 + right) / 2 * of.width;
		y = of.y + (1 - up) / 2 * of.height;
		return true;
	}

	void DrawViewLabels()
	{
		// Before API 8 there's only what's drawn over the whole screen.
		if (api->version < 8)
			return;
		bxt_screen screen;
		api->screen(plugin, &screen);
		for (const auto& kept : label_views) {
			if (Covers(kept.view, screen))
				continue;
			int rectangle[4];
			view->Rectangle(kept.view, rectangle);
			game->SetScissor(rectangle);
			labelled = &kept;
			api->draw_labels(plugin);
			labelled = nullptr;
			game->SetScissor(nullptr);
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
		// While the plugin is hidden, it can't draw the crosshair itself.
		return Enabled(cvars.crosshair) && !PluginHidden() && whole_screen && !view->HasGrid() && Enabled(cvars.show) && !control::enabled && !freecam::camera && shown && Selected();
	}

	void KeepProjection()
	{
		if (MovesCrosshair())
			game->GetProjection(projection);
		if (view->DrawingVideo() && recording->HasCameraHud() && shown) {
			Keep(video_view, view->Drawn());
			video_known = true;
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
