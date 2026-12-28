#include "saves.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <system_error>
#include <tuple>

namespace camera
{
	namespace
	{
		using To = Belongs::To;

		constexpr char HEADER[] = "// Cameras for the camera plugin: map, name, x, y, z, pitch, yaw, field of view, settings";
		constexpr char ALL_DEMOS[] = "All demos"; // For the main folder with demos.
		constexpr char ENDING[] = ".txt";
		constexpr char MAPS[] = "maps"; // In the folder of a save for a folder.
		constexpr char UPGRADED[] = "layout 2.53.txt";

		// The file with the cameras in the folder of a save.
		std::string MainFile(To to)
		{
			return to == To::DEMO ? "cameras.txt" : "all cameras.txt";
		}

		std::string Lower(std::string text)
		{
			for (auto& letter : text)
				letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
			return text;
		}

		// How many bytes the UTF-8 character at this place has, or 0 if it isn't one.
		size_t Utf8Length(const std::string& text, size_t at)
		{
			const auto first = static_cast<unsigned char>(text[at]);
			const size_t length = first < 0x80 ? 1 : first < 0xC2 ? 0 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : first < 0xF5 ? 4 : 0;
			if (!length || at + length > text.size())
				return 0;
			for (size_t i = 1; i < length; ++i)
				if ((static_cast<unsigned char>(text[at + i]) & 0xC0) != 0x80)
					return 0;
			const auto second = length > 1 ? static_cast<unsigned char>(text[at + 1]) : 0;
			const bool wrong = (first == 0xE0 && second < 0xA0) || (first == 0xED && second > 0x9F) || (first == 0xF0 && second < 0x90)
				|| (first == 0xF4 && second > 0x8F);
			return wrong ? 0 : length;
		}

		// Windows doesn't allow everything in the names of files and folders.
		std::string Clean(std::string name)
		{
			for (size_t i = 0; i < name.size();) {
				const size_t length = Utf8Length(name, i);
				const char letter = name[i];
				// What comes from the console isn't always UTF-8.
				if (!length || (length == 1 && (letter < ' ' || letter > '~' || std::string("<>:\"/\\|?*").find(letter) != std::string::npos)))
					name[i] = '_';
				i += length ? length : 1;
			}
			while (!name.empty() && (name.back() == '.' || name.back() == ' '))
				name.pop_back();
			return name.empty() ? "_" : name;
		}

		std::string FileName(const std::string& demo)
		{
			return demo.substr(demo.rfind('/') + 1);
		}

		const char* PlaceName(To to)
		{
			return to == To::DEMO ? "demo" : to == To::FOLDER ? "folder" : "map";
		}

		// The place is what the folder of the file says, and the file itself is more exact.
		std::optional<Save> Read(const std::filesystem::path& file, const SavePlace& place)
		{
			std::ifstream stream(file);
			if (!stream)
				return {};
			Save save;
			save.place = place;
			save.name = file.stem().u8string();
			save.file = file;
			save.loads = false;
			for (std::string line; std::getline(stream, line);) {
				SavedCamera camera;
				if (ParseCamera(line, camera)) {
					save.cameras.push_back(camera);
					continue;
				}
				std::istringstream words(line);
				std::string word, what, name;
				words >> word;
				if (word == "for" && words >> what >> std::quoted(name) && what == PlaceName(place.belongs.to))
					(place.belongs.to == To::MAP ? save.place.map : save.place.belongs.owner) = name;
				else if (word == "loads" && words >> what)
					save.loads = what == "1";
				else if (word == "from")
					words >> std::quoted(save.from);
			}
			for (auto& camera : save.cameras) {
				camera.belongs = save.place.belongs;
				if (place.belongs.to == To::MAP)
					camera.map = save.place.map;
			}
			std::error_code error;
			save.time = std::filesystem::last_write_time(file, error);
			return save;
		}

		void ReadFolder(std::vector<Save>& all, const std::filesystem::path& folder, const SavePlace& place)
		{
			std::error_code error;
			for (std::filesystem::directory_iterator file(folder, error), end; !error && file != end; file.increment(error)) {
				std::error_code ignored;
				if (Lower(file->path().extension().u8string()) != ENDING || !file->is_regular_file(ignored))
					continue;
				if (const auto save = Read(file->path(), place))
					all.push_back(*save);
			}
		}

