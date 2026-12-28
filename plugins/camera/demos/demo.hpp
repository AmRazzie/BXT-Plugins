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
		// Plays them one after the other. The folder is only for showing it.
		void PlayAll(const std::vector<std::string>& demos, const std::string& folder);
		// What plays now, with a count of 0 if there's nothing.
		struct FolderState
		{
			std::string folder;
			size_t at = 0, count = 0;
		};
		FolderState PlayingFolder();
		void StopFolder(); // The demo that plays now continues.
		bool HasClock();
		bool Paused();
		bool AtEnd(); // It's paused there, because a menu with the demos is there.
		bool Moving(); // To another place in the demo.
		float Seconds(); // How far to go back or forward.
		constexpr float LEAST_SPEED = 0.1f, MOST_SPEED = 8;
		float Speed(); // How fast demos play, with 1 as normal.
		const std::vector<float>& Speeds(); // What the buttons and their dropdown menu have.
		// In every new level.
		void NewLevel();

		// Where the demo is, or a length of 0 if that isn't known.
		Timeline GetTimeline();

		void BXT_CALL PauseCommand(bxt_plugin*, int, const char* const*, void*);
		void BXT_CALL ForwardCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL BackCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL SlowerCommand(bxt_plugin*, int, const char* const*, void*);
		void BXT_CALL FasterCommand(bxt_plugin*, int, const char* const*, void*);
		void BXT_CALL GotoCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL FolderCommand(bxt_plugin*, int argc, const char* const* argv, void*);
		void BXT_CALL NextCommand(bxt_plugin*, int, const char* const*, void*);
		void BXT_CALL PreviousCommand(bxt_plugin*, int, const char* const*, void*);
		std::vector<Function> PlaybackFunctions();
		void ResetPlayback();

		// The one that the game runs from, such as valve.
		std::filesystem::path GameFolder();
		// The folder in there for demos that the plugin records.
		constexpr char FOLDER[] = "demos";
		bool Recording();
		void BXT_CALL RecordCommand(bxt_plugin*, int argc, const char* const* argv, void*);

		// The ones that play now, at once if that's possible.
		void StopSounds();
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
