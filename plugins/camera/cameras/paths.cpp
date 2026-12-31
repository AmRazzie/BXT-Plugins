// Moving the cameras along their paths, and the commands for that.

#include "scene.hpp"

#include <cmath>
#include <cstdlib>
#include <utility>

#include "demo.hpp"
#include "level_draw.hpp"
#include "times.hpp"
#include "usage.hpp"

namespace camera
{
	namespace path
	{
		namespace
		{
			constexpr double SAME_TIME = 0.01;

			bool IsBehind(const PlacedCamera& camera)
			{
				return camera.follow.mode == Follow::Mode::BEHIND;
			}

			// Where the demo is, or -1 if the path doesn't use its time now.
			double DemoTime(const Path& path)
			{
				if (!path.demo || !game->PlayingDemo())
					return -1;
				const auto timeline = demo::GetTimeline();
				return timeline.length > 0 ? timeline.position : -1;
			}

			bool Repeats(const PlacedCamera& camera)
			{
				return camera.settings.path_repeat != 0
					&& static_cast<auto_switch::When>(camera.settings.auto_when) != auto_switch::When::PATH;
			}

			void Put(PlacedCamera& camera, bool round)
			{
				auto& path = camera.path;
				const auto now = path.At(path.time, round);
				camera.place = now.place;
				path.fov = now.fov;
				path.moves = true;
			}

			void Start(PlacedCamera& camera)
			{
				auto& path = camera.path;
				path.off = path.held = path.moves = false;
				path.runs = true;
				path.time = path.points.front().time;
			}

			std::string PointName(size_t number)
			{
				return "Point " + std::to_string(number + 1);
			}

			// The selected camera, if its path can be changed or used. Otherwise it tells why not.
			PlacedCamera* Find(bool changes, size_t points)
			{
				const auto placed = FindCamera();
				if (!placed || (changes && IsLocked(placed)))
					return nullptr;
				if (IsBehind(*placed)) {
					Print("This camera " + FollowText(placed->follow) + ", so it can't move along a campath. bxt_camera_follow off stops that.");
					return nullptr;
				}
				if (placed->path.points.size() < points) {
					Print("The campath of this camera needs " + std::string(points > 1 ? "at least two points" : "a point")
						+ ". Fly the camera to a place and use bxt_camera_path_add.");
					return nullptr;
				}
				return placed;
			}

			// The number of a point as the player writes it, or -1.
			int ReadPoint(const Path& path, const char* text)
			{
				char* end;
				const long number = std::strtol(text, &end, 10);
				return end != text && !*end && number >= 1 && number <= static_cast<long>(path.points.size()) ? static_cast<int>(number - 1) : -1;
			}

			PathPoint Here(const PlacedCamera& camera)
			{
				// With the freecam, the player can look for a place without moving the camera.
				const auto& from = freecam::Flies() ? *freecam::camera : camera;
				PathPoint point{ from.place, from.Fov() };
				point.place.angles.z = 0;
				return point;
			}

			// What was changed last, for the player.
			void Changed(PlacedCamera& camera)
			{
				auto& path = camera.path;
				path.runs = false;
				path.off = false;
				// It stays there until the demo goes on.
				path.held = true;
				path.held_at = -1;
			}
		}

		bool Ended(const PlacedCamera& camera)
		{
			const auto& path = camera.path;
			if (path.points.size() < 2 || IsBehind(camera))
				return false;
			const double now = DemoTime(path);
			return now >= 0 ? !path.off && now >= path.points.back().time : !path.runs && path.time >= path.points.back().time;
		}