		std::vector<std::filesystem::path> Folders(const std::filesystem::path& folder)
		{
			std::vector<std::filesystem::path> all;
			std::error_code error;
			for (std::filesystem::directory_iterator inside(folder, error), end; !error && inside != end; inside.increment(error)) {
				std::error_code ignored;
				if (inside->is_directory(ignored))
					all.push_back(inside->path());
			}
			return all;
		}

		void Sort(std::vector<Save>& all)
		{
			std::sort(all.begin(), all.end(), [](const Save& a, const Save& b) {
				const auto key = [](const Save& save) {
					const auto& belongs = save.place.belongs;
					return std::make_tuple(belongs.to, Lower(belongs.to == To::MAP ? save.place.map : belongs.owner), !save.Automatic(), Lower(save.name));
				};
				return key(a) < key(b);
			});
		}

		// What the saves in this folder are for, or an empty text if there are none. The folder for all demos is
		// for an owner without a name, so there's also whether there's one.
		bool OwnerOf(const std::filesystem::path& inside, To to, std::string& owner)
		{
			const auto name = inside.filename().u8string();
			for (const auto& file : { inside / MainFile(to), inside / (std::string(Saves::AUTOMATIC) + ENDING) }) {
				std::error_code error;
				if (!std::filesystem::is_regular_file(file, error))
					continue;
				if (const auto save = Read(file, { { to, name == ALL_DEMOS ? "" : name }, "" })) {
					owner = save->place.belongs.owner;
					return true;
				}
			}
			return false;
		}

		std::vector<std::string> MapsOf(const std::vector<SavedCamera>& cameras)
		{
			std::vector<std::string> maps;
			for (const auto& camera : cameras)
				if (std::none_of(maps.begin(), maps.end(), [&](const std::string& map) { return SameName(map, camera.map); }))
					maps.push_back(camera.map);
			return maps;
		}

		std::vector<std::filesystem::path> TextFiles(const std::filesystem::path& folder)
		{
			std::vector<std::filesystem::path> all;
			std::error_code error;
			for (std::filesystem::directory_iterator file(folder, error), end; !error && file != end; file.increment(error)) {
				std::error_code ignored;
				if (Lower(file->path().extension().u8string()) == ENDING && file->is_regular_file(ignored))
					all.push_back(file->path());
			}
			return all;
		}

		bool Copy(const std::filesystem::path& from, const std::filesystem::path& to)
		{
			std::error_code error;
			std::filesystem::create_directories(to.parent_path(), error);
			// So that there's never only a part of it.
			auto temporary = to;
			temporary += ".tmp";
			if (!std::filesystem::copy_file(from, temporary, std::filesystem::copy_options::overwrite_existing, error) || error) {
				std::filesystem::remove(temporary, error);
				return false;
			}
			std::filesystem::rename(temporary, to, error);
			return !error;
		}
	}

	bool SavePlace::operator==(const SavePlace& other) const
	{
		if (belongs.to != other.belongs.to)
			return false;
		return belongs.to == To::MAP ? SameName(map, other.map) : SameName(belongs.owner, other.belongs.owner);
	}

	bool Save::Automatic() const
	{
		return SameName(name, Saves::AUTOMATIC);
	}

	Saves::Saves(std::filesystem::path folder, DemoFile demo_file)
		: folder(std::move(folder)), demo_file(std::move(demo_file))
	{
	}

	bool Saves::ValidName(const std::string& name)
	{
		// Windows has these for something else.
		static const char* const RESERVED[] = { "con", "prn", "aux", "nul" };
		const auto lower = Lower(name);
		const bool port = lower.size() == 4 && (lower.rfind("com", 0) == 0 || lower.rfind("lpt", 0) == 0) && std::isdigit(static_cast<unsigned char>(lower[3]));
		return name.size() <= 64 && name == Clean(name) && name.front() != ' ' && !port
			&& std::find(std::begin(RESERVED), std::end(RESERVED), lower) == std::end(RESERVED);
	}

	std::filesystem::path Saves::Base(To to) const
	{
		return folder / (to == To::DEMO ? "demos" : "folders");
	}

	std::vector<std::filesystem::path> Saves::FoldersFor(const SavePlace& place) const
	{
		std::vector<std::filesystem::path> all;
		for (const auto& inside : Folders(Base(place.belongs.to))) {
			std::string owner;
			if (OwnerOf(inside, place.belongs.to, owner) && SameName(owner, place.belongs.owner))
				all.push_back(inside);
		}
		std::sort(all.begin(), all.end());
		return all;
	}

