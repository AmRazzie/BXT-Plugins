// The commands for the cameras.

#include "scene.hpp"

#include "usage.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace camera
{
	std::map<std::string, CameraList> cameras;

	const std::vector<FollowSetting> follow_settings = {
		{ "distance", cvars.follow_distance, &cvars.default_distance, &FollowSettings::distance, 0, 5000 },
		{ "height", cvars.follow_height, &cvars.default_height, &FollowSettings::height, -5000, 5000 },
		{ "smooth", cvars.follow_smooth, &cvars.default_smooth, &FollowSettings::smooth, 0, 10 },
		{ "steady", cvars.follow_steady, &cvars.default_steady, &FollowSettings::steady, 0, 1 },
		{ "level", cvars.follow_level, &cvars.default_level, &FollowSettings::level, 0, 1 },
		{ "wait", cvars.follow_wait, &cvars.default_wait, &FollowSettings::wait, 0, 1 },
		{ "stop", cvars.follow_stop, &cvars.default_stop, &FollowSettings::stop, 0, 2 },
		{ "stop_time", cvars.follow_stop_time, &cvars.default_stop_time, &FollowSettings::stop_time, 0, 60 },
		{ "side", cvars.follow_side, nullptr, &FollowSettings::side, -180, 180 },
		{ "tilt", cvars.follow_tilt, nullptr, &FollowSettings::tilt, -89, 89 },
		{ "keep_angle", cvars.follow_keep_angle, &cvars.default_keep_angle, &FollowSettings::keep_angle, 0, 1 },
		{ "auto", cvars.auto_use, nullptr, &FollowSettings::auto_use, 0, 1, true },
		{ "auto_when", cvars.auto_when, &cvars.default_auto_when, &FollowSettings::auto_when, 0, 4, true },
		{ "auto_seconds", cvars.auto_seconds, &cvars.default_auto_seconds, &FollowSettings::auto_seconds, 0.1f, 3600, true },
		{ "auto_lost", cvars.auto_lost, &cvars.default_auto_lost, &FollowSettings::auto_lost, 0, 3600, true },
		{ "auto_random", cvars.auto_random, &cvars.default_auto_random, &FollowSettings::auto_random, 0, 1, true },
		{ "glide", cvars.select_time, &cvars.default_select_time, &FollowSettings::glide, 0, 60, true },
		{ "grid", cvars.in_grid, nullptr, &FollowSettings::in_grid, 0, 1 },
		{ "path_start", cvars.path_start, nullptr, &FollowSettings::path_start, 0, 1, false, true },
		{ "path_repeat", cvars.path_repeat, nullptr, &FollowSettings::path_repeat, 0, 1, false, true },
		{ "path_speed", cvars.path_speed, nullptr, &FollowSettings::path_speed, 0.05f, 20, false, true },
		{ "path_seconds", cvars.path_seconds, nullptr, &FollowSettings::path_seconds, 0.1f, 3600, false, true },
	};

	namespace
	{
		const std::string MOMENT = "moment_"; // With a number behind it.

		// The camera that has its settings in the variables.
		int settings_owner = 0;
	}

	PlacedCamera* Selected()
	{
		const auto list = cameras.find(Map());
		return list == cameras.end() ? nullptr : list->second.Selected();
	}

	void UpdateSettings()
	{
		const auto placed = Selected();
		const bool other = placed && placed->id != settings_owner;
		settings_owner = placed ? placed->id : 0;
		if (!placed)
			return;
		if (other)
			SetNumber(cvars.fov, placed->fov);
		else
			placed->fov = Number(cvars.fov, MIN_FOV, MAX_FOV);
		if (other) usage::Accept(cvars.fov);
		const bool waited = placed->settings.wait != 0;
		for (const auto& setting : follow_settings) {
			auto& value = placed->settings.*setting.value;
			if (other)
				SetNumber(setting.cvar, value);
			else
				value = Number(setting.cvar, setting.min, setting.max);
			if (other) usage::Accept(setting.cvar);
		}
		if (!waited && placed->settings.wait != 0) {
			placed->Restart();
			follower.Reset();
		}
	}

	FollowSettings DefaultSettings()
	{
		FollowSettings settings;
		for (const auto& setting : follow_settings)
			if (setting.standard)
				settings.*setting.value = Number(*setting.standard, setting.min, setting.max);
		return settings;
	}

	void ShowSettings()
	{
		settings_owner = 0;
		UpdateSettings();
	}

	PlacedCamera* FindCamera()
	{
		if (LoadedMap().empty())
			return nullptr;
		UpdateSetup();
		UpdateSettings();
		const auto placed = Selected();
		if (!placed)
			Print("There's no camera on this map. bxt_camera_place places one.");
		return placed;
	}

	bool IsLocked(const PlacedCamera* camera)
	{
		if (!camera || !camera->locked)
			return false;
		Print("The camera \"" + camera->name + "\" is locked. bxt_camera_lock unlocks it.");
		return true;
	}

	std::string FollowText(const Follow& follow)
	{
		if (follow.mode == Follow::Mode::OFF)
			return "";
		return (follow.mode == Follow::Mode::LOOK ? "looks at " : "moves behind ")
			+ (follow.what == Follow::What::PROJECTILES ? "your projectiles" : follow.entity ? "entity " + std::to_string(follow.entity) + " (" + follow.model + ")" : "the player");
	}

	SavedCamera ToSaved(const std::string& name, const PlacedCamera& camera, bool used)
	{
		const bool here = used && !(camera.away && camera.Travels());
		const auto& place = here ? camera.OwnPlace() : camera.own;
		SavedCamera result{ here ? Map() : camera.map, name, { place.origin.x, place.origin.y, place.origin.z, place.angles.x, place.angles.y, camera.fov } };
		for (const auto& setting : follow_settings)
			result.settings[setting.name] = camera.settings.*setting.value;
		if (camera.locked)
			result.settings["locked"] = 1;
		for (size_t i = 0; i < camera.moments.size(); ++i)
			result.settings[MOMENT + std::to_string(i + 1)] = camera.moments[i];
		result.follow = camera.follow;
		if (!camera.path.points.empty())
			result.path = camera.path;
		result.belongs = camera.belongs;
		return result;
	}

	void ApplySettings(const SavedCamera& from, PlacedCamera& camera)
	{
		for (const auto& setting : follow_settings) {
			const auto value = from.settings.find(setting.name);
			// A 0 below the smallest value is from version 2.32, where it meant the same as for other cameras.
			if (value != from.settings.end() && (value->second != 0 || setting.min <= 0))
				camera.settings.*setting.value = std::min(std::max(static_cast<float>(value->second), setting.min), setting.max);
		}
		// Files from before that don't have these.
		if (from.settings.count("auto")) {
			camera.moments.clear();
			camera.path = {};
		}
		if (from.path)
			camera.path = *from.path;
		for (const auto& setting : from.settings)
			if (setting.first.rfind(MOMENT, 0) == 0 && setting.second >= 0 && camera.moments.size() < auto_switch::MOST_MOMENTS)
				camera.moments.push_back(setting.second);
		std::sort(camera.moments.begin(), camera.moments.end());
		if (from.follow) {
			camera.follow = from.follow->what == Follow::What::AIMED ? Follow{} : *from.follow;
			if (camera.follow.entity)
				camera.picked = camera.follow;
		}
		camera.shot = {};
		camera.state = PlacedCamera::State::NEW;
		camera.orbit = {};
		const auto locked = from.settings.find("locked");
		if (locked != from.settings.end() && locked->second != 0 && camera.follow.mode != Follow::Mode::BEHIND)
			camera.Lock();
		follower.Reset();
	}

	namespace
	{
		void PrintPlace(const std::string& what, const Place& placed)
		{
			char text[256];
			std::snprintf(text, sizeof(text), "%s To put it here again: bxt_camera_set %.2f %.2f %.2f %.2f %.2f", what.c_str(),
				placed.origin.x, placed.origin.y, placed.origin.z, placed.angles.x, placed.angles.y);
			Print(text);
		}

		void AddCamera(CameraList& list, const std::string& name, const Place& place)
		{
			UpdateSettings();
			auto& camera = list.Add(name, place, Number(cvars.fov, MIN_FOV, MAX_FOV), DefaultSettings());
			camera.belongs = UsedBelongs();
			camera.map = Map();
			UpdateSettings();
		}

		bool PlaceSelected(const Place& place)
		{
			const auto map = LoadedMap();
			if (map.empty())
				return false;
			UpdateSetup();
			auto& list = cameras[map];
			if (IsLocked(list.Selected()))
				return false;
			if (const auto placed = list.Selected())
				placed->Put(place);
			else
				AddCamera(list, list.FreeName(), place);
			glide.Stop();
			PrintPlace(list.All().size() > 1 ? "Placed the camera \"" + list.Selected()->name + "\"." : "Placed the camera.", place);
			if (!Enabled(cvars.show))
				Print("Its view is hidden, bxt_camera 1 shows it.");
			TellMissing();
			return true;
		}

		void BXT_CALL SetCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			float values[5];
			bool valid = argc == 5;
			for (int i = 0; i < 5 && valid; ++i) {
				char* end;
				values[i] = std::strtof(argv[i], &end);
				valid = end != argv[i] && !*end && std::abs(values[i]) <= 100000;
			}
			if (!valid) {
				Print("Usage: bxt_camera_set <x> <y> <z> <pitch> <yaw>");
				return;
			}
			PlaceSelected({ { values[0], values[1], values[2] }, { values[3], values[4], 0 } });
		}

		void Zoom(float direction)
		{
			const float old = freecam::Flies() ? freecam::camera->fov : Number(cvars.fov, MIN_FOV, MAX_FOV);
			const float fov = std::min(std::max(old + direction * Number(cvars.fov_step, 0.1f, MAX_FOV), MIN_FOV), MAX_FOV);
			if (freecam::Flies())
				freecam::camera->fov = fov;
			else
				SetNumber(cvars.fov, fov);
		}

		// The view goes from what it shows now to the selected camera.
		void ShowSelected(bool show_name = true)
		{
			freecam::Remove();
			UpdateSettings();
			if (show_name)
				selected_at = Now();
			const float seconds = Number(cvars.select_time, 0, 60);
			if (shown)
				glide.Start(*shown, seconds);
		}

		void PrintCameras()
		{
			auto& list = cameras[Map()];
			std::string text = "Cameras on this map:";
			int number = 0;
			for (const auto& camera : list.All()) {
				char place[128];
				std::snprintf(place, sizeof(place), " at %.0f %.0f %.0f, field of view %g", camera.place.origin.x, camera.place.origin.y,
					camera.place.origin.z, camera.fov);
				text += "\n" + std::to_string(++number) + ". " + camera.name + place + (&camera == list.Selected() ? " (selected)" : "");
				const auto follow = FollowText(camera.follow);
				text += (follow.empty() ? "" : ", " + follow) + (camera.locked ? ", locked" : "");
				if (!camera.path.points.empty())
					text += ", campath with " + std::to_string(camera.path.points.size()) + (camera.path.points.size() > 1 ? " points" : " point");
			}
			Print(text);
		}

		void StepCamera(int direction)
		{
			if (!FindCamera())
				return;
			auto& list = cameras[Map()];
			if (list.All().size() < 2) {
				Print("There's only one camera on this map. bxt_camera_add adds another one.");
				return;
			}
			list.Step(direction);
			ShowSelected();
		}

		void BXT_CALL ListCommand(bxt_plugin*, int, const char* const*, void*)
		{
			if (!FindCamera())
				return;
			PrintCameras();
		}

		void ChangeSpeed(int direction)
		{
			const float speed = NextSpeed(Number(cvars.speed, MIN_SPEED, MAX_SPEED), direction);
			SetNumber(cvars.speed, speed);
			Print("The speed of the camera is " + NumberText(speed) + ".");
		}

		void BXT_CALL SpeedUpCommand(bxt_plugin*, int, const char* const*, void*)
		{
			ChangeSpeed(1);
		}

		void BXT_CALL SpeedDownCommand(bxt_plugin*, int, const char* const*, void*)
		{
			ChangeSpeed(-1);
		}

		Glide::View FromSaved(const SavedCamera& camera)
		{
			float values[6];
			for (int i = 0; i < 6; ++i)
				values[i] = static_cast<float>(camera.values[i]);
			return { { { values[0], values[1], values[2] }, { values[3], values[4], 0 } }, std::min(std::max(values[5], MIN_FOV), MAX_FOV) };
		}

	}

	void BXT_CALL ZoomInCommand(bxt_plugin*, int, const char* const*, void*)
	{
		Zoom(-1);
	}

	void BXT_CALL ZoomOutCommand(bxt_plugin*, int, const char* const*, void*)
	{
		Zoom(1);
	}

	void control::Stop()
	{
		if (freecam::Flies())
			freecam::Stop();
		if (!enabled)
			return;
		enabled = false;
		const auto placed = Selected();
		if (placed && placed->follow.mode == Follow::Mode::BEHIND)
			Print("You control the player again, and the camera " + FollowText(placed->follow) + " again.");
		else if (placed)
			PrintPlace("You control the player again.", placed->place);
		else
			Print("You control the player again.");
	}

	void BXT_CALL PlaceCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const auto old = Selected();
		const int old_id = control::enabled && old ? old->id : 0;
		const auto placed = AddHere("");
		if (!placed)
			return;
		PrintPlace("Placed the camera \"" + placed->name + "\".", placed->place);
		if (!Enabled(cvars.show))
			Print("Its view is hidden, bxt_camera 1 shows it.");
		TellMissing();
		// The one that the player flies goes on, and the new one stays there.
		if (!old_id)
			return;
		auto& list = cameras[Map()];
		for (size_t i = 0; i < list.All().size(); ++i)
			if (list.At(i).id == old_id)
				list.SelectAt(i);
		UpdateSettings();
	}

	void BXT_CALL ControlCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (control::enabled && !freecam::camera) {
			control::Stop();
			return;
		}
		if (!FindCamera() || IsLocked(Selected()))
			return;
		if (!Enabled(cvars.show)) {
			Print("The camera's view is hidden, bxt_camera 1 shows it.");
			return;
		}
		if (!control::original) {
			Print("CL_CreateMove couldn't be hooked in this game, so the camera can't be controlled.");
			return;
		}
		freecam::Remove();
		control::enabled = true;
		control::mouse = control::Mouse::UNKNOWN;
		Print(std::string("You control the camera. Move and look around like the player, jump goes up and duck goes down. "
			"Run bxt_camera_control again to stop.") + (Selected()->follow.mode == Follow::Mode::OFF ? "" : " Then the camera follows again."));
	}

	void BXT_CALL OrbitCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const auto placed = FindCamera();
		if (!placed)
			return;
		auto& orbit = placed->orbit;
		if (orbit.on) {
			orbit = {};
			Print(placed->settings.keep_angle != 0 ? "The mouse is for the player again, and the camera keeps this angle."
				: "The mouse is for the player again, and the camera " + FollowText(placed->follow) + " again.");
			return;
		}
		if (placed->follow.mode != Follow::Mode::BEHIND) {
			Print("This only works for a camera that moves behind something. bxt_camera_follow player behind does that.");
			return;
		}
		if (!Enabled(cvars.show)) {
			Print("The camera's view is hidden, bxt_camera 1 shows it.");
			return;
		}
		if (!control::original) {
			Print("CL_CreateMove couldn't be hooked in this game, so the camera can't be turned.");
			return;
		}
		control::Stop();
		orbit.on = true;
		orbit_at = Now();
		control::mouse = control::Mouse::UNKNOWN;
		Print("The mouse turns the camera now, and you can still move the player. Run bxt_camera_orbit again to stop.");
	}

	void BXT_CALL GridCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const bool show = !Enabled(cvars.grid);
		if (show && !FindCamera())
			return;
		SetNumber(cvars.grid, show);
		if (show && Enabled(cvars.show) && !freecam::camera && !control::enabled && GridCameras().empty()) {
			Print("The grid is on, but it needs two cameras of this map. Until then, you see the game.");
			return;
		}
		Print(show ? "The screen shows up to four cameras of this map. Click a view to select its camera, and run bxt_camera_grid again for the game."
			: "The grid of cameras is off.");
	}

	void BXT_CALL SwitchCommand(bxt_plugin*, int, const char* const*, void*)
	{
		// The selected camera covers the screen instead of the grid.
		if (!GridCameras().empty())
			SetNumber(cvars.grid, 0);
		if (!whole_screen && !freecam::camera) {
			if (!FindCamera())
				return;
			if (!Enabled(cvars.show)) {
				Print("The camera's view is hidden, bxt_camera 1 shows it.");
				return;
			}
		}
		whole_screen = !whole_screen;
		Print(whole_screen ? "The whole screen shows the camera's view. Run bxt_camera_switch again for the player's view."
			: "The whole screen shows the player's view.");
	}

	PlacedCamera* AddHere(std::string name)
	{
		const auto map = LoadedMap();
		if (map.empty())
			return nullptr;
		UpdateSetup();
		auto& list = cameras[map];
		if (name.empty())
			name = list.FreeName();
		if (!SavedCameras::ValidName(name)) {
			Print("Usage: bxt_camera_add [name]");
			return nullptr;
		}
		if (list.HasName(name)) {
			Print("There's already a camera with the name \"" + name + "\" on this map.");
			return nullptr;
		}
		// This is the camera while they control it.
		const auto flown = control::enabled ? ViewedCamera() : nullptr;
		auto place = flown ? flown->place : player_view;
		place.angles.z = 0;
		const float fov = freecam::Flies() ? freecam::camera->fov : 0;
		AddCamera(list, name, place);
		if (fov > 0) {
			list.Selected()->fov = fov;
			ShowSettings();
		}
		if (!freecam::camera)
			glide.Stop();
		selected_at = Now();
		return list.Selected();
	}

	void BXT_CALL AddCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (const auto camera = AddHere(JoinName(argc, argv))) {
			PrintPlace("Added the camera \"" + camera->name + "\" and selected it.", camera->place);
			TellMissing();
		}
	}

	void BXT_CALL NextCommand(bxt_plugin*, int, const char* const*, void*)
	{
		StepCamera(1);
	}

	void BXT_CALL PreviousCommand(bxt_plugin*, int, const char* const*, void*)
	{
		StepCamera(-1);
	}

	void BXT_CALL SelectCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto old = FindCamera();
		if (!old)
			return;
		const int old_id = old->id;
		const auto name = JoinName(argc, argv);
		if (!cameras[Map()].Select(name)) {
			Print(name.empty() ? "Usage: bxt_camera_select <name>" : "There's no camera with the name \"" + name + "\" on this map.");
			PrintCameras();
			return;
		}
		if (Selected()->id != old_id)
			ShowSelected();
	}

	void BXT_CALL RenameCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto placed = FindCamera();
		if (!placed)
			return;
		const auto name = JoinName(argc, argv);
		if (!SavedCameras::ValidName(name)) {
			Print("Usage: bxt_camera_rename <name>");
			return;
		}
		const auto old = placed->name;
		if (cameras[Map()].Rename(name))
			Print("Renamed the camera \"" + old + "\" to \"" + name + "\".");
		else
			Print("There's already a camera with the name \"" + name + "\" on this map.");
	}

	void BXT_CALL LockCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto selected = FindCamera();
		if (!selected)
			return;
		auto placed = selected;
		if (argc > 0) {
			auto& list = cameras[Map()];
			const auto& all = list.All();
			const auto name = JoinName(argc, argv);
			const int number = std::atoi(name.c_str());
			const auto found = std::find_if(all.begin(), all.end(), [&](const PlacedCamera& camera) { return SameName(camera.name, name); });
			if (found != all.end()) {
				placed = &list.At(found - all.begin());
			} else if (number > 0 && number <= static_cast<int>(all.size())) {
				placed = &list.At(number - 1);
			} else {
				Print("There's no camera with the name \"" + name + "\".");
				return;
			}
		}
		if (placed->locked) {
			placed->locked = false;
			Print("The camera \"" + placed->name + "\" isn't locked anymore.");
			return;
		}
		if (placed->follow.mode == Follow::Mode::BEHIND) {
			Print("This camera " + FollowText(placed->follow) + ", so it can't be locked. bxt_camera_follow off stops that.");
			return;
		}
		if (placed == selected)
			control::Stop();
		placed->Lock();
		Print("Locked the camera \"" + placed->name + "\". It can't be moved or removed until you unlock it.");
	}

	void BXT_CALL RemoveCommand(bxt_plugin*, int, const char* const*, void*)
	{
		if (!FindCamera() || IsLocked(Selected()))
			return;
		control::Stop();
		cameras[Map()].RemoveSelected();
		glide.Stop();
		UpdateSettings();
		selected_at = Now();
	}

	void BXT_CALL FollowCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto placed = FindCamera();
		if (!placed)
			return;
		const auto usage = [&] {
			Print("Usage: bxt_camera_follow <player | aim | pick | projectiles | entity number> [look | behind], or bxt_camera_follow off");
			const auto text = FollowText(placed->follow);
			Print(text.empty() ? "This camera doesn't follow anything." : "This camera " + text + ".");
		};
		const std::string what = argc > 0 ? argv[0] : "", how = argc > 1 ? argv[1] : "look";
		if (argc == 1 && what == "off") {
			placed->StopFollowing();
			Print("The camera doesn't follow anything now.");
			return;
		}
		char* end;
		const long number = std::strtol(what.c_str(), &end, 10);
		const bool is_number = !what.empty() && !*end && number > 0 && number < 4096;
		if (argc < 1 || argc > 2 || (how != "look" && how != "behind") || (what != "player" && what != "aim" && what != "pick" && what != "projectiles" && !is_number)) {
			usage();
			return;
		}

		if (how == "behind" && IsLocked(placed))
			return;

		if (what == "pick") {
			Print(pick::Start(*placed, how == "look" ? Follow::Mode::LOOK : Follow::Mode::BEHIND));
			return;
		}

		Follow follow;
		follow.mode = how == "look" ? Follow::Mode::LOOK : Follow::Mode::BEHIND;
		if (what == "projectiles") {
			follow.what = Follow::What::PROJECTILES;
		} else if (what != "player") {
			follow.entity = is_number ? static_cast<int>(number) : FindAimed(Aim(*placed));
			Target target;
			if (follow.entity == 0) {
				Print("There's nothing where you are looking.");
				return;
			}
			// Other numbers could be too big for the engine.
			if (!last_visible.count(follow.entity) || !game->FindTarget(follow.entity, target)) {
				Print("Entity " + std::to_string(follow.entity) + " isn't near you or the camera now.");
				return;
			}
			follow.model = target.model;
		}
		placed->SetFollow(follow);
		follower.Reset();
		if (shown)
			glide.Start(*shown, Number(cvars.select_time, 0, 60));
		Print("The camera " + FollowText(follow) + "." + (what == "projectiles" ? " It waits for your next one." : ""));
	}

	PlacedCamera FromFile(const SavedCamera& camera)
	{
		const auto loaded = FromSaved(camera);
		PlacedCamera placed{ NewCameraId(), camera.name, loaded.place, loaded.fov, DefaultSettings() };
		ApplySettings(camera, placed);
		placed.belongs = camera.belongs;
		placed.map = camera.map;
		placed.own = loaded.place;
		return placed;
	}

	void SelectCamera(int number, bool show_name)
	{
		const auto old = Selected();
		if (!old)
			return;
		const int old_id = old->id;
		cameras[Map()].SelectAt(number);
		if (Selected()->id != old_id)
			ShowSelected(show_name);
	}

	std::vector<Command> CameraCommands()
	{
		return {
			{ "bxt_camera_place", PlaceCommand },
			{ "bxt_camera_set", SetCommand },
			{ "bxt_camera_remove", RemoveCommand },
			{ "bxt_camera_add", AddCommand },
			{ "bxt_camera_select", SelectCommand },
			{ "bxt_camera_next", NextCommand },
			{ "bxt_camera_previous", PreviousCommand },
			{ "bxt_camera_auto_copy", auto_switch::CopyCommand },
			{ "bxt_camera_auto_moment", auto_switch::MomentCommand },
			{ "bxt_camera_auto_moment_remove", auto_switch::RemoveMomentCommand },
			{ "bxt_camera_lock", LockCommand },
			{ "bxt_camera_rename", RenameCommand },
			{ "bxt_camera_list", ListCommand },
			{ "bxt_camera_follow", FollowCommand },
			{ "bxt_camera_speed_up", SpeedUpCommand },
			{ "bxt_camera_speed_down", SpeedDownCommand },
			{ "bxt_camera_switch", SwitchCommand },
			{ "bxt_camera_zoom_in", ZoomInCommand },
			{ "bxt_camera_zoom_out", ZoomOutCommand },
			{ "bxt_camera_control", ControlCommand },
			{ "bxt_camera_freecam", freecam::Command },
			{ "bxt_camera_orbit", OrbitCommand },
		};
	}
}
