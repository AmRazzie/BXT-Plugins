#pragma once

#include <functional>
#include <optional>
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
		enum class What
		{
			ONE, // The player or the entity below.
			AIMED, // Only in presets: what the player aims at when they add the camera.
			PROJECTILES, // What the player shoots or throws, one after the other. See PlacedCamera::shot.
		} what = What::ONE;
		int entity = 0; // 0 is the player.
		std::string model; // Of the entity.
		// The game had the entity since then. A number from a file could be too big for the engine.
		bool found = false;

		bool Player() const { return what == What::ONE && entity == 0; }
	};

	// The projectile that a camera follows now. It isn't saved.
	struct Shot
	{
		int entity = 0; // Or 0 for none.
		int number = 0; // Later ones have higher numbers.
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
		// From where it sees the target, in degrees away from its place behind it. The tilt is the angle up and down.
		float side = 0, tilt = 0;
		float keep_angle = 0; // 0 or 1. The angle to which the player turned it stays, and is the one above.
		// For selecting the next camera without the player, see auto_switch. Another camera can only switch to this one if
		// auto_use is 1. The others are for when and how the next one comes after this one.
		float auto_use = 1, auto_when = 0, auto_seconds = 5, auto_lost = 1, auto_random = 0;
		float glide = 0; // How many seconds the view takes to go to this camera.
		float in_grid = 1; // 0 or 1. Whether the grid shows it.
		// The path. These are 0 or 1: it starts when the camera gets selected, and it starts again at its end.
		float path_start = 1, path_repeat = 0;
		float path_speed = 1; // Not for the ones with the time of a demo.
		float path_seconds = 3; // Until a new point.
	};

	// The player turns the camera around the target with the mouse, while the player can still move.
	struct Orbit
	{
		bool on = false;
		bool ready = false; // It follows now, and these are its angles.
		float yaw = 0; // In the level.
		float tilt = 0; // The same as in the settings.
	};

	// Where a camera is used. The ones of a demo or a folder of demos are only there while such a demo plays.
	struct Belongs
	{
		enum class To { MAP, DEMO, FOLDER } to = To::MAP;
		std::string owner; // The name of the demo or the folder, which is empty for the one with all demos.

		// The name of the demo is empty if none plays.
		bool Fits(const std::string& demo) const;
	};

	// Which one a camera is in the file.
	struct CameraKey
	{
		Belongs belongs;
		std::string map, name;

		bool operator==(const CameraKey& other) const;
	};

	struct PathPoint
	{
		Place place;
		float fov = 90;
		double time = 0;
	};

	// The camera moves smoothly through these points.
	struct Path
	{
		static constexpr size_t MOST_POINTS = 200;
		static constexpr double SHORTEST = 0.05; // Seconds between two points.

		std::vector<PathPoint> points; // Sorted by their time.
		bool demo = false; // The times are the ones of the demo, and otherwise the first point has 0.

		bool off = false; // It doesn't move with the demo.
		bool runs = false; // It moves with the time of the game.
		bool starts = false; // Another level or the same one was loaded.
		// The player put the camera somewhere else, and it stays there until the demo goes on.
		bool held = false;
		double held_at = -1; // The time of the demo, or -1 if that's not known yet.
		double time = 0;
		bool moves = false; // The camera is on its path in this frame, and this is its field of view there.
		float fov = 90;
		size_t current = 0; // The last one that the player added or went to.

		// The last point is at the same place as the first one.
		bool Closed() const;
		// If it goes around and around, it doesn't stop at the end of a closed path.
		PathPoint At(double time, bool round) const;
		// Replaces the one with the same time. Returns its number, from 0.
		size_t Add(const PathPoint& point);
		// After the one before it. The next ones move with it.
		void SetSeconds(size_t number, double seconds);
		void Remove(size_t number);
	};

	struct PlacedCamera
	{
		int id; // Not used by any other camera, also on other maps.
		std::string name;
		Place place;
		float fov;
		FollowSettings settings = {};
		Follow follow = {};
		// The entity that it followed last, also while it follows something else. It isn't saved.
		Follow picked = {};
		Shot shot = {}; // Only for Follow::What::PROJECTILES.
		// If it follows now, and where it was before that.
		enum class State { NEW, FOLLOWS, LOST } state = State::NEW;
		Place start = {};
		double hidden_seconds = 0; // How long the target is out of view.
		// Then it stays there, but it can still turn to look at something.
		bool locked = false;
		Place home = {}; // Where it was locked.

		// The player flies it now, or did that until the last frame. A camera that moves behind something goes back after
		// that, and this is where it was before.
		bool flown = false;
		Place behind = {};
		Orbit orbit = {};

		std::vector<double> moments = {}; // When it gets selected in demos, sorted.
		Path path = {};

		Belongs belongs = {};
		// For the ones of demos and folders: their map, and where they are on that map while they aren't used or are on another
		// one.
		std::string map;
		Place own = {};
		bool away = false; // On another map than its own.

		// Whether it's used on all maps of a demo.
		bool Travels() const;
		// The number of the entity that it follows now, or 0 for the player or nothing.
		int Entity() const { return follow.mode == Follow::Mode::OFF ? 0 : follow.what == Follow::What::PROJECTILES ? shot.entity : follow.entity; }
		// Follows this from now on.
		void SetFollow(const Follow& new_follow);
		// The player doesn't fly it anymore.
		void Land();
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
		float Fov() const { return path.moves ? path.fov : fov; }
	};

	// The cameras of a map. If there are any, one of them is always selected.
	int NewCameraId();

	class CameraList
	{
	public:
		const std::vector<PlacedCamera>& All() const { return all; }
		PlacedCamera& At(size_t number) { return all[number]; }
		PlacedCamera* Selected() { return all.empty() ? nullptr : &all[selected]; }

		// The first number that isn't the name of a camera.
		std::string FreeName() const;
		bool HasName(const std::string& name) const;
		// Also selects it. Another one can't have the same name.
		PlacedCamera& Add(const std::string& name, const Place& place, float fov, const FollowSettings& settings = {});
		// Moves the camera with this name, or adds one with these settings to the end. The selected one stays the same.
		PlacedCamera& Set(const std::string& name, const Place& place, float fov, const FollowSettings& settings = {}, const Belongs& belongs = {});
		// The ones of a demo can have the same names as the ones of the map.
		PlacedCamera* Find(const std::string& name, const Belongs& belongs);
		// Takes cameras out of the list. The selected one stays the same if it's still there.
		std::vector<PlacedCamera> Take(const std::function<bool(const PlacedCamera&)>& which);
		// To the end, without selecting it.
		void Insert(const PlacedCamera& camera);
		void SelectAt(size_t number) { selected = number < all.size() ? number : selected; }
		// The selected one. Returns false if another camera has this name.
		bool Rename(const std::string& name);
		// By the name, or otherwise by the number in the list, which starts with 1. Returns false if there's no such camera.
		// If the selected one already has this name, it's the next one with it.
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
		bool Active() const { return active; }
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
