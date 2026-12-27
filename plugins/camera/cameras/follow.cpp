#include "follow.hpp"

#include <algorithm>
#include <cmath>

namespace camera
{
	namespace
	{
		constexpr double DEGREES = 180 / 3.14159265358979323846;
		// In one frame. Then it was moved by a teleporter or something like that.
		constexpr float TELEPORT = 300;
		constexpr float WALL_MARGIN = 6;
		// Seconds until the camera is back after a wall.
		constexpr double RETURN_SECONDS = 0.3;
		constexpr double TURN_BACK_SECONDS = 0.6;
		// With ducking. What goes up further than this isn't only a jump, for example on a ladder.
		constexpr double HIGHEST_JUMP = 64;
		constexpr double LONGEST_JUMP = 1.5; // In seconds. After that it may stand on something that isn't known to be ground.
		constexpr double STEP_SECONDS = 0.1; // For getting on something higher.
		constexpr double DUCK_SECONDS = 2;
		// At the top of a jump it's only for a shorter time at the same height.
		constexpr double STILL_SECONDS = 0.1, STILL_HEIGHT = 0.1;
		constexpr double SMALL_CHANGE = 0.01;

		Vec3 Minus(const Vec3& a, const Vec3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
		float Length(const Vec3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

		void LookAt(Place& place, const Vec3& point)
		{
			const auto way = Minus(point, place.origin);
			const float flat = std::sqrt(way.x * way.x + way.y * way.y);
			if (flat < 0.01f && std::abs(way.z) < 0.01f)
				return;
			place.angles.x = static_cast<float>(-std::atan2(way.z, flat) * DEGREES);
			// Straight up or down, every direction is right.
			if (flat >= 0.01f)
				place.angles.y = static_cast<float>(std::atan2(way.y, way.x) * DEGREES);
			place.angles.z = 0;
		}

		// How much of the rest is done after this time.
		double Part(double passed, double seconds)
		{
			return seconds > 0.001 ? 1 - std::exp(-passed / seconds) : 1;
		}
	}

	double Follower::Smooth::Step(double value, double part)
	{
		first += (value - first) * part;
		second += (first - second) * part;
		return 2 * first - second;
	}

	double Follower::SteadyHeight(const Target& target, double passed, const Trace& trace, bool restart)
	{
		const double feet = target.feet, above = target.center.z - feet;
		if (restart) {
			floor = ground = last_feet = still_feet = feet;
			middle = last_above = above;
			last_change = air_seconds = still_seconds = 0;
		}
		still_seconds += passed;
		if (std::abs(feet - still_feet) > STILL_HEIGHT) {
			still_feet = feet;
			still_seconds = 0;
		}
		// It can land and jump again between two frames. Ducking in the air also moves the feet up, but not only them.
		const double change = feet - last_feet;
		const bool bounced = last_change < -SMALL_CHANGE && change > SMALL_CHANGE && std::abs(above - last_above) < 1;
		const bool stands = target.on_ground || still_seconds > STILL_SECONDS;
		air_seconds = stands || bounced ? 0 : air_seconds + passed;
		if (bounced)
			ground = last_feet;
		if (change != 0)
			last_change = change;
		last_feet = feet;
		last_above = above;

		if (stands || air_seconds > LONGEST_JUMP) {
			ground = feet;
		} else {
			ground = std::min(std::max(ground, feet - HIGHEST_JUMP), feet);
		}
		floor = ground < floor ? ground : floor + (ground - floor) * Part(passed, STEP_SECONDS);
		middle += (above - middle) * Part(passed, DUCK_SECONDS);

		// Not in the ceiling of a vent.
		const double way = floor + middle - target.center.z;
		const auto up = static_cast<float>(way);
		double free = trace && way != 0 ? trace(target.center, { target.center.x, target.center.y, target.center.z + up }) : 1;
		if (free < 1)
			free = std::max(free - WALL_MARGIN / std::abs(way), 0.0);
		return target.center.z + way * free;
	}

	void Follower::Step(Follow::Mode mode, const Target& target, const FollowSettings& settings, double passed, const Trace& trace,
		Place& place, const Orbit* orbit, double real_passed)
	{
		if (mode == Follow::Mode::OFF)
			return;
		float now[] = { target.center.x, target.center.y, target.center.z };
		const bool jumped = !started || Length(Minus(target.center, last)) > TELEPORT;
		if (jumped) {
			for (int i = 0; i < 3; ++i)
				center[i].Set(now[i]);
			yaw.Set(target.yaw);
			reach = 1;
			turned = 0;
		}
		now[2] += static_cast<float>((SteadyHeight(target, passed, trace, jumped) - now[2]) * settings.steady);
		if (jumped)
			center[2].Set(now[2]);
		started = true;
		last = target.center;

		const double part = Part(passed, settings.smooth / 2);
		float smooth[3];
		for (int i = 0; i < 3; ++i)
			smooth[i] = static_cast<float>(center[i].Step(now[i], part));
		const Vec3 focus = { smooth[0], smooth[1], smooth[2] };
		const auto old = place;
		if (mode == Follow::Mode::LOOK) {
			LookAt(place, focus);
			if (settings.level != 0)
				place.angles.x = old.angles.x;
			return;
		}

		// The shorter way around.
		yaw.Step(yaw.first + std::remainder(target.yaw - yaw.first, 360.0), part);
		const double own_yaw = yaw.second + settings.side;
		if (orbit) {
			turned = 1;
			turned_yaw = std::remainder(orbit->yaw - own_yaw, 360.0);
			turned_tilt = orbit->tilt - settings.tilt;
		} else {
			turned = std::max(turned - std::max(passed, real_passed) / TURN_BACK_SECONDS, 0.0);
		}
		const double still_turned = turned * turned * (3 - 2 * turned);
		last_yaw = std::remainder(own_yaw + turned_yaw * still_turned, 360.0);
		last_tilt = settings.tilt + turned_tilt * still_turned;

		// The height already is an angle from above.
		const double direction = last_yaw / DEGREES, far_away = std::hypot(settings.distance, settings.height);
		const double tilt = std::min(std::max(std::atan2(settings.height, settings.distance) * DEGREES + last_tilt, -90.0), 90.0);
		const bool level = settings.level != 0;
		const double flat = level ? settings.distance : std::cos(tilt / DEGREES) * far_away;
		const Vec3 way = { static_cast<float>(-std::cos(direction) * flat), static_cast<float>(-std::sin(direction) * flat),
			level ? old.origin.z - focus.z : static_cast<float>(std::sin(tilt / DEGREES) * far_away) };
		const float length = Length(way);
		const auto at = [&](double amount) {
			const auto scale = static_cast<float>(amount);
			return Vec3{ focus.x + way.x * scale, focus.y + way.y * scale, focus.z + way.z * scale };
		};
		double free = trace ? trace(focus, at(1)) : 1;
		if (free < 1 && length > 0)
			free = std::max(free - WALL_MARGIN / length, 0.0);
		// Away from a wall at once, and slowly back.
		reach = free < reach || jumped ? free : reach + (free - reach) * Part(orbit ? std::max(passed, real_passed) : passed, RETURN_SECONDS);
		place.origin = at(reach);
		// It looks the same way when it's close, and not at the target from above.
		place.angles = { static_cast<float>(tilt), static_cast<float>(last_yaw), 0 };
		if (level) {
			place.origin.z = old.origin.z;
			place.angles.x = old.angles.x;
		}
	}

	bool InPicture(const Place& view, float fov, float aspect, const Vec3& point)
	{
		const float angles[] = { view.angles.x, view.angles.y, view.angles.z };
		float forward[3], right[3], up[3];
		AngleVectors(angles, forward, right, up);
		const auto way = Minus(point, view.origin);
		const auto along = [&](const float* axis) { return way.x * axis[0] + way.y * axis[1] + way.z * axis[2]; };
		const double distance = along(forward), side = std::tan(fov / 2 / DEGREES) * distance;
		return distance > 0 && std::abs(along(right)) <= side && std::abs(along(up)) <= side * aspect;
	}

	float MissAngle(const Place& view, const Target& target)
	{
		const float angles[] = { view.angles.x, view.angles.y, view.angles.z };
		float forward[3], right[3], up[3];
		AngleVectors(angles, forward, right, up);
		const auto way = Minus(target.center, view.origin);
		const float along = way.x * forward[0] + way.y * forward[1] + way.z * forward[2];
		if (along <= 0)
			return 180;
		const float length = Length(way);
		const float beside = std::sqrt(std::max(length * length - along * along, 0.0f));
		return static_cast<float>(std::atan2(std::max(beside - target.radius, 0.0f), along) * DEGREES);
	}
}
