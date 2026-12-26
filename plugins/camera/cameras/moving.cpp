// Moves the cameras that follow something.

#include "scene.hpp"

#include <cmath>
#include <utility>

namespace camera
{
	Follower follower;
	int follower_camera = 0;
	Glide glide;

	namespace
	{
		bool StandsOnLevel()
		{
			auto above = player_head, below = player_head;
			below.z = player_feet - 2;
			return game->Trace(above, below) < 1;
		}

		bool FindTarget(int entity, Target& target)
		{
			if (entity != 0)
				return game->FindTarget(entity, target);
			target = {};
			target.center = player_head;
			target.yaw = player_view.angles.y;
			target.feet = player_feet;
			target.on_ground = player_in_water || (player_ground.Unknown() ? StandsOnLevel() : player_ground.OnGround());
			return true;
		}

		bool Sees(const PlacedCamera& camera, const Target& target)
		{
			bxt_screen screen;
			api->screen(plugin, &screen);
			const float aspect = screen.width > 0 ? static_cast<float>(screen.height) / screen.width : 0.75f;
			return InPicture(camera.place, camera.fov, aspect, target.center)
				&& (target.brush || game->Trace(camera.place.origin, target.center) == 1);
		}

		// Whether it can follow the target now, or still has to wait for it.
		bool StartsFollowing(PlacedCamera& camera, const Target& target)
		{
			using State = PlacedCamera::State;
			if (camera.state == State::FOLLOWS) {
				if (control::enabled)
					camera.start.origin = camera.place.origin;
				return true;
			}
			if (camera.state == State::NEW || control::enabled)
				camera.start = camera.place;
			if (camera.settings.wait == 0 && (camera.state == State::NEW || camera.settings.stop == FollowSettings::KEEP)) {
				camera.state = State::FOLLOWS;
			} else if (Sees(camera, target)) {
				camera.state = State::FOLLOWS;
				follower.Reset();
				// The target is at the edge of the picture, and the camera shouldn't jump to it.
				if (shown)
					glide.Start(*shown, std::max(Number(cvars.select_time, 0, 60), START_SECONDS));
			}
			return camera.state == State::FOLLOWS;
		}
	}

	void MoveCamera()
	{
		const double now = Now();
		static double last = now;
		const double real = std::min(now - last, 0.25), passed = view_seconds;
		last = now;
		view_seconds = 0;
		const auto placed = Selected();
		if (!placed)
			return;
		UpdateSettings();

		auto& follow = placed->follow;
		if (follow.mode != Follow::Mode::OFF) {
			if (follow.entity == 0 || last_visible.count(follow.entity))
				follow.found = true;
			if (std::exchange(follower_camera, placed->id) != placed->id)
				follower.Reset();
			Target target;
			// If it's gone, the camera stays where it is.
			const bool found = follow.found && FindTarget(follow.entity, target) && target.model == follow.model;
			if (found && StartsFollowing(*placed, target)) {
				follower.Step(follow.mode, target, placed->settings, passed,
					[](const Vec3& from, const Vec3& to) { return game->Trace(from, to); }, placed->place);
			}
			const bool turns_back = placed->settings.stop == FollowSettings::RETURN;
			if (placed->Watch(found && Sees(*placed, target), passed) && turns_back && shown)
				glide.Start(*shown, std::max(Number(cvars.select_time, 0, 60), START_SECONDS));
		} else {
			follower_camera = 0;
		}
		// In a video, this has the time of the video.
		shown = glide.Step({ placed->place, placed->fov }, recording->Active() ? passed : real);
		view->Move(shown->place.origin, shown->place.angles, shown->fov);
	}

	int FindAimed(const Place& from)
	{
		constexpr float MOST_DEGREES = 3;
		int best = 0;
		float best_score = 0;
		for (const int entity : last_visible) {
			Target target;
			const auto player = game->LocalPlayer();
			if ((player && player->index == entity) || !game->FindTarget(entity, target))
				continue;
			const float miss = MissAngle(from, target);
			if (miss > MOST_DEGREES || (!target.brush && game->Trace(from.origin, target.center) < 1))
				continue;
			const float x = target.center.x - from.origin.x, y = target.center.y - from.origin.y, z = target.center.z - from.origin.z;
			const float score = (target.brush ? 1000000 : 0) + miss * 10000 + std::sqrt(x * x + y * y + z * z);
			if (!best || score < best_score) {
				best = entity;
				best_score = score;
			}
		}
		return best;
	}

	Place Aim(const PlacedCamera& camera)
	{
		return control::enabled || whole_screen ? camera.place : player_view;
	}
}
