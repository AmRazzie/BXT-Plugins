// The presets for new cameras. The file with them has its name from when they were called kinds of cameras.

#include "scene.hpp"

#include "game_menu.hpp"

namespace camera
{
	namespace
	{
		std::unique_ptr<SavedCameras> saved_kinds;
		// In the file. The mouse turns such a camera right away.
		const char TURN[] = "turn";
		const char FREE_CAMERA[] = "Free camera";

		std::string Does(const SavedCamera& camera)
		{
			const auto mode = camera.follow ? camera.follow->mode : Follow::Mode::OFF;
			const auto what = camera.follow ? camera.follow->what : Follow::What::ONE;
			if (mode != Follow::Mode::OFF && what != Follow::What::ONE)
				return std::string(mode == Follow::Mode::BEHIND ? "Follows behind " : "Stands and looks at ") + (what == Follow::What::AIMED ? "what you aim at" : "what you shoot or throw");
			return mode == Follow::Mode::BEHIND ? "Follows behind you" : mode == Follow::Mode::LOOK ? "Stands and looks at you" : "Stands where you are";
		}

		Kind Standard(const std::string& name, Follow::Mode mode, Follow::What what = Follow::What::ONE)
		{
			Kind kind = { name, "", {}, false };
			kind.camera.name = name;
			kind.camera.follow = Follow{ mode, what };
			if (mode == Follow::Mode::BEHIND && what == Follow::What::ONE)
				kind.camera.settings[TURN] = 1;
			// They are small and fast, and can be behind something right away.
			if (what == Follow::What::PROJECTILES)
				kind.camera.settings = { { "distance", 80 }, { "height", 15 }, { "smooth", 0.1 }, { "wait", 0 }, { "stop", FollowSettings::KEEP } };
			kind.text = Does(kind.camera);
			return kind;
		}

		const Kind* FindKind(const std::vector<Kind>& kinds, const std::string& name)
		{
			for (const auto& kind : kinds)
				if (SameName(kind.name, name))
					return &kind;
			return nullptr;
		}

		void PrintKinds(const std::vector<Kind>& kinds)
		{
			std::string text = "Camera presets:";
			for (const auto& kind : kinds)
				text += "\n" + kind.name + ": " + kind.text;
			Print(text);
		}

		std::string NotWritten()
		{
			return "This file couldn't be written: " + saved_kinds->Path().u8string();
		}
	}

	void OpenKinds()
	{
		saved_kinds = std::make_unique<SavedCameras>(plugin_folder / "kinds.txt",
			"// Camera presets saved with bxt_camera_save_preset. The numbers after the name are zeros, the field of view and the settings.");
	}

	std::vector<Kind> Kinds()
	{
		std::vector<Kind> kinds = {
			Standard("Third person", Follow::Mode::BEHIND),
			Standard(FREE_CAMERA, Follow::Mode::OFF),
			Standard("Free camera that follows", Follow::Mode::LOOK),
			Standard("Follow an entity", Follow::Mode::BEHIND, Follow::What::AIMED),
			Standard("Watch an entity", Follow::Mode::LOOK, Follow::What::AIMED),
			Standard("Follow your projectiles", Follow::Mode::BEHIND, Follow::What::PROJECTILES),
		};
		for (const auto& camera : saved_kinds->All())
			if (!FindKind(kinds, camera.name))
				kinds.push_back({ camera.name, "Yours: " + Does(camera), camera, true });
		return kinds;
	}

