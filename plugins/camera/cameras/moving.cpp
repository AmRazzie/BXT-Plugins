// Moves the cameras that follow something.

#include "scene.hpp"

#include "usage.hpp"

#include <cmath>
#include <utility>

namespace camera
{
	Follower follower;
	int follower_camera = 0;
	Glide glide;

	namespace
	{
		// Every camera of the grid moves on its own, with its own values of what's above.
		struct Movement
		{
			Follower follower;
			int follower_camera = 0;
			Glide glide;
			std::optional<Glide::View> shown;
			int last_camera = 0;
		};
		std::map<int, Movement> movements; // By the id of the camera.
		int movement_owner = 0; // The camera of the grid whose values are in use now, or 0 without a grid.
		int last_camera = 0;

		void Swap(Movement& movement)
		{
			std::swap(follower, movement.follower);
			std::swap(follower_camera, movement.follower_camera);
			std::swap(glide, movement.glide);
			std::swap(shown, movement.shown);
			std::swap(last_camera, movement.last_camera);
		}

		bool StandsOnLevel()
		{
			auto above = player_head, below = player_head;
			below.z = player_feet - 2;
			return game->Trace(above, below) < 1;
		}

		void FindPlayer(Target& target)
		{
			target = {};
			target.center = player_head;
			target.yaw = player_view.angles.y;
			target.feet = player_feet;
			target.on_ground = player_in_water || (player_ground.Unknown() ? StandsOnLevel() : player_ground.OnGround());
		}

		bool FindTarget(const PlacedCamera& camera, Target& target)
		{
			if (camera.follow.what == Follow::What::PROJECTILES)
				return projectiles::Find(camera.shot, target);
			const int entity = camera.follow.entity;
			if (entity != 0)
				return game->FindTarget(entity, target);
			FindPlayer(target);
			return true;
		}

		// The next projectile. The camera is there right away, because most of them don't fly for long.
		void ChooseShot(PlacedCamera& camera)
		{
			if (!projectiles::Choose(camera.shot))
				return;
			using State = PlacedCamera::State;
			if (camera.state != State::NEW)
				camera.state = camera.settings.wait != 0 ? State::LOST : State::FOLLOWS;
			camera.hidden_seconds = 0;
			follower.Reset();
			glide.Stop();
		}

		bool Sees(const PlacedCamera& camera, const Target& target)
		{
			bxt_screen screen;
			api->screen(plugin, &screen);
			const float aspect = screen.width > 0 ? static_cast<float>(screen.height) / screen.width : 0.75f;
			return InPicture(camera.place, camera.Fov(), aspect, target.center)
				&& (target.brush || game->Trace(camera.place.origin, target.center) == 1);
		}

		// The same, but it may turn first.
		bool WouldSee(const PlacedCamera& camera, const Target& target)
		{
			return camera.settings.wait != 0 && camera.state != PlacedCamera::State::FOLLOWS ? Sees(camera, target)
				: game->Trace(camera.place.origin, target.center) == 1;
		}

