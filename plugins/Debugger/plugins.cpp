#include "plugins.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

namespace debugger
{
	namespace fs = std::filesystem;

	namespace
	{
		#ifdef _WIN32
		constexpr char LIBRARY_NAME[] = "plugin.dll";
		#else
		constexpr char LIBRARY_NAME[] = "plugin.so";
		#endif

		// Reads numbers and text from a file in memory, and never outside of it.
		struct Bytes
		{
			const std::string& data;

			template<typename T>
			T Get(size_t offset) const
			{
				T value = 0;
				if (offset <= data.size() && data.size() - offset >= sizeof(T))
					std::memcpy(&value, data.data() + offset, sizeof(T));
				return value;
			}
			std::string Text(size_t offset) const
			{
				std::string text;
				while (offset < data.size() && data[offset] && text.size() < 256)
					text += data[offset++];
				return text;
			}
		};

		bool IsNameCharacter(char c)
		{
			return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
		}

		bool HasName(const std::string& lower, const std::string& name)
		{
			for (auto at = lower.find(name); at != std::string::npos; at = lower.find(name, at + 1)) {
				const auto end = at + name.size();
				if ((at == 0 || !IsNameCharacter(lower[at - 1])) && (end == lower.size() || !IsNameCharacter(lower[end])))
					return true;
			}
			return false;
		}

		size_t Distance(const std::string& a, const std::string& b)
		{
			std::vector<size_t> row(b.size() + 1);
			for (size_t j = 0; j <= b.size(); ++j)
				row[j] = j;
			for (size_t i = 1; i <= a.size(); ++i) {
				auto diagonal = row[0];
				row[0] = i;
				for (size_t j = 1; j <= b.size(); ++j) {
					const auto above = row[j];
					row[j] = std::min({ above + 1, row[j - 1] + 1, diagonal + (a[i - 1] != b[j - 1]) });
					diagonal = above;
				}
			}
			return row[b.size()];
		}
	}

