#pragma once

#include <functional>
#include <string>

#include "camera.hpp"
#include "cameras.hpp"

namespace camera
{
	// Something that a camera can follow, where it is now.
	struct Target
	{
		Vec3 center;
		float yaw = 0;
		float radius = 0;
		Vec3 half; // From its center to its sides.
		float feet = 0; // The lowest z.
		bool on_ground = true; // False if it's not known.
		std::string model; // To notice when something else gets its number.
		bool brush = false; // A part of the level, such as a door.
	};

	// Turns or moves a camera with a target. Monsters move in small steps, so it's made smooth.
	class Follower
	{
	public:
		// How much of the way is free, from 0 to 1.
		using Trace = std::function<float(const Vec3& from, const Vec3& to)>;

		// The next step doesn't start from the last one.
		void Reset() { started = false; }
		// With an orbit, the player turns the camera. After that it turns back. The real time also goes on while a demo is paused.
		void Step(Follow::Mode mode, const Target& target, const FollowSettings& settings, double passed, const Trace& trace, Place& place,
			const Orbit* orbit = nullptr, double real_passed = 0);

		// From where the camera saw the target in the last step.
		Orbit Angles() const { return { false, false, static_cast<float>(last_yaw), static_cast<float>(last_tilt) }; }
		// The direction of the target.
		double TargetYaw() const { return yaw.second; }

	private:
		// A value that follows another one smoothly. It isn't late when the other one moves steadily.
		struct Smooth
		{
			double first = 0, second = 0;
			void Set(double value) { first = second = value; }
			double Step(double value, double part);
		};

		// The height of the middle, as if the target didn't jump.
		double SteadyHeight(const Target& target, double passed, const Trace& trace, bool restart);

		bool started = false;
		Vec3 last;
		Smooth center[3], yaw;
		// How far the player turned it away from its own angle, and how much of that is left.
		double turned_yaw = 0, turned_tilt = 0, turned = 0;
		double last_yaw = 0, last_tilt = 0;
		double reach = 1; // How much of the distance is used, because of walls.
		double ground = 0, floor = 0; // Where the target stood, and the same with smooth steps up.
		double middle = 0; // Above the floor.
		double air_seconds = 0;
		double last_feet = 0, last_above = 0, last_change = 0;
		double still_feet = 0, still_seconds = 0; // How long it stayed at the same height.
	};

	// How far the view direction misses the target, in degrees. 0 if it hits, and 180 if it's behind.
	float MissAngle(const Place& view, const Target& target);
	// Whether the middle of the target is in the picture, without looking for walls. The aspect is the height divided by the width.
	bool InPicture(const Place& view, float fov, float aspect, const Vec3& point);
}