		// Whether it can follow the target now, or still has to wait for it.
		bool StartsFollowing(PlacedCamera& camera, const Target& target)
		{
			using State = PlacedCamera::State;
			if (camera.state == State::FOLLOWS)
				return true;
			// Its place is on another map, so it starts where it would be, and can't wait there.
			if (camera.state == State::NEW && camera.away) {
				camera.place.origin = target.center;
				camera.place.origin.z += camera.settings.height;
				camera.place.angles = { std::atan2(camera.settings.height, std::max(camera.settings.distance, 1.0f)) * 57.29578f, target.yaw, 0 };
			}
			if (camera.state == State::NEW)
				camera.start = camera.place;
			if ((camera.settings.wait == 0 || (camera.away && camera.state == State::NEW)) && (camera.state == State::NEW || camera.settings.stop == FollowSettings::KEEP)) {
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

		// The camera stays at the angle to which the player turned it.
		void KeepAngle(PlacedCamera& camera)
		{
			const auto keep = [](float& value, double angle, bxt_cvar* cvar) {
				if (std::abs(value - angle) < 0.01)
					return;
				value = static_cast<float>(angle);
				SetNumber(cvar, value);
				usage::Accept(cvar);
			};
			keep(camera.settings.side, std::remainder(camera.orbit.yaw - follower.TargetYaw(), 360.0), cvars.follow_side);
			keep(camera.settings.tilt, camera.orbit.tilt, cvars.follow_tilt);
		}
	}

	bool SeesPlayer(const PlacedCamera& camera)
	{
		Target target;
		FindPlayer(target);
		const bool looks = camera.follow.mode == Follow::Mode::LOOK && camera.follow.Player();
		const auto now = path::Now(camera);
		return looks ? WouldSee(now, target) : Sees(now, target);
	}

	namespace
	{
		void MovePlaced(PlacedCamera& camera, bool selected, double passed, double real)
		{
			const auto placed = &camera;
			// The others in the grid go on by themselves.
			const bool controlled = selected && control::enabled;
			auto& follow = placed->follow;
			const bool turns = placed->orbit.on && follow.mode == Follow::Mode::BEHIND;
			const bool same_camera = std::exchange(last_camera, placed->id) == placed->id;
			const bool follows = follow.mode != Follow::Mode::OFF;
			const bool was_on_path = placed->path.moves, on_path = path::Step(*placed, !same_camera, controlled, passed);
			// After the player put it somewhere else, it goes back when the demo goes on.
			if (on_path && !was_on_path && same_camera && shown && game->PlayingDemo())
				glide.Start(*shown, std::max(Number(cvars.select_time, 0, 60), START_SECONDS));
			if (follows && placed->flown && !controlled) {
				placed->Land();
				follower.Reset();
				if (shown && same_camera)
					glide.Start(*shown, std::max(Number(cvars.select_time, 0, 60), START_SECONDS));
			}
			if (follows && controlled) {
				placed->flown = true;
				follower_camera = 0;
			} else if (follow.mode != Follow::Mode::OFF) {
				const bool projectile = follow.what == Follow::What::PROJECTILES;
				if (projectile)
					ChooseShot(*placed);
				if (follow.entity == 0 || last_visible.count(follow.entity))
					follow.found = true;
				if (std::exchange(follower_camera, placed->id) != placed->id)
					follower.Reset();
				Target target;
				// If it's gone, the camera stays where it is.
				const bool found = follow.found && FindTarget(*placed, target) && (projectile || target.model == follow.model);
				auto& orbit = placed->orbit;
				const bool moves = found && StartsFollowing(*placed, target);
				if (moves) {
					follower.Step(follow.mode, target, placed->settings, passed, [](const Vec3& from, const Vec3& to) { return game->Trace(from, to); },
						placed->place, orbit.on && orbit.ready ? &orbit : nullptr, recording->Active() ? 0 : real);
					if (orbit.on && !orbit.ready)
						orbit = follower.Angles();
					else if (orbit.on && selected && (placed->settings.keep_angle != 0 || control::Turning()))
						KeepAngle(*placed);
				}
				orbit.on = turns;
				orbit.ready = turns && moves;
				const bool turns_back = placed->settings.stop == FollowSettings::RETURN;
				if (placed->Watch(found && Sees(*placed, target), passed) && (turns_back || on_path) && shown)
					glide.Start(*shown, std::max(Number(cvars.select_time, 0, 60), START_SECONDS));
				placed->behind = placed->place;
			} else {
				follower_camera = 0;
			}
			// In a video, this has the time of the video.
			shown = glide.Step({ placed->place, placed->Fov() }, recording->Active() ? passed : real);
		}
	}

	void ForgetMovements()
	{
		movements.clear();
		movement_owner = 0;
		projectiles::Forget();
	}

	Glide::View ShownOf(const PlacedCamera& camera)
	{
		const auto placed = Selected();
		if (placed && placed->id == camera.id && shown)
			return *shown;
		const auto found = movements.find(camera.id);
		if (found != movements.end() && found->second.shown)
			return *found->second.shown;
		return { camera.place, camera.Fov() };
	}

	void MoveCamera()
	{
		const double now = Now();
		static double last = now;
		const double real = std::min(now - last, 0.25), passed = view_seconds;
		last = now;
		view_seconds = 0;
		if (freecam::camera) {
			freecam::Move(recording->Active() ? passed : real);
			return;
		}
		if (!Selected())
			return;
		UpdateSettings();
		projectiles::Update(passed);
		auto_switch::Update(passed);
		const auto placed = Selected();
		if (placed->away && !placed->Travels()) {
			placed->away = false;
			placed->map = Map();
		}

		const auto in_grid = GridCameras();
		if (in_grid.empty()) {
			movements.clear();
			movement_owner = 0;
		} else if (movement_owner != placed->id) {
			// Selecting another camera doesn't change how any of them moves.
			if (movement_owner != 0) {
				Swap(movements[movement_owner]);
				Swap(movements[placed->id]);
			}
			movement_owner = placed->id;
		}
		MovePlaced(*placed, true, passed, real);
		view->Move(shown->place.origin, shown->place.angles, shown->fov);
		for (size_t i = 0; i < in_grid.size(); ++i) {
			auto& other = *in_grid[i];
			if (&other != placed) {
				auto& movement = movements[other.id];
				Swap(movement);
				MovePlaced(other, false, passed, real);
				Swap(movement);
			}
			const auto from = ShownOf(other);
			view->MoveCell(i, from.place.origin, from.place.angles, from.fov);
		}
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
		return freecam::camera ? freecam::camera->place : control::enabled || whole_screen ? camera.place : player_view;
	}
}
