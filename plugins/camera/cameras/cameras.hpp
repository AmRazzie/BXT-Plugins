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
		// The game had the entity since then. A number from a file could be too big for the engine.
		bool found = false;
	};

	// How a camera follows. Every camera has its own.
	struct FollowSettings
	{
		float distance = 150, height = 40;
		float smooth = 0.2f; // In seconds.
		float steady = 0; // How much of going up and down in jumps is left out, up to 1.
		// These are 0 or 1.
		float level = 0; // The camera never goes or turns up and down.
		float wait = 0; // It starts when the target gets into its view.
		// What it does when the target is out of its view for some time.
		static constexpr float KEEP = 0, STAY = 1, RETURN = 2;
		float stop = KEEP;
		float stop_time = 1; // In seconds.
	};

	struct PlacedCamera
	{
		int id; // Not used by any other camera, also on other maps.
		std::string name;
		Place place;
		float fov;
		FollowSettings settings = {};
		Follow follow = {};
		// If it follows now, and where it was before that.
		enum class State { NEW, FOLLOWS, LOST } state = State::NEW;
		Place start = {};
		double hidden_seconds = 0; // How long the target is out of view.
		// Then it stays there, but it can still turn to look at something.
		bool locked = false;
		Place home = {}; // Where it was locked.

		// It stays there.
		void Put(const Place& new_place);
		void Lock();
		// It goes back to where it was locked.
		void StopFollowing();
		// If it waits for the target or can lose it, it starts again at the same place as before.
		void Restart();
		// For every frame in which it follows. Returns true if it lost the target now.
		bool Watch(bool sees, double passed);
		// Where it is without following.
		const Place& OwnPlace() const;
		bool KeepsStart() const;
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
		PlacedCamera& Add(const std::string& name, const Place& place, float fov, const FollowSettings& settings = {});
		// Moves the camera with this name, or adds one with these settings to the end. The selected one stays the same.
		PlacedCamera& Set(const std::string& name, const Place& place, float fov, const FollowSettings& settings = {});
		// The selected one. Returns false if another camera has this name.
		bool Rename(const std::string& name);
		// By the name, or otherwise by the number in the list, which starts with 1. Returns false if there's no such camera.
		bool Select(const std::string& name);
		// Selects the next one or the one before, and continues at the other end.
		void Step(int direction);
		// The one before it gets selected.
		void RemoveSelected();
		void RestartAll();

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