		bool Step(PlacedCamera& camera, bool selected_now, bool controlled, double passed)
		{
			auto& path = camera.path;
			const bool moved = std::exchange(path.moves, false), starts = std::exchange(path.starts, false) || selected_now;
			if (path.points.size() < 2 || IsBehind(camera))
				return false;
			if (starts && camera.settings.path_start != 0 && !path.off && !controlled)
				Start(camera);
			if (controlled) {
				if (moved)
					SetNumber(cvars.fov, camera.fov = path.fov);
				if (moved) usage::Accept(cvars.fov);
				Changed(camera);
				return false;
			}

			const double now = DemoTime(path);
			if (now >= 0) {
				if (path.held) {
					if (path.held_at < 0)
						path.held_at = now;
					path.held = std::abs(now - path.held_at) < SAME_TIME;
				}
				if (path.off || path.held)
					return false;
				// The time in the file isn't as even as the one of the game, so it only corrects that.
				constexpr double MOST_WRONG = 0.1, CORRECTION = 2;
				path.time += passed;
				const double wrong = now - path.time;
				path.time += passed <= 0 || std::abs(wrong) > MOST_WRONG || !moved ? wrong : wrong * std::min(passed * CORRECTION, 1.0);
				Put(camera, false);
				return true;
			}

			if (!path.runs)
				return false;
			const double first = path.points.front().time, last = path.points.back().time;
			const bool round = Repeats(camera);
			if (moved)
				path.time += passed * camera.settings.path_speed;
			if (path.time >= last) {
				if (round)
					path.time = first + std::fmod(path.time - first, last - first);
				else
					path.runs = false;
			}
			path.time = std::min(path.time, last);
			Put(camera, round);
			return true;
		}

		PlacedCamera Now(const PlacedCamera& camera)
		{
			auto now = camera;
			auto& path = now.path;
			const double time = path.points.size() < 2 || IsBehind(camera) || path.off || path.held ? -1 : DemoTime(path);
			if (time >= 0) {
				path.time = time;
				Put(now, false);
			}
			return now;
		}

		bool Moves(const PlacedCamera& camera)
		{
			const auto& path = camera.path;
			return path.points.size() >= 2 && !IsBehind(camera) && (DemoTime(path) >= 0 ? !path.off : path.runs);
		}

		std::string PointText(const Path& path, size_t number)
		{
			if (path.demo)
				return "At " + auto_switch::MomentText(path.points[number].time);
			return number == 0 ? "Start" : NumberText(path.points[number].time - path.points[number - 1].time) + " seconds after point " + std::to_string(number);
		}

		void BXT_CALL AddCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			const auto placed = Find(true, 0);
			if (!placed)
				return;
			auto& path = placed->path;
			const double seconds = argc == 1 ? ReadTime(argv[0]) : placed->settings.path_seconds;
			if (argc > 1 || seconds < 0) {
				Print("Usage: bxt_camera_path_add [seconds after the last point]");
				return;
			}
			if (path.points.size() >= Path::MOST_POINTS) {
				Print("This campath already has " + std::to_string(Path::MOST_POINTS) + " points.");
				return;
			}
			auto point = Here(*placed);
			if (path.points.empty() ? game->PlayingDemo() : DemoTime(path) >= 0) {
				const auto timeline = demo::GetTimeline();
				if (timeline.length <= 0) {
					Print("The time of this demo isn't known yet. Try it again in a moment.");
					return;
				}
				if (path.points.empty())
					path.demo = true;
				point.time = timeline.position;
			} else {
				if (path.points.empty())
					path.demo = false;
				else
					point.time = path.points.back().time + std::max(seconds, Path::SHORTEST);
			}
			const size_t before = path.points.size(), number = path.Add(point);
			Changed(*placed);

			std::string text;
			if (path.points.size() == before)
				text = PointName(number) + " is here now. Let the demo go on before you add the next one.";
			else if (before == 0)
				text = std::string("Point 1 is here. ") + (path.demo ? "Let the demo go on, fly" : "Fly") + " the camera to another place, and add the next one.";
			else
				text = PointName(number) + ": " + PointText(path, number) + "." + (path.demo ? "" : " bxt_camera_path_play moves the camera.");
			Print(text);
		}

