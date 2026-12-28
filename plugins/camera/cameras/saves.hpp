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

	// saves/maps/<map>/<name>.txt for maps. A save for a demo or a folder of demos is a folder of its own, with the
	// name of the save: saves/demos/<name>/cameras.txt with a copy of the demo, and saves/folders/<name>/all cameras.txt
	// with maps/<map>.txt next to it, which has the same cameras of one map. A change in one of the two goes into
	// the other one. The "for" line in a file says what it's for. All files can also be copied and edited.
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

		// Whether a save for something else has the folder with this name.
		bool Taken(const SavePlace& place, const std::string& name) const;

		// These return false if a file couldn't be written.
		// Replaces the one with the same name. If it loads by itself, the others with a name don't do that anymore.
		bool Write(const Save& save) const;
		bool SetLoads(const Save& save, bool loads) const;
		// The name that a new save for this demo or folder gets if the player doesn't choose one.
		std::string DefaultName(const SavePlace& place) const;
		// The new name has to be free.
		bool Rename(const Save& save, const std::string& name) const;
		// After the demo itself got another name.
		bool MoveDemo(const std::string& old_demo, const std::string& new_demo) const;

		// For a demo or folder with several saves, this is the one with the automatic save.
		std::filesystem::path FolderOf(const SavePlace& place) const;
		// Where the copy of a demo is, next to its saves.
		std::filesystem::path DemoCopy(const std::string& demo) const;
		bool DemoFound(const std::string& demo) const;
		// Into the folder of this save, if the demo is in a folder and there's no copy yet.
		bool CopyDemo(const std::string& demo, const std::string& name) const;
		// The other way around, if the demo is gone.
		bool PutDemoBack(const std::string& demo) const;

		// The cameras from versions before 2.52, if there are no saves yet. The file stays as it is.
		bool TakeOver(const SavedCameras& old) const;
		// Copies the saves of demos and folders from version 2.52 to where they are now. The old files stay.
		bool Upgrade() const;

	private:
		std::filesystem::path Base(Belongs::To to) const;
		// The folders with saves for this demo or folder.
		std::vector<std::filesystem::path> FoldersFor(const SavePlace& place) const;
		void ReadSaves(std::vector<Save>& all, const std::filesystem::path& inside, const SavePlace& place) const;
		// Whichever is newer wins, the file of a map or the one with all cameras.
		void Sync(const std::filesystem::path& inside, const SavePlace& place) const;
		bool WriteMaps(const Save& save) const;
		bool WriteFile(const Save& save, const std::filesystem::path& file, bool keep_time) const;

		const std::filesystem::path folder;
		const DemoFile demo_file;
	};
}
