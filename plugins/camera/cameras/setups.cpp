#include "setups.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <utility>

#include "demo.hpp"
#include "files.hpp"
#include "scene.hpp"

namespace camera
{
	std::unique_ptr<Saves> saves;
	std::vector<PlacedCamera> unused_cameras;

	namespace
	{
		using To = Belongs::To;

		// The cameras for a map, a demo or a folder, compared with the files.
		struct Setup
		{
			std::string name; // The save that they are from.
			// See TextOf(). Both are empty for no cameras.
			std::string saved, written; // What is in that save, and what is in one of the files.
			std::string last; // A moment ago.
			bool automatic = false; // The changes are in the automatic save.
		};

		struct DemoSetup
		{
			Belongs belongs;
			Setup setup;
			std::vector<PlacedCamera> cameras; // While it isn't used.
		};

		std::map<std::string, Setup> map_setups; // For the maps where the player was.
		std::map<std::string, CameraList> map_cameras; // While the setup of a demo is used.
		std::vector<DemoSetup> demo_setups;
		int used = -1; // One of these, or -1 for the ones of the map.

		std::string last_demo, last_map, last_folder;
		int last_selected = 0; // In a demo.
		double checked_at = 0;
		int version = 0;

		// Where the player was in each demo, and what they chose for it. Both have small letters.
		std::vector<std::pair<std::string, std::string>> visited;
		std::map<std::string, SavePlace> chosen;

		std::string Lower(std::string text)
		{
			for (auto& letter : text)
				letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
			return text;
		}

		bool FollowsPlayer(const SavedCamera& camera)
		{
			return camera.follow && camera.follow->mode == Follow::Mode::BEHIND && camera.follow->entity == 0;
		}

		Setup& Used()
		{
			return used < 0 ? map_setups[last_map] : demo_setups[used].setup;
		}

		std::vector<SavedCamera> FromList(const std::string& map)
		{
			std::vector<SavedCamera> all;
			const auto list = cameras.find(map);
			if (list == cameras.end())
				return all;
			for (const auto& camera : list->second.All()) {
				all.push_back(ToSaved(camera.name, camera));
				// The game can already be on another one.
				if (!camera.away || !camera.Travels())
					all.back().map = map;
			}
			return all;
		}

		// All cameras of the used setup.
		std::vector<SavedCamera> Content()
		{
			auto all = FromList(last_map);
			if (used >= 0)
				for (const auto& camera : unused_cameras)
					all.push_back(ToSaved(camera.name, camera, false));
			return all;
		}

		// For finding out if the player changed something. A camera that follows or has a path moves by itself.
		std::string TextOf(std::vector<SavedCamera> all)
		{
			std::vector<std::string> lines;
			for (auto& camera : all) {
				const bool behind = camera.follow && camera.follow->mode == Follow::Mode::BEHIND;
				const bool looks = camera.follow && camera.follow->mode == Follow::Mode::LOOK;
				constexpr int PLACE = 3, ANGLES = 5;
				std::fill(camera.values + (behind || camera.path ? 0 : looks ? PLACE : ANGLES), camera.values + ANGLES, 0.0);
				camera.belongs = {};
				lines.push_back(CameraLine(camera));
			}
			// The order changes with the maps of a demo.
			std::sort(lines.begin(), lines.end());
			std::string text;
			for (const auto& line : lines)
				text += line + "\n";
			return text;
		}

		std::string NotWritten()
		{
			return "This folder couldn't be changed: " + saves->Folder().u8string();
		}

		void KeepChanges(bool now)
		{
			if (used < 0 && last_map.empty())
				return;
			const auto content = Content();
			const auto text = TextOf(content);
			auto& setup = Used();
			if (text == setup.written)
				return;
			// Not while the player still changes something.
			if (!now && std::exchange(setup.last, text) != text)
				return;
			setup.written = text;
			++version;
			bool ok;
			if (text == setup.saved) {
				Save automatic{ UsedPlace(), Saves::AUTOMATIC };
				ok = saves->SetLoads(automatic, false);
				setup.automatic = false;
			} else {
				Save automatic{ UsedPlace(), Saves::AUTOMATIC, content };
				automatic.from = setup.name;
				ok = saves->Write(automatic);
				setup.automatic = true;
			}
			static bool told = false;
			if (!ok && !std::exchange(told, true))
				Print("Your cameras aren't saved automatically. " + NotWritten());
		}