	std::string Saves::DefaultName(const SavePlace& place) const
	{
		const auto& owner = place.belongs.owner;
		if (place.belongs.to == To::MAP)
			return "Cameras";
		const auto start = owner.rfind('/');
		auto name = owner.empty() ? std::string(ALL_DEMOS) : FileName(owner);
		// The folder of a demo and the demo itself.
		if (place.belongs.to == To::DEMO && start != std::string::npos)
			name = FileName(owner.substr(0, start)) + "_" + name;
		name = Clean(name);
		if (name.size() > 58) {
			size_t length = 58;
			while ((static_cast<unsigned char>(name[length]) & 0xC0) == 0x80)
				--length;
			name = Clean(name.substr(0, length));
		}
		const auto taken = [&](const std::string& one) {
			const auto inside = Base(place.belongs.to) / std::filesystem::u8path(one);
			std::string other;
			return OwnerOf(inside, place.belongs.to, other) && !SameName(other, owner);
		};
		auto free = name;
		for (int number = 2; taken(free); ++number)
			free = name + " (" + std::to_string(number) + ")";
		return free;
	}

	bool Saves::Taken(const SavePlace& place, const std::string& name) const
	{
		std::string owner;
		return place.belongs.to != To::MAP && OwnerOf(Base(place.belongs.to) / std::filesystem::u8path(name), place.belongs.to, owner)
			&& !SameName(owner, place.belongs.owner);
	}

	std::filesystem::path Saves::FolderOf(const SavePlace& place) const
	{
		if (place.belongs.to == To::MAP)
			return folder / "maps" / std::filesystem::u8path(Clean(place.map));
		const auto all = FoldersFor(place);
		std::error_code error;
		for (const auto& inside : all)
			if (std::filesystem::exists(inside / (std::string(AUTOMATIC) + ENDING), error))
				return inside;
		for (const auto& inside : all) {
			const auto save = Read(inside / MainFile(place.belongs.to), place);
			if (save && save->loads)
				return inside;
		}
		return all.empty() ? Base(place.belongs.to) / std::filesystem::u8path(DefaultName(place)) : all.front();
	}

	void Saves::Sync(const std::filesystem::path& inside, const SavePlace& place) const
	{
		const auto main = inside / MainFile(To::FOLDER);
		auto save = Read(main, place);
		if (!save)
			return;
		std::error_code error;
		std::set<std::string> newer;
		for (const auto& file : TextFiles(inside / MAPS)) {
			const auto time = std::filesystem::last_write_time(file, error);
			if (error || time <= save->time)
				continue;
			const auto map = file.stem().u8string();
			std::ifstream stream(file);
			if (!stream)
				continue;
			auto& cameras = save->cameras;
			cameras.erase(std::remove_if(cameras.begin(), cameras.end(), [&](const SavedCamera& camera) { return SameName(camera.map, map); }),
				cameras.end());
			for (std::string line; std::getline(stream, line);) {
				SavedCamera camera;
				if (!ParseCamera(line, camera))
					continue;
				camera.map = map;
				camera.belongs = place.belongs;
				cameras.push_back(camera);
			}
			newer.insert(Lower(map));
		}
		save->file = main;
		if (!newer.empty()) {
			save->place = { save->place.belongs, "" };
			WriteFile(*save, main, false);
			WriteMaps(*save);
			return;
		}
		// The file with all cameras is newer, or one of the others is missing.
		bool old = false;
		for (const auto& map : MapsOf(save->cameras)) {
			const auto time = std::filesystem::last_write_time(inside / MAPS / std::filesystem::u8path(Clean(map) + ENDING), error);
			old = old || error || time < save->time;
		}
		if (old)
			WriteMaps(*save);
	}

	bool Saves::WriteMaps(const Save& save) const
	{
		const auto maps = save.file.parent_path() / MAPS;
		std::error_code error;
		const auto time = std::filesystem::last_write_time(save.file, error);
		bool ok = true;
		std::set<std::string> written;
		for (const auto& map : MapsOf(save.cameras)) {
			auto one = save;
			one.cameras.clear();
			for (const auto& camera : save.cameras)
				if (SameName(camera.map, map))
					one.cameras.push_back(camera);
			one.from.clear();
			const auto file = maps / std::filesystem::u8path(Clean(map) + ENDING);
			if (!WriteFile(one, file, false)) {
				ok = false;
				continue;
			}
			// The same time for both, so that neither looks changed.
			std::filesystem::last_write_time(file, time, error);
			written.insert(Lower(file.filename().u8string()));
		}
		// The ones for maps that have no cameras anymore.
		if (ok)
			for (const auto& file : TextFiles(maps))
				if (!written.count(Lower(file.filename().u8string())))
					std::filesystem::remove(file, error);
		return ok;
	}

