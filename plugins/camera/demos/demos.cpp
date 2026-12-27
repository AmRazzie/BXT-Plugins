#include "demos.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>

#include "saved.hpp"

namespace camera
{
	namespace
	{
		template<typename T>
		T Read(const char* data)
		{
			T value;
			std::memcpy(&value, data, sizeof(value));
			return value;
		}

		// The start of the file has the first map, and where the list of the parts of the demo is.
		void ReadDemo(const std::filesystem::path& path, DemoFile& demo)
		{
			constexpr size_t MAP = 16, MAP_SIZE = 260, PARTS = 540, HEADER_SIZE = 544;
			constexpr size_t PART_SIZE = 92, PART_SECONDS = 76;
			constexpr int32_t MOST_PARTS = 1024;
			std::ifstream file(path, std::ios::binary);
			char header[HEADER_SIZE];
			if (!file.read(header, sizeof(header)) || std::memcmp(header, "HLDEMO", 6) != 0)
				return;
			demo.map.assign(header + MAP, strnlen(header + MAP, MAP_SIZE));
			if (demo.map.size() > 64 || !SavedCameras::ValidName(demo.map))
				demo.map.clear();

			char count[4];
			const auto parts = Read<int32_t>(header + PARTS);
			if (parts < static_cast<int32_t>(HEADER_SIZE) || !file.seekg(parts) || !file.read(count, sizeof(count)))
				return;
			double seconds = 0;
			for (int32_t i = 0; i < std::min(Read<int32_t>(count), MOST_PARTS); ++i) {
				char part[PART_SIZE];
				if (!file.read(part, sizeof(part)))
					return;
				const auto length = Read<float>(part + PART_SECONDS);
				if (length > 0 && length < 1000000)
					seconds += length;
			}
			demo.seconds = seconds;
		}

		constexpr int MOST_FOLDERS = 8; // Inside of each other.

		// Others can't be written in a command.
		bool GoodName(const std::string& name)
		{
			return !name.empty() && std::none_of(name.begin(), name.end(), [](unsigned char letter) {
				return letter < ' ' || letter > '~' || letter == '"' || letter == ';';
			});
		}

		void Find(const std::filesystem::path& folder, const std::string& prefix, int depth, std::vector<DemoFile>& demos)
		{
			std::error_code error;
			for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
				std::error_code ignored;
				if (it->is_directory(ignored)) {
					const auto name = it->path().filename().u8string();
					if (depth < MOST_FOLDERS && GoodName(name) && !it->is_symlink(ignored))
						Find(it->path(), prefix + name + '/', depth + 1, demos);
					continue;
				}
				const auto name = it->path().stem().u8string();
				if (!SameName(it->path().extension().u8string(), ".dem") || !GoodName(name) || !it->is_regular_file(ignored))
					continue;
				DemoFile demo;
				demo.name = prefix + name;
				demo.time = it->last_write_time(ignored);
				ReadDemo(it->path(), demo);
				demos.push_back(std::move(demo));
			}
		}

		// "run_2" is before "run_10", and big letters don't matter.
		bool NameBefore(const std::string& a, const std::string& b)
		{
			const auto digit = [](const std::string& text, size_t at) { return at < text.size() && std::isdigit(static_cast<unsigned char>(text[at])); };
			// The number without zeros in front, and what's after it.
			const auto number = [&](const std::string& text, size_t& at) {
				while (digit(text, at) && text[at] == '0')
					++at;
				const auto start = at;
				while (digit(text, at))
					++at;
				return text.substr(start, at - start);
			};
			size_t i = 0, j = 0;
			while (i < a.size() && j < b.size()) {
				if (digit(a, i) && digit(b, j)) {
					const auto first = number(a, i), second = number(b, j);
					if (first.size() != second.size())
						return first.size() < second.size();
					if (first != second)
						return first < second;
					continue;
				}
				const int first = std::tolower(static_cast<unsigned char>(a[i++])), second = std::tolower(static_cast<unsigned char>(b[j++]));
				if (first != second)
					return first < second;
			}
			if (a.size() - i != b.size() - j)
				return a.size() - i < b.size() - j;
			return a < b;
		}