		void PutAway(PlacedCamera camera, const std::string& map)
		{
			if (!camera.away || !camera.Travels()) {
				camera.map = map;
				camera.own = camera.OwnPlace();
			}
			camera.Restart();
			unused_cameras.push_back(std::move(camera));
		}

		void SelectBest(CameraList& list)
		{
			const auto& all = list.All();
			const auto best = std::find_if(all.begin(), all.end(), [](const PlacedCamera& camera) { return camera.id == last_selected; });
			if (best != all.end())
				list.SelectAt(best - all.begin());
		}

		// Gives the map the cameras of a demo that are there, and takes the others away.
		void GiveToMap(const std::string& map)
		{
			for (auto& list : cameras)
				for (auto& camera : list.second.Take([&](const PlacedCamera&) { return list.first != map; }))
					PutAway(std::move(camera), list.first);
			std::vector<PlacedCamera> rest;
			bool any = false;
			for (auto& camera : unused_cameras) {
				camera.away = !SameName(camera.map, map);
				if (map.empty() || (camera.away && !camera.Travels())) {
					rest.push_back(std::move(camera));
					continue;
				}
				camera.place = camera.own;
				cameras[map].Insert(camera);
				any = true;
			}
			unused_cameras = std::move(rest);
			if (any)
				SelectBest(cameras[map]);
		}

		// Replaces the cameras of the used setup.
		void Put(const std::vector<SavedCamera>& content)
		{
			const auto old = Selected();
			const auto selected = old ? old->name : "";
			control::Stop();
			std::vector<PlacedCamera> all;
			for (const auto& camera : content)
				all.push_back(FromFile(camera));
			auto& list = cameras[last_map];
			list = {};
			if (used < 0) {
				for (const auto& camera : all)
					list.Insert(camera);
			} else {
				unused_cameras = std::move(all);
				GiveToMap(last_map);
			}
			for (size_t i = 0; i < list.All().size(); ++i)
				if (!selected.empty() && SameName(list.All()[i].name, selected)) {
					list.SelectAt(i);
					break;
				}
			// The variables can have less digits than the file.
			ShowSettings();
			UpdateSettings();
			follower.Reset();
			glide.Stop();
			selected_at = Now();
		}

		void LoadHere(const Save& save)
		{
			Put(save.cameras);
			auto& setup = Used();
			setup.last = setup.written = setup.saved = TextOf(Content());
			setup.name = save.name;
			setup.automatic = save.Automatic();
			if (!setup.automatic)
				return;
			const auto from = save.from.empty() ? std::nullopt : saves->Find(save.place, save.from);
			setup.name = from ? from->name : "";
			setup.saved = from ? TextOf(from->cameras) : "";
		}

		void Leave()
		{
			if (used < 0) {
				map_cameras = std::exchange(cameras, {});
				return;
			}
			for (auto& list : cameras)
				for (auto& camera : list.second.Take([](const PlacedCamera&) { return true; }))
					PutAway(std::move(camera), list.first);
			demo_setups[used].cameras = std::exchange(unused_cameras, {});
			cameras = std::exchange(map_cameras, {});
			used = -1;
		}

		int FindDemoSetup(const Belongs& belongs)
		{
			for (size_t i = 0; i < demo_setups.size(); ++i)
				if (SavePlace{ demo_setups[i].belongs, "" } == SavePlace{ belongs, "" })
					return static_cast<int>(i);
			return -1;
		}

		// If it's used for the first time, this also loads what is in the files.
		void Use(const SavePlace& place, bool loads = true)
		{
			bool is_new = false;
			if (place.belongs.to == To::MAP) {
				if (used >= 0)
					Leave();
				is_new = !last_map.empty() && !map_setups.count(last_map);
			} else {
				int found = FindDemoSetup(place.belongs);
				is_new = found < 0;
				if (is_new) {
					demo_setups.push_back({ place.belongs, {}, {} });
					found = static_cast<int>(demo_setups.size()) - 1;
				}
				if (found != used) {
					if (used >= 0)
						Leave();
					Leave();
					used = found;
					unused_cameras = std::exchange(demo_setups[used].cameras, {});
				}
				GiveToMap(last_map);
			}
			if (!is_new)
				return;
			Used();
			if (!loads || (used < 0 && !cameras[last_map].All().empty()))
				return;
			if (const auto save = saves->ForStart(place))
				LoadHere(*save);
		}