	std::string Lower(std::string text)
	{
		std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
			return static_cast<char>(std::tolower(c));
		});
		return text;
	}

	bool ReadWhole(const fs::path& file, std::string& contents)
	{
		std::ifstream in(file, std::ios::binary);
		if (!in)
			return false;
		std::ostringstream out;
		out << in.rdbuf();
		contents = out.str();
		return !in.bad();
	}

	Library ReadLibrary(const fs::path& file)
	{
		Library library;
		std::string contents;
		if (!ReadWhole(file, contents) || contents.compare(0, 2, "MZ") != 0)
			return library;

		const Bytes bytes{ contents };
		const size_t header = bytes.Get<uint32_t>(0x3C);
		if (bytes.Get<uint32_t>(header) != 0x4550) // "PE"
			return library;
		library.readable = true;
		library.is_32_bit = bytes.Get<uint16_t>(header + 4) == 0x14C;
		// Everything below is at other places in 64-bit files, and those can't be loaded anyway.
		if (!library.is_32_bit)
			return library;

		const size_t optional = header + 24;
		const size_t sections = optional + bytes.Get<uint16_t>(header + 20);
		const auto count = bytes.Get<uint16_t>(header + 6);
		const auto in_file = [&](uint32_t address) -> size_t {
			for (size_t i = 0; i < count; ++i) {
				const auto section = sections + i * 40;
				const auto start = bytes.Get<uint32_t>(section + 12);
				if (address >= start && address - start < bytes.Get<uint32_t>(section + 16))
					return size_t(address - start) + bytes.Get<uint32_t>(section + 20);
			}
			return contents.size();
		};

		if (const auto exports = bytes.Get<uint32_t>(optional + 96)) {
			const auto table = in_file(exports);
			const auto names = in_file(bytes.Get<uint32_t>(table + 32));
			const auto name_count = std::min<uint32_t>(bytes.Get<uint32_t>(table + 24), 0x10000);
			for (uint32_t i = 0; i < name_count && !library.has_main; ++i)
				library.has_main = bytes.Text(in_file(bytes.Get<uint32_t>(names + i * 4))) == "bxt_plugin_main";
		}
		if (const auto imports = bytes.Get<uint32_t>(optional + 104)) {
			constexpr size_t MOST = 512;
			auto entry = in_file(imports);
			for (size_t i = 0; i < MOST; ++i, entry += 20) {
				const auto name = bytes.Get<uint32_t>(entry + 12);
				if (!name)
					break;
				library.needs.push_back(bytes.Text(in_file(name)));
			}
		}
		return library;
	}

	std::vector<std::string> PluginFolder::Names() const
	{
		std::vector<std::string> names;
		std::error_code ec;
		for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
			std::error_code type_ec;
			const auto name = it->path().filename().u8string();
			if (it->is_directory(type_ec) && name[0] != '.')
				names.push_back(name);
		}
		std::sort(names.begin(), names.end());
		return names;
	}

	bool PluginFolder::Exists(const std::string& plugin) const
	{
		const auto names = Names();
		return std::any_of(names.begin(), names.end(), [&](const std::string& name) { return Lower(name) == Lower(plugin); });
	}

	std::string PluginFolder::Author(const std::string& plugin) const
	{
		std::string json;
		if (!ReadWhole(folder / fs::u8path(plugin) / "plugin.json", json))
			return "";
		// Enough for the simple files that plugins have.
		auto at = json.find("\"author\"");
		if (at == std::string::npos || (at = json.find(':', at)) == std::string::npos
			|| (at = json.find_first_not_of(" \t\r\n", at + 1)) == std::string::npos || json[at] != '"')
			return "";
		const auto end = json.find('"', at + 1);
		return end == std::string::npos ? "" : json.substr(at + 1, std::min<size_t>(end - at - 1, 64));
	}

	std::string PluginFolder::SourceLine(const std::string& plugin, const std::string& file, int line) const
	{
		std::ifstream in(folder / fs::u8path(plugin) / fs::u8path(file), std::ios::binary);
		std::string text;
		for (int i = 0; i < line; ++i)
			if (!std::getline(in, text))
				return "";
		const auto start = text.find_first_not_of(" \t\r");
		if (start == std::string::npos)
			return "";
		text = text.substr(start, text.find_last_not_of(" \t\r") - start + 1);
		constexpr size_t LONGEST = 120;
		return text.size() > LONGEST ? text.substr(0, LONGEST) + "..." : text;
	}

	Library PluginFolder::PluginLibrary(const std::string& plugin) const
	{
		return ReadLibrary(folder / fs::u8path(plugin) / "plugin.dll");
	}

	std::vector<std::string> PluginFolder::MissingLibraries(const std::string& plugin) const
	{
		std::vector<std::string> missing;
		#ifdef _WIN32
		for (const auto& name : PluginLibrary(plugin).needs) {
			// Windows itself has these, and they aren't real files.
			if (Lower(name).compare(0, 7, "api-ms-") == 0 || Lower(name).compare(0, 7, "ext-ms-") == 0)
				continue;
			std::error_code ec;
			if (fs::exists(folder / fs::u8path(plugin) / name, ec) || GetModuleHandleA(name.c_str()))
				continue;
			// Only looks for the file, and doesn't run anything from it.
			if (const auto module = LoadLibraryExA(name.c_str(), NULL, LOAD_LIBRARY_AS_DATAFILE))
				FreeLibrary(module);
			else
				missing.push_back(name);
		}
		#endif
		return missing;
	}

	std::string PluginFolder::FindName(const std::string& name) const
	{
		const auto lower = Lower(name);
		if (lower.empty())
			return "";
		for (const auto& plugin : Names()) {
			std::error_code ec;
			fs::recursive_directory_iterator it(folder / fs::u8path(plugin), ec), end;
			for (; !ec && it != end; it.increment(ec)) {
				if (it.depth() > 3)
					it.disable_recursion_pending();
				const auto& path = it->path();
				std::string contents;
				if ((path.extension() == ".lua" || path.filename() == LIBRARY_NAME) && ReadWhole(path, contents)
					&& HasName(Lower(std::move(contents)), lower))
					return plugin;
			}
		}
		return "";
	}

	std::string PluginFolder::Similar(const std::string& plugin) const
	{
		std::string best;
		size_t distance = std::max<size_t>(2, plugin.size() / 3) + 1;
		for (const auto& name : Names()) {
			const auto now = Distance(Lower(plugin), Lower(name));
			if (now < distance) {
				distance = now;
				best = name;
			}
		}
		return best;
	}
}
