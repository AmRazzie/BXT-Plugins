// The tab for saves in the menu.

#include "pages.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <map>
#include <optional>
#include <set>

#include "demos.hpp"
#include "files.hpp"
#include "scene.hpp"
#include "setups.hpp"

namespace camera
{
	namespace
	{
		using To = Belongs::To;

		std::vector<Save> all;
		std::string selected; // Its file.

		// A row of the tree.
		struct Line
		{
			std::string text;
			std::string folder; // Not for saves.
			int save = -1;
		};
		std::vector<Line> lines;
		std::map<std::string, bool> opened; // The folders that the player opened or closed.

		bool IsUsed(const Save& save)
		{
			return save.place == UsedPlace() && SameName(save.name, UsedSave());
		}

		bool IsPossible(const SavePlace& place)
		{
			const auto places = PossiblePlaces();
			return std::find(places.begin(), places.end(), place) != places.end();
		}

		// Without what kind of place it is.
		std::string ShortText(const SavePlace& place)
		{
			if (place.belongs.to == To::MAP)
				return place.map;
			return place.belongs.owner.empty() ? "All demos" : place.belongs.owner;
		}

		void MakeLines()
		{
			lines.clear();
			const char* const kinds[] = { "Maps", "Demos", "Demo folders" };
			const auto add_folder = [&](const std::string& indent, const std::string& text, const std::string& folder, bool open) {
				const auto found = opened.find(folder);
				if (found != opened.end())
					open = found->second;
				lines.push_back({ indent + (open ? "- " : "+ ") + text, folder });
				return open;
			};
			for (const auto kind : { To::MAP, To::DEMO, To::FOLDER }) {
				bool first = true, kind_open = false;
				// The places that can be used now come first.
				for (const bool possible : { true, false })
					for (size_t i = 0; i < all.size();) {
						const auto& place = all[i].place;
						size_t end = i;
						while (end < all.size() && all[end].place == place)
							++end;
						const size_t start = i;
						i = end;
						if (place.belongs.to != kind || IsPossible(place) != possible)
							continue;
						const std::string name = kinds[static_cast<int>(kind)];
						if (std::exchange(first, false))
							kind_open = add_folder("", name, name, true);
						if (!kind_open)
							continue;
						const bool has_selected = std::any_of(all.begin() + start, all.begin() + end, [](const Save& save) { return save.file.u8string() == selected; });
						if (!add_folder("    ", ShortText(place), name + "/" + ShortText(place), possible || has_selected))
							continue;
						for (size_t save = start; save < end; ++save)
							lines.push_back({ "        " + all[save].name + (!IsUsed(all[save]) ? "" : SetupChanged() ? " (changed)" : " (now)"), "", static_cast<int>(save) });
					}
			}
		}

		const Save* SelectedSave()
		{
			const auto found = std::find_if(all.begin(), all.end(), [](const Save& save) { return save.file.u8string() == selected; });
			return found == all.end() ? nullptr : &*found;
		}

		void Select(const std::optional<Save>& save)
		{
			if (save)
				selected = save->file.u8string();
		}

		// The menu asks in every frame.
		void Read()
		{
			constexpr double SECONDS = 2;
			static double read_at = -100;
			static int version = -1;
			const auto old = UsedSave();
			static std::string last_used;
			if (std::abs(Now() - read_at) >= SECONDS || version != SavesVersion()) {
				read_at = Now();
				version = SavesVersion();
				all = saves->All();
			}
			// What is used now, when the tab is opened for the first time or something else gets used.
			const auto used = std::find_if(all.begin(), all.end(), IsUsed);
			const auto used_file = used == all.end() ? "" : used->file.u8string();
			if ((std::exchange(last_used, used_file) != used_file && !used_file.empty()) || !SelectedSave())
				selected = !used_file.empty() ? used_file : "";
			if (selected.empty()) {
				const auto possible = std::find_if(all.begin(), all.end(), [](const Save& save) { return IsPossible(save.place); });
				if (possible != all.end())
					selected = possible->file.u8string();
				else if (!all.empty())
					selected = all.front().file.u8string();
			}
			MakeLines();
		}

