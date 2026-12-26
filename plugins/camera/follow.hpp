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
		std::string model; // To notice when something else gets its number.
		bool brush = false; // A part of the level, such as a door.
	};

	struct FollowSettings
	{
		float distance = 150, height = 40;
		float smooth = 0.2f; // In seconds.
	};

	// Turns or moves a camera with a target. Monsters move in small steps, so it's made smooth.
	class Follower
	{
	public:
		// How much of the way is free, from 0 to 1.
		using Trace = std::function<float(const Vec3& from, const Vec3& to)>;

		// The next step doesn't start from the last one.
		void Reset() { started = false; }
		void Step(Follow::Mode mode, const Target& target, const FollowSettings& settings, double passed, const Trace& trace, Place& place);

	private:
		// A value that follows another one smoothly. It isn't late when the other one moves steadily.
		struct Smooth
		{
			double first = 0, second = 0;
			void Set(double value) { first = second = value; }
			double Step(double value, double part);
		};

		bool started = false;
		Vec3 last;
		Smooth center[3], yaw;
		double reach = 1; // How much of the distance is used, because of walls.
	};

	// How far the view direction misses the target, in degrees. 0 if it hits, and 180 if it's behind.
	float MissAngle(const Place& view, const Target& target);
}
