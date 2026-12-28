#include "saves.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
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

		std::string Lower(std::string text)
		{
			for (auto& letter : text)
				letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
			return text;
		}

		// Windows doesn't allow everything in the names of files and folders.
		std::string Clean(std::string name)
		{
			for (auto& letter : name)
				// What isn't ASCII can come from the console, and then it isn't always UTF-8.
				if (letter < ' ' || letter > '~' || std::string("<>:\"/\\|?*").find(letter) != std::string::npos)
					letter = '_';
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

		void ReadDemoFolders(std::vector<Save>& all, const std::filesystem::path& folder, const std::string& name)
		{
			for (const auto& inside : Folders(folder)) {
				const auto own = (name.empty() ? "" : name + "/") + inside.filename().u8string();
				ReadFolder(all, inside, { { To::FOLDER, own == ALL_DEMOS ? "" : own }, "" });
				ReadDemoFolders(all, inside, own);
			}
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

		// The demo that the saves in this folder are for, or an empty text if there are none.
		std::string Owner(const std::filesystem::path& folder)
		{
			std::vector<Save> all;
			ReadFolder(all, folder, { { To::DEMO, folder.filename().u8string() }, "" });
			return all.empty() ? "" : all.front().place.belongs.owner;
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

	std::filesystem::path Saves::DemoFolder(const std::string& demo) const
	{
		const auto start = demo.rfind('/');
		const auto parent = start == std::string::npos ? "" : FileName(demo.substr(0, start));
		const auto numbered = [&](int number) {
			const auto behind = number == 0 ? "" : number == 1 && !parent.empty() ? " (" + parent + ")" : " (" + std::to_string(number + 1) + ")";
			return folder / "demos" / std::filesystem::u8path(Clean(FileName(demo) + behind));
		};
		std::error_code error;
		std::vector<std::filesystem::path> folders;
		for (int number = 0; folders.empty() || std::filesystem::exists(folders.back(), error); ++number)
			folders.push_back(numbered(number));
		for (const auto& one : folders)
			if (SameName(Owner(one), demo))
				return one;
		// Otherwise it's one that nobody needs, for example from a demo that is in another folder now.
		for (const auto& one : folders) {
			const auto owner = Owner(one);
			if (!owner.empty() && std::filesystem::exists(demo_file(owner), error))
				continue;
			const auto copy = one / std::filesystem::u8path(Clean(FileName(demo)) + ".dem");
			std::error_code no_copy, no_demo;
			const auto size = std::filesystem::file_size(copy, no_copy), own_size = std::filesystem::file_size(demo_file(demo), no_demo);
			if (no_copy || no_demo || size == own_size)
				return one;
		}
		return folders.back();
	}

	std::filesystem::path Saves::FolderOf(const SavePlace& place) const
	{
		switch (place.belongs.to) {
		case To::DEMO:
			return DemoFolder(place.belongs.owner);
		case To::FOLDER: {
			auto path = folder / "folders";
			std::istringstream names(place.belongs.owner.empty() ? ALL_DEMOS : place.belongs.owner);
			for (std::string name; std::getline(names, name, '/');)
				path /= std::filesystem::u8path(Clean(name));
			return path;
		}
		default:
			return folder / "maps" / std::filesystem::u8path(Clean(place.map));
		}
	}

	std::vector<Save> Saves::In(const SavePlace& place) const
	{
		std::vector<Save> all;
		ReadFolder(all, FolderOf(place), place);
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
		for (const auto& demo : Folders(folder / "demos"))
			ReadFolder(all, demo, { { To::DEMO, demo.filename().u8string() }, "" });
		ReadDemoFolders(all, folder / "folders", "");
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
		if (!WriteFile(save, FolderOf(save.place) / std::filesystem::u8path(save.name + ENDING), false))
			return false;
		bool ok = true;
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
		std::filesystem::rename(save.file, save.file.parent_path() / std::filesystem::u8path(name + ENDING), error);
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
		const auto old_folder = DemoFolder(old_demo);
		if (!SameName(Owner(old_folder), old_demo))
			return true;
		std::error_code error;
		const auto old_copy = DemoCopy(old_demo);
		if (std::filesystem::exists(old_copy, error)) {
			std::filesystem::rename(old_copy, old_folder / std::filesystem::u8path(Clean(FileName(new_demo)) + ".dem"), error);
			if (error)
				return false;
		}
		// While they are still for the old one.
		const auto new_folder = DemoFolder(new_demo);
		if (new_folder != old_folder) {
			std::filesystem::rename(old_folder, new_folder, error);
			if (error)
				return false;
		}
		std::vector<Save> all;
		ReadFolder(all, new_folder, { { To::DEMO, old_demo }, "" });
		bool ok = true;
		for (auto& save : all) {
			save.place.belongs.owner = new_demo;
			ok = WriteFile(save, save.file, true) && ok;
		}
		return ok;
	}

	std::filesystem::path Saves::DemoCopy(const std::string& demo) const
	{
		return DemoFolder(demo) / std::filesystem::u8path(Clean(FileName(demo)) + ".dem");
	}

	bool Saves::DemoFound(const std::string& demo) const
	{
		std::error_code error;
		return std::filesystem::exists(demo_file(demo), error);
	}

	bool Saves::CopyDemo(const std::string& demo) const
	{
		const auto copy = DemoCopy(demo);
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
				all.push_back({ place, "Cameras" });
				save = all.end() - 1;
			}
			save->cameras.push_back(camera);
		}
		bool ok = true;
		for (const auto& save : all)
			ok = Write(save) && ok;
		return ok;
	}
}