		SavePlace ForMap(const std::string& map)
		{
			return { {}, map };
		}

		// The demo, its folders from the inside to the outside, and all demos. If a whole folder plays, that one comes first.
		std::vector<SavePlace> DemoPlaces(const std::string& demo, const std::string& playing_folder)
		{
			std::vector<SavePlace> places = { { { To::DEMO, demo }, "" } };
			for (auto end = demo.rfind('/'); end != std::string::npos && end > 0; end = demo.rfind('/', end - 1))
				places.push_back({ { To::FOLDER, demo.substr(0, end) }, "" });
			places.push_back({ { To::FOLDER, "" }, "" });
			const SavePlace playing{ { To::FOLDER, playing_folder }, "" };
			const auto found = playing_folder.empty() ? places.end() : std::find(places.begin(), places.end(), playing);
			if (found != places.end())
				std::rotate(places.begin(), found, found + 1);
			return places;
		}

		bool HasSetup(const SavePlace& place)
		{
			const int found = FindDemoSetup(place.belongs);
			if (found >= 0 && (found == used || !demo_setups[found].cameras.empty() || !demo_setups[found].setup.name.empty()))
				return true;
			return saves->ForStart(place).has_value();
		}

		SavePlace Choose(const std::string& demo, const std::string& map, const std::string& playing_folder)
		{
			if (demo.empty())
				return ForMap(map);
			const auto choice = chosen.find(Lower(demo));
			if (choice != chosen.end() && (choice->second.belongs.to != To::MAP || SameName(choice->second.map, map)))
				return choice->second;
			const auto places = DemoPlaces(demo, playing_folder);
			for (const auto& place : places)
				if (HasSetup(place))
					return place;
			const auto normal = LowerText(cvars.default_belongs);
			for (const auto& place : places)
				if ((normal == "demo" && place.belongs.to == To::DEMO) || (normal == "folder" && place.belongs.to == To::FOLDER))
					return place;
			return ForMap(map);
		}

		// The cameras that were there until now, for another place.
		std::vector<SavedCamera> ContentFor(const SavePlace& place)
		{
			if (place == UsedPlace())
				return Content();
			std::vector<SavedCamera> all;
			if (place.belongs.to == To::MAP) {
				all = FromList(last_map);
				for (auto& camera : all)
					camera.map = last_map;
			} else if (used >= 0) {
				all = Content();
			} else {
				// From all maps of the demo where the player was. The first ones are from this one.
				std::vector<std::string> maps = { last_map };
				for (const auto& visit : visited)
					if (place.belongs.Fits(visit.first) && std::find(maps.begin(), maps.end(), visit.second) == maps.end())
						maps.push_back(visit.second);
				for (const auto& map : maps)
					for (const auto& camera : FromList(map)) {
						// One of these is enough for all maps.
						const bool there = FollowsPlayer(camera) && std::any_of(all.begin(), all.end(), [&](const SavedCamera& other) {
							return FollowsPlayer(other) && SameName(other.name, camera.name);
						});
						if (!there)
							all.push_back(camera);
					}
			}
			for (auto& camera : all)
				camera.belongs = place.belongs;
			return all;
		}

		// Whether these cameras can be used here.
		bool IsForHere(const SavePlace& place)
		{
			const auto demo = CurrentDemo();
			return place.belongs.to == To::MAP ? !last_map.empty() && SameName(place.map, last_map) : !last_map.empty() && place.belongs.Fits(demo);
		}

		void Remember(const SavePlace& place)
		{
			if (!last_demo.empty())
				chosen[Lower(last_demo)] = place;
		}
	}

	std::string CurrentDemo()
	{
		if (!game->PlayingDemo())
			return "";
		auto name = demo::name;
		std::replace(name.begin(), name.end(), '\\', '/');
		if (name.size() > 4 && SameName(name.substr(name.size() - 4), ".dem"))
			name.resize(name.size() - 4);
		return name;
	}

	Belongs UsedBelongs()
	{
		return used < 0 ? Belongs() : demo_setups[used].belongs;
	}