		void AddFolder(const std::vector<DemoFile>& demos, const std::set<std::string>& open, const std::string& prefix, int depth,
			bool reverse_folders, std::vector<DemoRow>& rows)
		{
			const auto before = [&](const std::string& a, const std::string& b) { return reverse_folders ? NameBefore(b, a) : NameBefore(a, b); };
			std::map<std::string, int, decltype(before)> folders(before);
			std::vector<DemoRow> files;
			for (const auto& demo : demos) {
				if (demo.name.compare(0, prefix.size(), prefix) != 0)
					continue;
				const auto end = demo.name.find('/', prefix.size());
				if (end == std::string::npos)
					files.push_back({ demo.name.substr(prefix.size()), demo.name, depth, 0, &demo });
				else
					++folders[demo.name.substr(prefix.size(), end - prefix.size())];
			}
			for (const auto& folder : folders) {
				const auto path = prefix + folder.first;
				rows.push_back({ folder.first, path, depth, folder.second, nullptr });
				if (open.count(path))
					AddFolder(demos, open, path + '/', depth + 1, reverse_folders, rows);
			}
			rows.insert(rows.end(), files.begin(), files.end());
		}
	}

	std::time_t DemoFile::Time() const
	{
		// The clock of files is a different one.
		using namespace std::chrono;
		return system_clock::to_time_t(system_clock::now() + duration_cast<system_clock::duration>(time - std::filesystem::file_time_type::clock::now()));
	}

	std::string DayText(std::time_t day, std::time_t now)
	{
		const char* const months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
		const auto local = [](std::time_t time) {
			const auto result = std::localtime(&time);
			return result ? *result : std::tm{};
		};
		const auto date = local(day), today = local(now);
		const auto same = [&](const std::tm& other) { return date.tm_year == other.tm_year && date.tm_yday == other.tm_yday; };
		if (same(today))
			return "today";
		// Noon is always yesterday's, also when the clocks change.
		auto yesterday = today;
		yesterday.tm_hour = 12;
		if (same(local(std::mktime(&yesterday) - 24 * 60 * 60)))
			return "yesterday";
		const std::string month = months[date.tm_mon];
		return date.tm_year == today.tm_year ? std::to_string(date.tm_mday) + " " + month : month + " " + std::to_string(date.tm_year + 1900);
	}

	namespace
	{
		// In the same order as in DemoOrder::Column.
		const char* const ORDER_NAMES[] = { "name", "map", "length", "date" };
	}

	DemoOrder ReadOrder(const std::string& text)
	{
		DemoOrder order;
		order.reversed = !text.empty() && text[0] == '-';
		const auto column = std::find_if(std::begin(ORDER_NAMES), std::end(ORDER_NAMES), [&](const char* name) { return SameName(text.substr(order.reversed), name); });
		if (column == std::end(ORDER_NAMES))
			return {};
		order.column = static_cast<DemoOrder::Column>(column - std::begin(ORDER_NAMES));
		return order;
	}

	std::string OrderText(const DemoOrder& order)
	{
		return std::string(order.reversed ? "-" : "") + ORDER_NAMES[order.column];
	}

	void SortDemos(std::vector<DemoFile>& demos, const DemoOrder& order)
	{
		// Less than 0 if the first one comes first.
		const auto compare = [&](const DemoFile& a, const DemoFile& b) {
			switch (order.column) {
			case DemoOrder::NAME: return NameBefore(a.name, b.name) ? -1 : NameBefore(b.name, a.name) ? 1 : 0;
			case DemoOrder::MAP: return NameBefore(a.map, b.map) ? -1 : NameBefore(b.map, a.map) ? 1 : 0;
			case DemoOrder::LENGTH: return a.seconds > b.seconds ? -1 : a.seconds < b.seconds ? 1 : 0;
			default: return a.time > b.time ? -1 : a.time < b.time ? 1 : 0;
			}
		};
		std::sort(demos.begin(), demos.end(), [&](const DemoFile& a, const DemoFile& b) {
			const int result = compare(a, b);
			return result ? (order.reversed ? result > 0 : result < 0) : NameBefore(a.name, b.name);
		});
	}

	std::vector<DemoFile> FindDemos(const std::filesystem::path& folder)
	{
		std::vector<DemoFile> demos;
		Find(folder, "", 0, demos);
		SortDemos(demos, {});
		return demos;
	}

	std::vector<DemoRow> DemoTree(const std::vector<DemoFile>& demos, const std::set<std::string>& open, bool reverse_folders)
	{
		std::vector<DemoRow> rows;
		AddFolder(demos, open, "", 0, reverse_folders, rows);
		return rows;
	}

	std::vector<std::string> FolderDemos(std::vector<DemoFile> demos, const std::string& folder, const DemoOrder& order)
	{
		SortDemos(demos, order);
		std::set<std::string> open;
		for (const auto& demo : demos)
			for (auto end = demo.name.find('/'); end != std::string::npos; end = demo.name.find('/', end + 1))
				open.insert(demo.name.substr(0, end));
		std::string prefix;
		for (const auto& name : open)
			if (SameName(name, folder))
				prefix = name + '/';
		std::vector<DemoRow> rows;
		if (folder.empty() || !prefix.empty())
			AddFolder(demos, open, prefix, 0, order.column == DemoOrder::NAME && order.reversed, rows);
		std::vector<std::string> names;
		for (const auto& row : rows)
			if (row.file)
				names.push_back(row.path);
		return names;
	}
}
