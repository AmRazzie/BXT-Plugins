#include "demos.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>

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
	}

	std::vector<DemoFile> FindDemos(const std::filesystem::path& folder)
	{
		std::vector<DemoFile> demos;
		std::error_code error;
		for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
			std::error_code ignored;
			if (!it->is_regular_file(ignored) || !SameName(it->path().extension().u8string(), ".dem"))
				continue;
			DemoFile demo;
			demo.name = it->path().stem().u8string();
			// Others can't be written in a command.
			if (demo.name.empty() || std::any_of(demo.name.begin(), demo.name.end(), [](unsigned char letter) {
				return letter < ' ' || letter > '~' || letter == '"' || letter == ';';
			}))
				continue;
			demo.time = it->last_write_time(ignored);
			ReadDemo(it->path(), demo);
			demos.push_back(std::move(demo));
		}
		std::sort(demos.begin(), demos.end(), [](const DemoFile& a, const DemoFile& b) {
			return a.time != b.time ? a.time > b.time : a.name < b.name;
		});
		return demos;
	}
}
