#pragma once

// Writes a report when the game crashes, and says which plugin or program did it. Only works on Windows.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace debugger
{
	// Everything here has a fixed size, because after a crash it's not safe to allocate memory.
	struct CrashInfo
	{
		enum Kind { READ, WRITE, EXECUTE, STACK_OVERFLOW, DIVISION, BAD_INSTRUCTION, CPP_EXCEPTION, OTHER };
		Kind kind = OTHER;
		uint32_t code = 0;
		uintptr_t address = 0; // The memory that it tried to use.

		struct Place
		{
			enum Owner { UNKNOWN, PLUGIN, UNLOADED_PLUGIN, BXT, ENGINE, CLIENT, SERVER, OTHER_FILE };
			Owner owner = UNKNOWN;
			char name[64] = {}; // Of the plugin or the file.
			uintptr_t address = 0;
			uint32_t offset = 0; // From the start of the library.
		};
		static constexpr size_t MOST_PLACES = 24;
		Place places[MOST_PLACES]; // Where it happened, and what called it.
		size_t count = 0;
		bool deleted_weapon = false; // See IsDeletedWeapon.

		bool starting = false; // Before the first frame of the game.
		char time[32] = {};
		const char* game = ""; // Its folder and version.
		const char* about = ""; // The plugins.
		const char* lines = ""; // The last lines of the console.
		const char* commands = "bxt_plugins_"; // How the commands of the plugin system start.
	};

	// The place that most likely has the mistake, or null. It's only a plugin if that was close to the crash.
	const CrashInfo::Place* FindCulprit(const CrashInfo& crash);
	// Reads memory that may not be there.
	using ReadMemory = bool (*)(uintptr_t address, void* out, size_t size);
	// Whether the game crashed because it deleted the weapon in the player's hands. That's a bug of the game: a weapon that
	// is picked up while it falls still waits for the ground, becomes a pickup again, and is removed as one too many.
	bool IsDeletedWeapon(const CrashInfo& crash, ReadMemory read);
	// Writes the report. Returns its length.
	size_t WriteCrash(const CrashInfo& crash, char* out, size_t size);
	// The part of a report that is for the player.
	std::string CrashSummary(const std::string& report);
	// The plugin that crashed the game while it was starting, or empty.
	std::string CrashedAtStart(const std::string& report);

	// Watches for crashes. The file is written when something looks like a crash, and deleted again by Alive() if the
	// game goes on.
	void StartWatching(const std::filesystem::path& file);
	void StopWatching();
	// Call it every frame.
	void Alive();
	// Where the game's libraries are. Version 3248 has its engine in memory that belongs to no file.
	void SetLibrary(CrashInfo::Place::Owner owner, const void* start, size_t size);
	// Remembers where a plugin was, for when the game still calls it later.
	void PluginUnloads(const std::filesystem::path& library, const std::string& name);
	void SetGame(const std::string& game);
	void SetAbout(const std::string& about);
	void SetCommands(const std::string& start);
	void AddConsoleLine(const std::string& line);
}