		std::string Counts(const Save& save)
		{
			const auto count = [](size_t number, const std::string& what) { return std::to_string(number) + " " + what + (number == 1 ? "" : "s"); };
			size_t paths = 0;
			std::set<std::string> maps;
			for (const auto& camera : save.cameras) {
				paths += camera.path.has_value();
				maps.insert(camera.map);
			}
			return count(save.cameras.size(), "camera") + (paths ? ", " + count(paths, "campath") : "")
				+ (maps.size() > 1 ? ", " + count(maps.size(), "map") : "");
		}

		std::string TimeOf(const Save& save)
		{
			DemoFile file;
			file.time = save.time;
			const auto time = file.Time();
			const auto local = std::localtime(&time);
			char text[16] = "";
			if (local)
				std::snprintf(text, sizeof(text), " %02d:%02d", local->tm_hour, local->tm_min);
			return DayText(time, std::time(nullptr)) + text;
		}

		class Part : public MenuPart
		{
		public:
			std::vector<Row> Main() override
			{
				Read();
				const auto save = SelectedSave();
				if (!save)
					return {};
				std::vector<Row> rows;
				const auto info = [&](const std::string& name, const std::string& text, const std::string& help) {
					rows.push_back(With({ name, nullptr, 0, 0, 1, { text }, 0, [](int) { return std::string(); } }, help));
					rows.back().info = true;
				};
				const auto& place = save->place;
				auto text = PlaceText(place);
				text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
				info("For", text, place.belongs.to == To::MAP ? "It's for this map, in the game and in demos that have no save of their own."
					: place.belongs.to == To::DEMO ? "It's for all maps of this demo. It comes before the ones for its folder and for maps."
					: "It's for all demos and maps in this folder. While the whole folder plays, it comes before the saves of single demos.");
				rows.push_back(With({ "Load automatically", nullptr, 0, 0, 1, { "No", "Yes" }, save->loads, [save = *save](int value) {
					const bool ok = saves->SetLoads(save, value != 0);
					all.clear();
					all = saves->All();
					return std::string(ok ? "" : "The file couldn't be changed.");
				} }, save->Automatic() ? "Yes means that you have changes that aren't in a save of yours. Then they are back the next time."
					: "Yes means it's there as soon as its map or demo starts. Only one save for each of these does that."));
				info("Has", Counts(*save), "Cameras are saved with all of their settings and with their campaths.");
				info("Saved", TimeOf(*save), "When you saved it the last time.");
				if (save->Automatic())
					info("Changed from", save->from.empty() ? "No save" : save->from, "Your changes are kept here. Your own saves only change with \"Save over it\".");
				if (place.belongs.to == To::DEMO) {
					std::error_code error;
					const auto demo = place.belongs.owner;
					if (std::filesystem::exists(saves->DemoCopy(demo), error)) {
						if (saves->DemoFound(demo))
							info("Copy of the demo", "Next to the save", "The demo is in a folder with others, so it was copied when you saved this. The first one is still where it was.");
						else
							rows.push_back(With({ "The demo is gone", nullptr, 0, 0, 1, { "Put it back" }, 0, [demo](int) {
								const bool ok = saves->PutDemoBack(demo);
								if (ok)
									ReadDemos();
								return ok ? "The demo \"" + demo + "\" is back." : "The demo couldn't be copied.";
							} }, "There's still the copy next to this save. This copies it to where it was."));
					}
				}
				return rows;
			}

			std::vector<Row> Options() override { return {}; }

			bool Enabled(MenuAction action) override
			{
				const auto save = SelectedSave();
				switch (action) {
				case MenuAction::SAVE_NEW: return Selected() || !unused_cameras.empty();
				case MenuAction::SAVES_FOLDER: return true;
				case MenuAction::SAVE_OVER: return save && !save->Automatic() && IsPossible(save->place);
				case MenuAction::RENAME_SAVE: return save && !save->Automatic();
				default: return save != nullptr;
				}
			}

			std::string Text(MenuAction) override { return ""; }