	std::string PlaceText(const SavePlace& place)
	{
		switch (place.belongs.to) {
		case To::DEMO: return "the demo " + place.belongs.owner;
		case To::FOLDER: return place.belongs.owner.empty() ? "all demos" : "the folder " + place.belongs.owner;
		default: return "the map " + place.map;
		}
	}

	void OpenSaves()
	{
		saves = std::make_unique<Saves>(plugin_folder / "saves", [](const std::string& name) {
			// The game also looks into valve.
			std::error_code error;
			const auto own = demo::GameFolder() / DemoFileName(name), other = "valve" / DemoFileName(name);
			return !std::filesystem::exists(own, error) && std::filesystem::exists(other, error) ? other : own;
		});
		if (!saves->Upgrade())
			Print("Your saves for demos and folders couldn't be copied to their new places. " + NotWritten());
		if (!saves->TakeOver(SavedCameras(plugin_folder / "cameras.txt")))
			Print("The cameras from cameras.txt couldn't be copied to the new saves. " + NotWritten());
	}

	void UpdateSetup()
	{
		const auto demo = CurrentDemo(), map = Map();
		// While the next level of a demo loads.
		if (map.empty() && game->PlayingDemo())
			return;
		const auto playing = demo::PlayingFolder();
		const auto folder = playing.count ? playing.folder : "";
		if (demo == last_demo && map == last_map && folder == last_folder) {
			if (const auto placed = demo.empty() ? nullptr : Selected())
				last_selected = placed->id;
			constexpr double SECONDS = 1;
			if (std::abs(Now() - checked_at) < SECONDS)
				return;
			checked_at = Now();
			KeepChanges(false);
			return;
		}
		KeepChanges(true);
		last_demo = demo;
		last_map = map;
		last_folder = folder;
		if (!demo.empty()) {
			const auto visit = std::make_pair(Lower(demo), map);
			if (std::find(visited.begin(), visited.end(), visit) == visited.end())
				visited.push_back(visit);
		}
		Use(Choose(demo, map, folder));
	}

	void FinishSetup()
	{
		if (saves)
			KeepChanges(true);
	}

	SavePlace UsedPlace()
	{
		return used < 0 ? ForMap(last_map) : SavePlace{ demo_setups[used].belongs, "" };
	}

	std::vector<SavedCamera> UsedCameras()
	{
		return Content();
	}

	std::string CamerasText(const std::vector<SavedCamera>& cameras)
	{
		return TextOf(cameras);
	}

	void PutCameras(const std::vector<SavedCamera>& cameras)
	{
		Put(cameras);
	}

	std::string UsedSave()
	{
		const auto& setup = Used();
		return setup.name.empty() && setup.automatic ? Saves::AUTOMATIC : setup.name;
	}

	bool SetupChanged()
	{
		const auto& setup = Used();
		return setup.automatic && !setup.name.empty();
	}

	std::vector<SavePlace> PossiblePlaces()
	{
		if (last_map.empty())
			return {};
		std::vector<SavePlace> places;
		if (!last_demo.empty())
			for (const auto& place : DemoPlaces(last_demo, last_folder))
				// Only demos without a folder are for all demos.
				if (!place.belongs.owner.empty() || last_demo.find('/') == std::string::npos)
					places.push_back(place);
		places.push_back(ForMap(last_map));
		return places;
	}

	std::string SaveSetup(const SavePlace& place, const std::string& name, bool replace)
	{
		UpdateSettings();
		UpdateSetup();
		if (!Saves::ValidName(name) || SameName(name, Saves::AUTOMATIC))
			return "This name can't be used.";
		if (!IsForHere(place))
			return "This is only possible with " + PlaceText(place) + ".";
		const auto old = saves->Find(place, name);
		if (old ? !replace : saves->Taken(place, name))
			return "There's already a save with this name.";
		Save save{ place, old ? old->name : name, ContentFor(place) };
		if (save.cameras.empty())
			return "There are no cameras to save.";
		save.loads = !old || old->loads;
		const bool here = place == UsedPlace();
		if (!here)
			KeepChanges(true);
		++version;
		if (!saves->Write(save))
			return NotWritten();
		saves->SetLoads({ place, Saves::AUTOMATIC }, false);
		if (place.belongs.to == To::DEMO && !saves->CopyDemo(place.belongs.owner, save.name))
			Print("The demo " + place.belongs.owner + " couldn't be copied to the saves.");
		if (here) {
			auto& setup = Used();
			setup.last = setup.written = setup.saved = TextOf(save.cameras);
			setup.name = save.name;
			setup.automatic = false;
		} else {
			Use(place, false);
			LoadHere(save);
		}
		Remember(place);
		return "";
	}