	void Saves::ReadSaves(std::vector<Save>& all, const std::filesystem::path& inside, const SavePlace& place) const
	{
		const auto to = place.belongs.to;
		if (to == To::FOLDER)
			Sync(inside, place);
		std::error_code error;
		const auto main = inside / MainFile(to), automatic = inside / (std::string(AUTOMATIC) + ENDING);
		if (std::filesystem::is_regular_file(main, error))
			if (auto save = Read(main, place)) {
				save->name = inside.filename().u8string();
				all.push_back(*save);
			}
		if (std::filesystem::is_regular_file(automatic, error))
			if (auto save = Read(automatic, place)) {
				save->name = AUTOMATIC;
				all.push_back(*save);
			}
	}

	std::vector<Save> Saves::In(const SavePlace& place) const
	{
		std::vector<Save> all;
		if (place.belongs.to == To::MAP)
			ReadFolder(all, FolderOf(place), place);
		else
			for (const auto& inside : FoldersFor(place))
				ReadSaves(all, inside, place);
		// The demo can be in another folder now.
		for (auto& save : all) {
			save.place = place;
			for (auto& camera : save.cameras)
				camera.belongs = place.belongs;
		}
		Sort(all);
		return all;
	}

	std::vector<Save> Saves::All() const
	{
		std::vector<Save> all;
		for (const auto& map : Folders(folder / "maps"))
			ReadFolder(all, map, { {}, map.filename().u8string() });
		for (const auto to : { To::DEMO, To::FOLDER })
			for (const auto& inside : Folders(Base(to))) {
				const auto name = inside.filename().u8string();
				ReadSaves(all, inside, { { to, name == ALL_DEMOS ? "" : name }, "" });
			}
		Sort(all);
		return all;
	}

	std::optional<Save> Saves::Find(const SavePlace& place, const std::string& name) const
	{
		for (const auto& save : In(place))
			if (SameName(save.name, name))
				return save;
		return {};
	}

	std::optional<Save> Saves::ForStart(const SavePlace& place) const
	{
		for (const auto& save : In(place))
			if (save.loads)
				return save;
		return {};
	}

	bool Saves::WriteFile(const Save& save, const std::filesystem::path& file, bool keep_time) const
	{
		const auto& place = save.place;
		std::ostringstream first;
		first << "for " << PlaceName(place.belongs.to) << ' ' << std::quoted(place.belongs.to == To::MAP ? place.map : place.belongs.owner);
		std::vector<std::string> lines = { HEADER, first.str(), save.loads ? "loads 1" : "loads 0" };
		if (!save.from.empty()) {
			std::ostringstream from;
			from << "from " << std::quoted(save.from);
			lines.push_back(from.str());
		}
		for (auto camera : save.cameras) {
			camera.belongs = {};
			lines.push_back(CameraLine(camera));
		}
		std::error_code error;
		std::filesystem::create_directories(file.parent_path(), error);
		if (!WriteLines(file, lines))
			return false;
		if (keep_time)
			std::filesystem::last_write_time(file, save.time, error);
		return true;
	}

	bool Saves::Write(const Save& save) const
	{
		const auto to = save.place.belongs.to;
		std::filesystem::path file;
		if (to == To::MAP || save.Automatic()) {
			file = FolderOf(save.place) / std::filesystem::u8path(save.name + ENDING);
		} else {
			const auto inside = Base(to) / std::filesystem::u8path(save.name);
			std::string owner;
			if (OwnerOf(inside, to, owner) && !SameName(owner, save.place.belongs.owner))
				return false;
			file = inside / MainFile(to);
		}
		if (!WriteFile(save, file, false))
			return false;
		bool ok = true;
		if (to == To::FOLDER && !save.Automatic()) {
			auto written = save;
			written.file = file;
			ok = WriteMaps(written);
		}
		if (save.loads && !save.Automatic())
			for (auto other : In(save.place)) {
				if (other.Automatic() || !other.loads || SameName(other.name, save.name))
					continue;
				other.loads = false;
				ok = WriteFile(other, other.file, true) && ok;
			}
		return ok;
	}

