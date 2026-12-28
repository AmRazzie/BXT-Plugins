// The files with saved setups. Each save has all cameras for a map, a demo or a folder with demos.
#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "saved.hpp"

namespace camera
{
	// What a save is for.
	struct SavePlace
	{
		Belongs belongs;
		std::string map; // Only if it belongs to a map.

		bool operator==(const SavePlace& other) const;
		bool operator!=(const SavePlace& other) const { return !(*this == other); }
	};

	struct Save
	{
		SavePlace place;
		std::string name;
		std::vector<SavedCamera> cameras;
		// By itself, when the map or demo starts. Only one with a name does that in each place.
		bool loads = true;
		// The plugin saves changes to this one. If it loads by itself, that comes before all others.
		bool Automatic() const;
		std::string from = {}; // For the automatic one: the save that was changed, or an empty text.
		std::filesystem::path file = {};
		std::filesystem::file_time_type time = {};
	};

	// saves/maps/<map>, saves/demos/<demo> and saves/folders/<folder>. The files can also be copied and edited.
	class Saves
	{
	public:
		static constexpr char AUTOMATIC[] = "Autosave";
		// Where the file of a demo is or should be.
		using DemoFile = std::function<std::filesystem::path(const std::string& demo)>;

		Saves(std::filesystem::path folder, DemoFile demo_file);

		const std::filesystem::path& Folder() const { return folder; }
		// Whether a file can have this name.
		static bool ValidName(const std::string& name);

		// By their places and names, with the automatic one first.
		std::vector<Save> All() const;
		std::vector<Save> In(const SavePlace& place) const;
		std::optional<Save> Find(const SavePlace& place, const std::string& name) const;
		// The one that loads by itself.
		std::optional<Save> ForStart(const SavePlace& place) const;

		// These return false if a file couldn't be written.
		// Replaces the one with the same name. If it loads by itself, the others with a name don't do that anymore.
		bool Write(const Save& save) const;
		bool SetLoads(const Save& save, bool loads) const;
		// The new name has to be free.
		bool Rename(const Save& save, const std::string& name) const;
		// After the demo itself got another name.
		bool MoveDemo(const std::string& old_demo, const std::string& new_demo) const;

		std::filesystem::path FolderOf(const SavePlace& place) const;
		// Where the copy of a demo is, next to its saves.
		std::filesystem::path DemoCopy(const std::string& demo) const;
		bool DemoFound(const std::string& demo) const;
		// If the demo is in a folder and there's no copy yet.
		bool CopyDemo(const std::string& demo) const;
		// The other way around, if the demo is gone.
		bool PutDemoBack(const std::string& demo) const;

		// The cameras from versions before 2.52, if there are no saves yet. The file stays as it is.
		bool TakeOver(const SavedCameras& old) const;

	private:
		std::filesystem::path DemoFolder(const std::string& demo) const;
		bool WriteFile(const Save& save, const std::filesystem::path& file, bool keep_time) const;

		const std::filesystem::path folder;
		const DemoFile demo_file;
	};
}