	namespace
	{
		void Add(const Kind& kind, bool stays)
		{
			const auto map = LoadedMap();
			if (map.empty())
				return;
			// If the player flies a camera, it can go on, and the new one stays there.
			const bool flies = stays && control::enabled;
			const auto old = Selected();
			const int old_id = flies && old ? old->id : 0;
			// What the player sees now, before the view is the one of the new camera.
			const bool aims = kind.camera.follow && kind.camera.follow->what == Follow::What::AIMED;
			// With the menu, the pointer is easier for choosing the right one.
			const bool picks = aims && !flies && MenuOpen();
			const int aimed = !aims || picks ? 0 : FindAimed(old ? Aim(*old) : freecam::camera ? freecam::camera->place : player_view);
			auto free_name = kind.name;
			for (int number = 2; cameras[map].HasName(free_name); ++number)
				free_name = kind.name + ' ' + std::to_string(number);
			const auto placed = AddHere(free_name);
			if (!placed)
				return;
			ApplySettings(kind.camera, *placed);
			if (const auto fov = static_cast<float>(kind.camera.values[5]))
				placed->fov = std::min(std::max(fov, MIN_FOV), MAX_FOV);
			ShowSettings();
			api->cvar_set(plugin, cvars.last_preset, kind.name.c_str());

			std::string text = "Added the camera \"" + placed->name + "\".";
			Target target;
			if (aimed && game->FindTarget(aimed, target)) {
				Follow follow{ kind.camera.follow->mode };
				follow.entity = aimed;
				follow.model = target.model;
				placed->SetFollow(follow);
				text += " It " + FollowText(follow) + ".";
			} else if (picks) {
				text += " " + pick::Start(*placed, kind.camera.follow->mode);
			} else if (aims && flies) {
				text += " It follows nothing, because there was nothing where you were looking.";
			} else if (aims) {
				text += " " + WaitForAim(*placed, kind.camera.follow->mode);
			}
			const auto turn = kind.camera.settings.find(TURN);
			if (!flies && turn != kind.camera.settings.end() && turn->second != 0 && placed->follow.mode == Follow::Mode::BEHIND && control::original) {
				// The mouse can't do both.
				control::Stop();
				placed->orbit.on = true;
				orbit_at = Now();
				control::mouse = control::Mouse::UNKNOWN;
				text += " Your mouse turns it while the menu is closed.";
			}
			Print(text);
			if (!Enabled(cvars.show))
				Print("Its view is hidden, bxt_camera 1 shows it.");
			TellMissing();
			if (!old_id)
				return;
			auto& list = cameras[map];
			for (size_t i = 0; i < list.All().size(); ++i)
				if (list.At(i).id == old_id)
					list.SelectAt(i);
			UpdateSettings();
		}
	}

	void BXT_CALL AddKindCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto name = JoinName(argc, argv);
		const auto kinds = Kinds();
		if (const auto kind = FindKind(kinds, name)) {
			Add(*kind, false);
			return;
		}
		Print(name.empty() ? "Usage: bxt_camera_add_preset <preset>" : "There's no camera preset with the name \"" + name + "\".");
		PrintKinds(kinds);
	}

	void BXT_CALL PlaceLastCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const auto kinds = Kinds();
		const auto last = FindKind(kinds, Text(cvars.last_preset));
		// It can also be removed since then.
		Add(last ? *last : *FindKind(kinds, FREE_CAMERA), true);
	}

	void BXT_CALL SaveKindCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto name = JoinName(argc, argv);
		if (!SavedCameras::ValidName(name)) {
			Print("Usage: bxt_camera_save_preset <name>");
			return;
		}
		const auto placed = FindCamera();
		if (!placed)
			return;
		const auto kinds = Kinds();
		const auto same = FindKind(kinds, name);
		if (same && !same->own) {
			Print("The preset \"" + same->name + "\" is always the same. Choose another name.");
			return;
		}
		auto here = *placed;
		here.moments.clear();
		here.path = {};
		auto camera = ToSaved(name, here);
		// Without what only makes sense for this one.
		camera.map.clear();
		camera.belongs = {};
		std::fill(camera.values, camera.values + 5, 0.0);
		camera.settings.erase("locked");
		if (camera.follow && camera.follow->entity)
			camera.follow = Follow{ camera.follow->mode, Follow::What::AIMED };
		if (placed->orbit.on)
			camera.settings[TURN] = 1;
		Print(saved_kinds->Save({ camera }) ? "Saved the camera preset \"" + name + "\"." : NotWritten());
	}

	void BXT_CALL RemoveKindCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto name = JoinName(argc, argv);
		const auto kinds = Kinds();
		const auto kind = FindKind(kinds, name);
		if (!kind || !kind->own) {
			Print(name.empty() ? "Usage: bxt_camera_remove_preset <preset>" : kind ? "This preset is always there."
				: "There's no camera preset with the name \"" + name + "\".");
			return;
		}
		Print(saved_kinds->Save({}, { kind->camera.Key() }) ? "Removed the camera preset \"" + kind->name + "\"." : NotWritten());
	}

	std::vector<Command> KindCommands()
	{
		return {
			{ "bxt_camera_add_preset", AddKindCommand },
			{ "bxt_camera_save_preset", SaveKindCommand },
			{ "bxt_camera_remove_preset", RemoveKindCommand },
			{ "bxt_camera_place_last", PlaceLastCommand },
			// Their names before version 2.54, for binds that have them.
			{ "bxt_camera_add_kind", AddKindCommand },
			{ "bxt_camera_save_kind", SaveKindCommand },
			{ "bxt_camera_remove_kind", RemoveKindCommand },
		};
	}
}