	bool Saves::SetLoads(const Save& save, bool loads) const
	{
		bool ok = true;
		for (auto one : In(save.place)) {
			const bool same = SameName(one.name, save.name);
			const bool wanted = same ? loads : one.loads && (one.Automatic() || save.Automatic() || !loads);
			if (one.loads == wanted)
				continue;
			one.loads = wanted;
			ok = WriteFile(one, one.file, true) && ok;
		}
		return ok;
	}

	bool Saves::Rename(const Save& save, const std::string& name) const
	{
		std::error_code error;
		if (save.place.belongs.to == To::MAP) {
			std::filesystem::rename(save.file, save.file.parent_path() / std::filesystem::u8path(name + ENDING), error);
		} else {
			const auto old = save.file.parent_path(), wanted = old.parent_path() / std::filesystem::u8path(name);
			if (!SameName(save.name, name) && std::filesystem::exists(wanted, error))
				return false;
			std::filesystem::rename(old, wanted, error);
		}
		if (error)
			return false;
		auto automatic = Find(save.place, AUTOMATIC);
		if (!automatic || !SameName(automatic->from, save.name))
			return true;
		automatic->from = name;
		return WriteFile(*automatic, automatic->file, true);
	}

	bool Saves::MoveDemo(const std::string& old_demo, const std::string& new_demo) const
	{
		const SavePlace old{ { To::DEMO, old_demo }, "" }, place{ { To::DEMO, new_demo }, "" };
		const auto old_name = DefaultName(old);
		bool ok = true;
		for (const auto& inside : FoldersFor(old)) {
			std::error_code error;
			const auto copy = inside / std::filesystem::u8path(Clean(FileName(old_demo)) + ".dem");
			if (std::filesystem::exists(copy, error)) {
				std::filesystem::rename(copy, inside / std::filesystem::u8path(Clean(FileName(new_demo)) + ".dem"), error);
				if (error)
					return false;
			}
			std::vector<Save> all;
			ReadSaves(all, inside, old);
			for (auto& save : all) {
				save.place = place;
				ok = WriteFile(save, save.file, true) && ok;
			}
			// Unless the player chose another name, it follows the demo.
			if (!SameName(inside.filename().u8string(), old_name))
				continue;
			const auto wanted = inside.parent_path() / std::filesystem::u8path(DefaultName(place));
			if (!std::filesystem::exists(wanted, error))
				std::filesystem::rename(inside, wanted, error);
		}
		return ok;
	}

	std::filesystem::path Saves::DemoCopy(const std::string& demo) const
	{
		const SavePlace place{ { To::DEMO, demo }, "" };
		const auto file = std::filesystem::u8path(Clean(FileName(demo)) + ".dem");
		std::error_code error;
		for (const auto& inside : FoldersFor(place))
			if (std::filesystem::exists(inside / file, error))
				return inside / file;
		return FolderOf(place) / file;
	}

	bool Saves::DemoFound(const std::string& demo) const
	{
		std::error_code error;
		return std::filesystem::exists(demo_file(demo), error);
	}

	bool Saves::CopyDemo(const std::string& demo, const std::string& name) const
	{
		const auto copy = Base(To::DEMO) / std::filesystem::u8path(name) / std::filesystem::u8path(Clean(FileName(demo)) + ".dem");
		std::error_code error;
		return demo.find('/') == std::string::npos || std::filesystem::exists(copy, error) || Copy(demo_file(demo), copy);
	}

	bool Saves::PutDemoBack(const std::string& demo) const
	{
		const auto file = demo_file(demo);
		std::error_code error;
		return !std::filesystem::exists(file, error) && Copy(DemoCopy(demo), file);
	}

	bool Saves::TakeOver(const SavedCameras& old) const
	{
		std::error_code error;
		if (std::filesystem::exists(folder, error) || !std::filesystem::exists(old.Path(), error))
			return true;
		std::vector<Save> all;
		for (const auto& camera : old.All()) {
			const SavePlace place{ camera.belongs, camera.belongs.to == To::MAP ? camera.map : "" };
			auto save = std::find_if(all.begin(), all.end(), [&](const Save& save) { return save.place == place; });
			if (save == all.end()) {
				all.push_back({ place, DefaultName(place) });
				save = all.end() - 1;
			}
			save->cameras.push_back(camera);
		}
		bool ok = true;
		for (const auto& save : all)
			ok = Write(save) && ok;
		return ok;
	}