	std::string LoadSetup(const Save& save)
	{
		UpdateSettings();
		UpdateSetup();
		if (!IsForHere(save.place))
			return "This save is for " + PlaceText(save.place) + ". " + (save.place.belongs.to == To::MAP ? "Go to that map first." : "Play it first.");
		// The changes until now are still in the automatic save.
		if (!save.Automatic())
			KeepChanges(true);
		const auto place = save.place;
		const auto name = save.name;
		const auto current = saves->Find(place, name);
		if (!current)
			return "This save isn't there anymore.";
		if (place != UsedPlace()) {
			KeepChanges(true);
			Use(place, false);
		}
		LoadHere(*current);
		saves->SetLoads({ place, Saves::AUTOMATIC }, current->Automatic());
		++version;
		Remember(place);
		TellMissing();
		return "";
	}

	std::string RenameSave(const Save& save, const std::string& name)
	{
		if (save.name == name)
			return "";
		if (save.Automatic() || !Saves::ValidName(name) || SameName(name, Saves::AUTOMATIC))
			return "This name can't be used.";
		if (!SameName(save.name, name) && saves->Find(save.place, name))
			return "There's already a save with this name.";
		++version;
		if (!saves->Rename(save, name))
			return NotWritten();
		const auto rename = [&](Setup& setup) {
			if (SameName(setup.name, save.name))
				setup.name = name;
		};
		if (save.place.belongs.to != To::MAP) {
			const int found = FindDemoSetup(save.place.belongs);
			if (found >= 0)
				rename(demo_setups[found].setup);
			return "";
		}
		for (auto& setup : map_setups)
			if (SameName(setup.first, save.place.map))
				rename(setup.second);
		return "";
	}

	std::string DeleteSave(const Save& save)
	{
		++version;
		if (!ToRecycleBin(save.file))
			return "This save can't be deleted now. Something else may use it.";
		// And its cameras by map. The copy of a demo stays.
		if (save.place.belongs.to == To::FOLDER && !save.Automatic()) {
			std::error_code error;
			std::vector<std::filesystem::path> maps;
			for (std::filesystem::directory_iterator file(save.file.parent_path() / "maps", error), end; !error && file != end; file.increment(error))
				maps.push_back(file->path());
			for (const auto& file : maps)
				ToRecycleBin(file);
		}
		// The cameras stay until the game or the demo starts again.
		const auto forget = [&](Setup& setup) {
			if (save.Automatic())
				setup.automatic = false;
			else if (SameName(setup.name, save.name))
				setup.name.clear();
		};
		if (save.place.belongs.to != To::MAP) {
			const int found = FindDemoSetup(save.place.belongs);
			if (found >= 0)
				forget(demo_setups[found].setup);
			return "";
		}
		for (auto& setup : map_setups)
			if (SameName(setup.first, save.place.map))
				forget(setup.second);
		return "";
	}

	bool MoveSaves(const std::string& old_demo, const std::string& new_demo)
	{
		++version;
		if (!saves->MoveDemo(old_demo, new_demo))
			return false;
		const auto move = [&](Belongs& belongs) {
			if (belongs.to == To::DEMO && SameName(belongs.owner, old_demo))
				belongs.owner = new_demo;
		};
		for (auto& setup : demo_setups) {
			move(setup.belongs);
			for (auto& camera : setup.cameras)
				move(camera.belongs);
		}
		for (auto& visit : visited)
			if (visit.first == Lower(old_demo))
				visit.first = Lower(new_demo);
		const auto choice = chosen.find(Lower(old_demo));
		if (choice != chosen.end()) {
			auto place = choice->second;
			move(place.belongs);
			chosen.erase(choice);
			chosen[Lower(new_demo)] = place;
		}
		return true;
	}

	int SavesVersion()
	{
		return version;
	}

	namespace
	{
		std::string CountText(const Save& save)
		{
			return std::to_string(save.cameras.size()) + (save.cameras.size() == 1 ? " camera" : " cameras");
		}

