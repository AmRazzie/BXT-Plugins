// The kinds of cameras that the player can add.

#include "scene.hpp"

namespace camera
{
	namespace
	{
		std::unique_ptr<SavedCameras> saved_kinds;
		// In the file. The mouse turns such a camera right away.
		const char TURN[] = "turn";

		std::string Does(const SavedCamera& camera)
		{
			const auto mode = camera.follow ? camera.follow->mode : Follow::Mode::OFF;
			return mode == Follow::Mode::BEHIND ? "Follows behind you" : mode == Follow::Mode::LOOK ? "Stands and looks at you" : "Stands where you are";
		}

		Kind Standard(const std::string& name, Follow::Mode mode)
		{
			Kind kind = { name, "", {}, false };
			kind.camera.name = name;
			kind.camera.follow = Follow{ mode };
			if (mode == Follow::Mode::BEHIND)
				kind.camera.settings[TURN] = 1;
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
			std::string text = "Kinds of cameras:";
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
			"// Kinds of cameras saved with bxt_camera_save_kind. The numbers after the name are zeros, the field of view and the settings.");
	}

	std::vector<Kind> Kinds()
	{
		std::vector<Kind> kinds = {
			Standard("Third person", Follow::Mode::BEHIND),
			Standard("Free camera", Follow::Mode::OFF),
			Standard("Free camera that follows", Follow::Mode::LOOK),
		};
		for (const auto& camera : saved_kinds->All())
			if (!FindKind(kinds, camera.name))
				kinds.push_back({ camera.name, "Yours: " + Does(camera), camera, true });
		return kinds;
	}

	void BXT_CALL AddKindCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto name = JoinName(argc, argv);
		const auto kinds = Kinds();
		const auto kind = FindKind(kinds, name);
		if (!kind) {
			Print(name.empty() ? "Usage: bxt_camera_add_kind <kind>" : "There's no kind of camera with the name \"" + name + "\".");
			PrintKinds(kinds);
			return;
		}
		const auto map = LoadedMap();
		if (map.empty())
			return;
		auto free_name = kind->name;
		for (int number = 2; cameras[map].HasName(free_name); ++number)
			free_name = kind->name + ' ' + std::to_string(number);
		const auto placed = AddHere(free_name);
		if (!placed)
			return;
		ApplySettings(kind->camera, *placed);
		if (const auto fov = static_cast<float>(kind->camera.values[5]))
			placed->fov = std::min(std::max(fov, MIN_FOV), MAX_FOV);
		ShowSettings();

		std::string text = "Added the camera \"" + placed->name + "\".";
		const auto turn = kind->camera.settings.find(TURN);
		if (turn != kind->camera.settings.end() && turn->second != 0 && placed->follow.mode == Follow::Mode::BEHIND && control::original) {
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
	}

	void BXT_CALL SaveKindCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto name = JoinName(argc, argv);
		if (!SavedCameras::ValidName(name)) {
			Print("Usage: bxt_camera_save_kind <name>");
			return;
		}
		const auto placed = FindCamera();
		if (!placed)
			return;
		const auto kinds = Kinds();
		const auto same = FindKind(kinds, name);
		if (same && !same->own) {
			Print("The kind \"" + same->name + "\" is always the same. Choose another name.");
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
			camera.follow = Follow{ camera.follow->mode };
		if (placed->orbit.on)
			camera.settings[TURN] = 1;
		Print(saved_kinds->Save({ camera }) ? "Saved the kind of camera \"" + name + "\"." : NotWritten());
	}

	void BXT_CALL RemoveKindCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		const auto name = JoinName(argc, argv);
		const auto kinds = Kinds();
		const auto kind = FindKind(kinds, name);
		if (!kind || !kind->own) {
			Print(name.empty() ? "Usage: bxt_camera_remove_kind <kind>" : kind ? "This kind is always there."
				: "There's no kind of camera with the name \"" + name + "\".");
			return;
		}
		Print(saved_kinds->Save({}, { kind->camera.Key() }) ? "Removed the kind of camera \"" + kind->name + "\"." : NotWritten());
	}

	std::vector<Command> KindCommands()
	{
		return {
			{ "bxt_camera_add_kind", AddKindCommand },
			{ "bxt_camera_save_kind", SaveKindCommand },
			{ "bxt_camera_remove_kind", RemoveKindCommand },
		};
	}
}