	bool Saves::Upgrade() const
	{
		std::error_code error;
		if (std::filesystem::exists(folder / UPGRADED, error) || !std::filesystem::exists(folder, error))
			return true;
		// In 2.52, demos had a folder with their name, and folders of demos the same ones as there.
		std::vector<Save> old;
		for (const auto to : { To::DEMO, To::FOLDER }) {
			std::vector<std::pair<std::filesystem::path, std::string>> waiting;
			for (const auto& inside : Folders(Base(to)))
				waiting.emplace_back(inside, inside.filename().u8string());
			while (!waiting.empty()) {
				const auto [inside, name] = waiting.back();
				waiting.pop_back();
				for (const auto& one : Folders(inside))
					if (to == To::FOLDER && !SameName(one.filename().u8string(), MAPS))
						waiting.emplace_back(one, name + "/" + one.filename().u8string());
				for (const auto& file : TextFiles(inside)) {
					// The one of 2.52 for a demo was "Cameras.txt", which only differs in the capital letter.
					if (file.filename().u8string() == MainFile(to))
						continue;
					if (const auto save = Read(file, { { to, name == ALL_DEMOS ? "" : name }, "" }))
						old.push_back(*save);
				}
			}
		}
		// The one that loads by itself, or else the newest one.
		std::stable_sort(old.begin(), old.end(), [](const Save& a, const Save& b) { return a.loads != b.loads ? a.loads : a.time > b.time; });
		bool ok = true;
		for (const auto& save : old) {
			if (save.Automatic())
				continue;
			const auto has_new = [&](const std::filesystem::path& inside) {
				const auto files = TextFiles(inside);
				return std::any_of(files.begin(), files.end(), [&](const std::filesystem::path& file) {
					return file.filename().u8string() == MainFile(save.place.belongs.to);
				});
			};
			const auto folders = FoldersFor(save.place);
			if (std::any_of(folders.begin(), folders.end(), has_new))
				continue;
			auto copy = save;
			copy.name = DefaultName(save.place);
			// Another old save may be where the new one is written, also with another capital letter.
			const auto there = Base(save.place.belongs.to) / std::filesystem::u8path(copy.name);
			if (save.place.belongs.to == To::DEMO)
				for (const auto& file : TextFiles(there))
					if (SameName(file.filename().u8string(), MainFile(To::DEMO)) && file != save.file)
						std::filesystem::rename(file, there / "Cameras (2.52).txt", error);
			if (save.place.belongs.to == To::DEMO) {
				const auto demo = save.file.parent_path() / std::filesystem::u8path(Clean(FileName(save.place.belongs.owner)) + ".dem");
				const auto next = Base(To::DEMO) / std::filesystem::u8path(copy.name) / demo.filename();
				if (std::filesystem::exists(demo, error) && !std::filesystem::exists(next, error))
					ok = Copy(demo, next) && ok;
			}
			ok = Write(copy) && ok;
		}
		// Windows would take the old "Cameras.txt" of a demo for a save of the new kind.
		for (const auto& save : old) {
			if (save.place.belongs.to != To::DEMO || !SameName(save.file.filename().u8string(), MainFile(To::DEMO))
				|| save.file.filename().u8string() == MainFile(To::DEMO))
				continue;
			if (!SameName(save.file.parent_path().filename().u8string(), DefaultName(save.place)) && std::filesystem::exists(save.file, error))
				std::filesystem::rename(save.file, save.file.parent_path() / "Cameras (2.52).txt", error);
		}
		// The changes that weren't saved go next to it.
		for (const auto& save : old) {
			if (!save.Automatic())
				continue;
			const auto found = In(save.place);
			const auto main = std::find_if(found.begin(), found.end(), [](const Save& one) { return !one.Automatic(); });
			const auto inside = main != found.end() ? main->file.parent_path() : Base(save.place.belongs.to) / std::filesystem::u8path(DefaultName(save.place));
			const auto file = inside / (std::string(AUTOMATIC) + ENDING);
			if (file == save.file)
				continue;
			auto copy = save;
			if (main != found.end() && !copy.from.empty())
				copy.from = main->name;
			if (!WriteFile(copy, file, false)) {
				ok = false;
				continue;
			}
			std::filesystem::rename(save.file, save.file.parent_path() / (std::string(AUTOMATIC) + " (2.52).txt"), error);
		}
		if (ok)
			ok = WriteLines(folder / UPGRADED, { "The saves of demos and folders are where version 2.53 has them." });
		return ok;
	}
}
