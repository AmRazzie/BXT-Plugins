#pragma once

#include <string>
#include <vector>

#include "camera.hpp"

namespace camera
{
	struct Place
	{
		Vec3 origin, angles;
	};

	// What a camera does with a player, a monster or something else.
	struct Follow
	{
		enum class Mode
		{
			OFF,
			LOOK, // Turns towards it.
			BEHIND, // Also moves behind it.
		} mode = Mode::OFF;
		int entity = 0; // 0 is the player.
		std::string model; // Of the entity.
	};

	struct PlacedCamera
	{
		int id; // Not used by any other camera, also on other maps.
		std::string name;
		Place place;
		float fov;
		Follow follow = {};

		// It stays there.
		void Put(const Place& new_place);
	};

	// The cameras of a map. If there are any, one of them is always selected.
	class CameraList
	{
	public:
		const std::vector<PlacedCamera>& All() const { return all; }
		PlacedCamera* Selected() { return all.empty() ? nullptr : &all[selected]; }

		// The first number that isn't the name of a camera.
		std::string FreeName() const;
		bool HasName(const std::string& name) const;
		// Also selects it. Another one can't have the same name.
		PlacedCamera& Add(const std::string& name, const Place& place, float fov);
		// Changes the camera with this name, or adds it to the end. The selected one stays the same.
		void Set(const std::string& name, const Place& place, float fov);
		// By the name, or otherwise by the number in the list, which starts with 1. Returns false if there's no such camera.
		bool Select(const std::string& name);
		// Selects the next one or the one before, and continues at the other end.
		void Step(int direction);
		// The one before it gets selected.
		void RemoveSelected();

	private:
		std::vector<PlacedCamera> all;
		size_t selected = 0;
	};

	// Moves the view smoothly from one camera to another.
	class Glide
	{
	public:
		struct View
		{
			Place place;
			float fov;
		};

		void Start(const View& from, double seconds);
		void Stop() { active = false; }
		// What to show now. The camera can move in the meantime.
		View Step(const View& to, double passed);

	private:
		bool active = false;
		View from = {};
		double seconds = 0, elapsed = 0;
	};

	// The next speed up or down from this one.
	constexpr float MIN_SPEED = 0.1f, MAX_SPEED = 20;
	float NextSpeed(float speed, int direction);
}