		void SaveTo(const SavePlace& place, const std::string& name)
		{
			const auto wrong = SaveSetup(place, name, true);
			Print(wrong.empty() ? "Saved \"" + UsedSave() + "\" for " + PlaceText(place) + "." : wrong);
		}

		void Load(const Save& save)
		{
			const auto wrong = LoadSetup(save);
			Print(wrong.empty() ? "Loaded \"" + save.name + "\" for " + PlaceText(save.place) + ": " + CountText(save) + "." : wrong);
		}

		void BXT_CALL SaveCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			if (LoadedMap().empty())
				return;
			UpdateSetup();
			const auto name = JoinName(argc, argv);
			if (name.empty())
				Print("Usage: bxt_camera_save <name>\nThis saves all cameras for " + PlaceText(UsedPlace()) + ".");
			else
				SaveTo(UsedPlace(), name);
		}

		void BXT_CALL SaveForCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			if (LoadedMap().empty())
				return;
			UpdateSetup();
			const std::string what = argc > 0 ? argv[0] : "";
			const auto name = argc > 1 ? JoinName(argc - 1, argv + 1) : "";
			if (name.empty() || (what != "map" && what != "demo" && what != "folder")) {
				Print("Usage: bxt_camera_save_for <map | demo | folder> <name>");
				return;
			}
			const auto to = what == "demo" ? To::DEMO : what == "folder" ? To::FOLDER : To::MAP;
			const auto places = PossiblePlaces();
			const auto place = std::find_if(places.begin(), places.end(), [&](const SavePlace& place) { return place.belongs.to == to; });
			if (place == places.end())
				Print("This only works while a demo plays.");
			else
				SaveTo(*place, name);
		}

		void BXT_CALL SaveAllCommand(bxt_plugin*, int, const char* const*, void*)
		{
			if (LoadedMap().empty())
				return;
			UpdateSetup();
			const auto name = Used().name;
			SaveTo(UsedPlace(), name.empty() ? saves->DefaultName(UsedPlace()) : name);
		}

		void ListSaves()
		{
			std::string text;
			for (const auto& save : saves->All())
				text += "\n" + save.name + ", for " + PlaceText(save.place) + ": " + CountText(save) + (save.loads ? ", loads by itself" : "")
					+ (save.place == UsedPlace() && SameName(save.name, UsedSave()) ? SetupChanged() ? ", used now with changes" : ", used now" : "");
			Print(text.empty() ? "There are no saves yet." : "Your saves:" + text);
		}

		void BXT_CALL LoadCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			if (LoadedMap().empty())
				return;
			UpdateSetup();
			const auto name = JoinName(argc, argv);
			if (name.empty()) {
				Print("Usage: bxt_camera_load <name>");
				ListSaves();
				return;
			}
			for (const auto& place : PossiblePlaces())
				if (const auto save = saves->Find(place, name)) {
					Load(*save);
					return;
				}
			for (const auto& save : saves->All())
				if (SameName(save.name, name)) {
					Print(LoadSetup(save));
					return;
				}
			Print("There's no save with the name \"" + name + "\".");
			ListSaves();
		}

		// As it is in the file, without the changes after that.
		void BXT_CALL LoadAllCommand(bxt_plugin*, int, const char* const*, void*)
		{
			if (LoadedMap().empty())
				return;
			UpdateSetup();
			const auto name = Used().name;
			const auto save = name.empty() ? saves->ForStart(UsedPlace()) : saves->Find(UsedPlace(), name);
			if (save)
				Load(*save);
			else
				Print("There's no save for " + PlaceText(UsedPlace()) + ".");
		}

		void BXT_CALL SavesCommand(bxt_plugin*, int, const char* const*, void*)
		{
			if (!Map().empty())
				UpdateSetup();
			ListSaves();
		}
	}

	std::vector<Command> SaveCommands()
	{
		return {
			{ "bxt_camera_save", SaveCommand },
			{ "bxt_camera_save_for", SaveForCommand },
			{ "bxt_camera_save_all", SaveAllCommand },
			{ "bxt_camera_load", LoadCommand },
			{ "bxt_camera_load_all", LoadAllCommand },
			{ "bxt_camera_saves", SavesCommand },
		};
	}
}