			std::string Run(MenuAction action) override
			{
				if (action == MenuAction::SAVES_FOLDER) {
					std::error_code error;
					const auto save = SelectedSave();
					const auto folder = save ? save->file.parent_path() : saves->Folder();
					std::filesystem::create_directories(folder, error);
					return OpenFolder(folder);
				}
				if (!SelectedSave())
					return "";
				const auto save = *SelectedSave();
				const auto quoted = "\"" + save.name + "\"";
				switch (action) {
				case MenuAction::LOAD_SAVE: {
					// Without the automatic one, what the player changed in it before would be gone.
					const auto wrong = LoadSetup(save);
					return wrong.empty() ? "Loaded " + quoted + "." : wrong;
				}
				case MenuAction::SAVE_OVER: {
					// It's what they changed, unless it's another one.
					if (!IsUsed(save) && !Sure("save over " + save.file.u8string()))
						return "Click again to replace " + quoted + " with the cameras that are here now.";
					const auto wrong = SaveSetup(save.place, save.name, true);
					return wrong.empty() ? "Saved " + quoted + "." : wrong;
				}
				case MenuAction::DELETE_SAVE: {
					if (!Sure("delete save " + save.file.u8string()))
						return "Click again to delete " + quoted + ".";
					const auto wrong = DeleteSave(save);
					return wrong.empty() ? "Deleted " + quoted + "." : wrong;
				}
				default: return "";
				}
			}
		};
	}

	MenuPart& SavesPart()
	{
		static Part part;
		return part;
	}

	std::vector<std::string> SaveNames()
	{
		Read();
		std::vector<std::string> names;
		for (const auto& line : lines)
			names.push_back(line.text);
		return names;
	}

	int SelectedSaveName()
	{
		for (size_t i = 0; i < lines.size(); ++i)
			if (lines[i].save >= 0 && all[lines[i].save].file.u8string() == selected)
				return static_cast<int>(i);
		return -1;
	}

	void ClickSave(int name)
	{
		if (name < 0 || name >= static_cast<int>(lines.size()))
			return;
		const auto line = lines[name];
		if (line.save >= 0)
			selected = all[line.save].file.u8string();
		else
			opened[line.folder] = line.text.find("+ ") == line.text.find_first_not_of(' ');
		MakeLines();
	}

	void MoveSave(int direction)
	{
		int row = SelectedSaveName();
		do {
			row += direction;
			if (row < 0 || row >= static_cast<int>(lines.size()))
				return;
		} while (lines[row].save < 0);
		ClickSave(row);
	}

	std::string NameOfSave()
	{
		const auto save = SelectedSave();
		return save ? save->name : "";
	}

	std::vector<std::string> SaveChoices()
	{
		std::vector<std::string> choices;
		for (const auto& place : PossiblePlaces()) {
			const auto& owner = place.belongs.owner;
			choices.push_back(place.belongs.to == To::DEMO ? "This demo: " + owner.substr(owner.rfind('/') + 1)
				: place.belongs.to == To::FOLDER ? owner.empty() ? "All demos" : "The whole folder: " + owner : "The map: " + place.map);
		}
		return choices;
	}

	std::string DefaultSaveName(int choice)
	{
		const auto places = PossiblePlaces();
		if (choice < 0 || choice >= static_cast<int>(places.size()) || places[choice].belongs.to == To::MAP)
			return "";
		return saves->DefaultName(places[choice]);
	}

	std::string SaveNew(int choice, const std::string& name)
	{
		const auto places = PossiblePlaces();
		if (choice < 0 || choice >= static_cast<int>(places.size()))
			return "Another map or demo started. Save it again.";
		const auto wrong = SaveSetup(places[choice], name, false);
		if (wrong.empty())
			Select(saves->Find(places[choice], name));
		return wrong;
	}

	std::string RenameSelectedSave(const std::string& name)
	{
		if (!SelectedSave())
			return "This save isn't there anymore.";
		const auto save = *SelectedSave();
		const auto wrong = RenameSave(save, name);
		if (wrong.empty())
			Select(saves->Find(save.place, name));
		return wrong;
	}
}