		void BXT_CALL SetCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			const auto placed = Find(true, 1);
			if (!placed)
				return;
			auto& path = placed->path;
			const int number = argc == 1 ? ReadPoint(path, argv[0]) : -1;
			if (number < 0) {
				Print("Usage: bxt_camera_path_set <point>, which puts the point where the camera is");
				return;
			}
			auto point = Here(*placed);
			point.time = path.points[number].time;
			path.points[number] = point;
			path.current = number;
			Changed(*placed);
			Print(PointName(number) + " is here now.");
		}

		void BXT_CALL TimeCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			const auto placed = Find(true, 1);
			if (!placed)
				return;
			auto& path = placed->path;
			const int number = argc == 2 ? ReadPoint(path, argv[0]) : -1;
			const double time = argc == 2 ? ReadTime(argv[1]) : -1;
			if (number < 0 || time < 0 || (!path.demo && number == 0)) {
				Print(path.demo ? "Usage: bxt_camera_path_time <point> <time in the demo>"
					: "Usage: bxt_camera_path_time <point> <seconds after the point before it>");
				return;
			}
			path.current = number;
			if (path.demo) {
				for (const auto& other : path.points)
					if (&other != &path.points[number] && std::abs(other.time - time) < Path::SHORTEST) {
						Print("Another point already has this time.");
						return;
					}
				auto point = path.points[number];
				path.points.erase(path.points.begin() + number);
				point.time = time;
				path.Add(point);
			} else {
				path.SetSeconds(number, time);
			}
			Print(PointName(path.current) + ": " + PointText(path, path.current) + ".");
		}

		void BXT_CALL GoCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			const auto placed = Find(true, 1);
			if (!placed)
				return;
			auto& path = placed->path;
			const int number = argc == 1 ? ReadPoint(path, argv[0]) : -1;
			if (number < 0) {
				Print("Usage: bxt_camera_path_go <point>");
				return;
			}
			control::Stop();
			path.current = number;
			const auto& point = path.points[number];
			Changed(*placed);
			placed->place = point.place;
			SetNumber(cvars.fov, placed->fov = point.fov);
			usage::Accept(cvars.fov);
			if (DemoTime(path) < 0)
				return;
			path.held = false;
			const auto time = std::to_string(point.time);
			const char* const arguments[] = { time.c_str() };
			demo::GotoCommand(plugin, 1, arguments, nullptr);
		}

		void BXT_CALL RemoveCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			const auto placed = Find(true, 1);
			if (!placed)
				return;
			auto& path = placed->path;
			const int number = argc == 1 ? ReadPoint(path, argv[0]) : argc == 0 ? static_cast<int>(path.current) : -1;
			if (number < 0) {
				Print("Usage: bxt_camera_path_remove [point]. Without a number, it's the last one that you added or went to.");
				return;
			}
			path.Remove(number);
			Print("Removed point " + std::to_string(number + 1) + "." + (path.points.empty() ? " The campath has no points anymore." : ""));
		}

		void BXT_CALL ClearCommand(bxt_plugin*, int, const char* const*, void*)
		{
			const auto placed = FindCamera();
			if (!placed || IsLocked(placed))
				return;
			placed->path = {};
			Print("The camera \"" + placed->name + "\" has no campath now.");
		}

		void BXT_CALL PlayCommand(bxt_plugin*, int, const char* const*, void*)
		{
			const auto placed = Find(false, 2);
			if (!placed)
				return;
			control::Stop();
			Start(*placed);
			Print(DemoTime(placed->path) >= 0 ? "The camera moves along its campath with the demo." : "The camera moves along its campath.");
		}

		void BXT_CALL StopCommand(bxt_plugin*, int, const char* const*, void*)
		{
			const auto placed = Find(false, 1);
			if (!placed)
				return;
			placed->path.runs = false;
			placed->path.off = placed->path.demo;
			Print("The camera doesn't move along its campath anymore.");
		}

		void BXT_CALL ListCommand(bxt_plugin*, int, const char* const*, void*)
		{
			const auto placed = Find(false, 1);
			if (!placed)
				return;
			const auto& path = placed->path;
			std::string text = "The campath of the camera \"" + placed->name + "\":";
			for (size_t i = 0; i < path.points.size(); ++i) {
				const auto& origin = path.points[i].place.origin;
				text += "\n" + std::to_string(i + 1) + ". " + PointText(path, i) + ", at " + NumberText(std::round(origin.x)) + " "
					+ NumberText(std::round(origin.y)) + " " + NumberText(std::round(origin.z)) + ", field of view " + NumberText(path.points[i].fov);
			}
			Print(text);
		}

		std::vector<Command> Commands()
		{
			return {
				{ "bxt_camera_path", ListCommand },
				{ "bxt_camera_path_add", AddCommand },
				{ "bxt_camera_path_set", SetCommand },
				{ "bxt_camera_path_time", TimeCommand },
				{ "bxt_camera_path_go", GoCommand },
				{ "bxt_camera_path_remove", RemoveCommand },
				{ "bxt_camera_path_clear", ClearCommand },
				{ "bxt_camera_path_play", PlayCommand },
				{ "bxt_camera_path_stop", StopCommand },
			};
		}

		namespace
		{
			// The selected camera, or nullptr if it has no path that can be drawn.
			PlacedCamera* WithPoints()
			{
				const auto placed = NoHud() ? nullptr : Selected();
				return placed && !placed->path.points.empty() && !IsBehind(*placed) ? placed : nullptr;
			}

			bool ShownIn(bool in_picture)
			{
				// The freecam covers the player's view, so it has the same lines as that.
				return in_picture ? Enabled(cvars.path_show_in_picture) || (freecam::camera && Enabled(cvars.path_show)) : Enabled(cvars.path_show);
			}

			std::vector<LevelLines> Lines()
			{
				const auto placed = WithPoints();
				if (!placed)
					return {};
				const auto& path = placed->path;
				std::vector<float> line, marks, current;
				const auto add = [](std::vector<float>& to, const Vec3& a, const Vec3& b) {
					to.insert(to.end(), { a.x, a.y, a.z, b.x, b.y, b.z });
				};
				constexpr int PARTS = 16;
				const bool round = Repeats(*placed);
				for (size_t i = 0; i + 1 < path.points.size(); ++i) {
					const double start = path.points[i].time, part = (path.points[i + 1].time - start) / PARTS;
					auto from = path.points[i].place.origin;
					for (int j = 1; j <= PARTS; ++j) {
						const auto to = j == PARTS ? path.points[i + 1].place.origin : path.At(start + part * j, round).place.origin;
						add(line, from, to);
						from = to;
					}
				}
				// A small cross at every point, with the cone of the camera there.
				for (size_t i = 0; i < path.points.size(); ++i) {
					constexpr float SIZE = 4, CONE = 20;
					const auto& at = path.points[i].place;
					auto& to = i == path.current ? current : marks;
					const auto& origin = at.origin;
					add(to, { origin.x - SIZE, origin.y, origin.z }, { origin.x + SIZE, origin.y, origin.z });
					add(to, { origin.x, origin.y - SIZE, origin.z }, { origin.x, origin.y + SIZE, origin.z });
					add(to, { origin.x, origin.y, origin.z - SIZE }, { origin.x, origin.y, origin.z + SIZE });
					AddCone(to, path.points[i], CONE);
				}
				return { { line, { 1, 0.69f, 0.1f, 1 }, 2 }, { marks, { 1, 1, 1, 1 }, 2 }, { current, { 0.2f, 1, 0.3f, 1 }, 3 } };
			}
		}

		const Path* Drawn(bool in_picture)
		{
			const auto placed = ShownIn(in_picture) ? WithPoints() : nullptr;
			return placed ? &placed->path : nullptr;
		}

		void SelectPoint(size_t number)
		{
			const auto placed = WithPoints();
			if (placed && number < placed->path.points.size())
				placed->path.current = number;
		}

		void MovePoint(size_t number, const Vec3& origin)
		{
			const auto placed = WithPoints();
			if (!placed || placed->locked || number >= placed->path.points.size())
				return;
			placed->path.points[number].place.origin = origin;
			Changed(*placed);
		}

		void Draw()
		{
			auto all = ShownIn(false) ? Lines() : std::vector<LevelLines>();
			for (auto& cones : CameraCones(false))
				all.push_back(std::move(cones));
			if (all.empty())
				return;
			api->draw_mode(plugin, BXT_RENDER_COLOR);
			for (const auto& lines : all) {
				if (lines.vertices.empty())
					continue;
				api->draw_color(plugin, &lines.color.r);
				api->draw_line_width(plugin, lines.width);
				api->draw_vertices(plugin, BXT_LINES, lines.vertices.data(), lines.vertices.size() / 3);
			}
			api->draw_line_width(plugin, 1);
		}

		void DrawInPicture(bool video)
		{
			game->only_on_screen = nullptr;
			const bool flies = freecam::camera.has_value();
			std::vector<LevelLines> lines;
			if (ShownIn(true))
				lines = Lines();
			if (Enabled(cvars.path_show_in_picture) || flies)
				for (auto& cones : CameraCones(true))
					lines.push_back(std::move(cones));
			if (lines.empty())
				return;
			const auto view = GetLevelView();
			if (video)
				game->only_on_screen = [lines, view] { DrawInLevel(lines, view); };
			else
				DrawInLevel(lines, view);
		}
	}
}
