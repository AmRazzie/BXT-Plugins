// Playing and recording demos in the game.
#pragma once

#include "menu.hpp"
#include "plugin.hpp"

namespace camera
{
	namespace demo
	{
		// Of the demo that plays, also when it was started with playdemo.
		extern std::string name;
		void Play(const std::string& demo);
		bool HasClock();
		bool Paused();
		bool AtEnd(); // It's paused there, because the menu is open.
		bool Moving(); // To another place in the demo.
		float Seconds(); // How far to go back or forward.
		// In every new level.
		void NewLevel();

		// Where the demo is, or a length of 0 if that isn't known.
		Timeline GetTimeline();

		void BXT_CALL PauseCommand(bxt_plugin*, int, const char* const*, void*);
		void BXT_CALL ForwardCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL BackCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL GotoCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		std::vector<Function> PlaybackFunctions();
		void ResetPlayback();

		// The one that the game runs from, such as valve.
		std::filesystem::path GameFolder();
		// The folder in there for demos that the plugin records.
		constexpr char FOLDER[] = "demos";
		bool Recording();
		void BXT_CALL RecordCommand(bxt_plugin*, int argc, const char* const* argv, void*);

		// The sounds of the whole level, for bxt_camera_demo_everything.
		void WriteSound(const SoundStart& sound);
		void UpdateRecording();
		// Before the entities of a new map start their sounds.
		void NewMap();
		extern void (__cdecl* original_ReadBuffer)(int, unsigned char*);
		void __cdecl Demo_ReadBuffer(int size, unsigned char* buffer);

		std::vector<Command> Commands();
	}
}
