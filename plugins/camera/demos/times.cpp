#include "times.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace camera
{
	namespace
	{
		constexpr size_t HEADER_SIZE = 544, PROTOCOL = 12, PARTS = 540;
		// What's before the message: the view, with the time in the level, and the numbers of the packets.
		constexpr size_t MESSAGE_START = 464, VIEW_TIME = 68;
		constexpr size_t LONGEST_MESSAGE = 1 << 20;
		constexpr double MOMENT = 0.1;
		constexpr char SVC_SERVERINFO = 11;

		template<typename T>
		T Value(const char* data)
		{
			T value;
			std::memcpy(&value, data, sizeof(value));
			return value;
		}

		// The name of the map if the message starts a level.
		std::string NewMap(const std::vector<char>& message, const char* protocol)
		{
			// Two numbers, the checksums of the map and the client, and three small numbers are before the texts.
			constexpr size_t TEXTS = 1 + 4 + 4 + 4 + 16 + 3;
			const char start[] = { SVC_SERVERINFO, protocol[0], protocol[1], protocol[2], protocol[3] };
			for (auto it = message.begin(); (it = std::search(it, message.end(), std::begin(start), std::end(start))) != message.end(); ++it) {
				if (message.end() - it < static_cast<std::ptrdiff_t>(TEXTS))
					break;
				// The folder of the game, the name of the server, and the map.
				auto text = it + TEXTS;
				for (int i = 0; i < 2 && text != message.end(); ++i) {
					text = std::find(text, message.end(), '\0');
					if (text != message.end())
						++text;
				}
				const std::string map(text, std::find(text, message.end(), '\0'));
				const std::string before = "maps/", after = ".bsp";
				if (map.size() > before.size() + after.size() && map.size() < 64 && map.compare(0, before.size(), before) == 0
					&& map.compare(map.size() - after.size(), after.size(), after) == 0)
					return map.substr(before.size(), map.size() - before.size() - after.size());
			}
			return "";
		}
	}

	std::string TimeText(double seconds)
	{
		const int whole = static_cast<int>(seconds);
		char text[32];
		std::snprintf(text, sizeof(text), "%d:%02d", whole / 60, whole % 60);
		return text;
	}

	double ReadTime(const std::string& text)
	{
		const auto colon = text.find(':');
		const auto number = [](const std::string& part) {
			char* end = nullptr;
			const double value = part.empty() || !(std::isdigit(static_cast<unsigned char>(part[0])) || part[0] == '.') ? -1 : std::strtod(part.c_str(), &end);
			return value >= 0 && value < 1000000 && !*end ? value : -1;
		};
		const double seconds = number(colon == std::string::npos ? text : text.substr(colon + 1));
		const double minutes = colon == std::string::npos ? 0 : number(text.substr(0, colon));
		return seconds < 0 || minutes < 0 ? -1 : minutes * 60 + seconds;
	}

	bool DemoTimes::Open(const std::filesystem::path& path)
	{
		*this = DemoTimes();
		file.open(path, std::ios::binary);
		char header[HEADER_SIZE];
		if (!file.read(header, sizeof(header)) || std::memcmp(header, "HLDEMO", 6) != 0) {
			file.close();
			return false;
		}
		std::memcpy(protocol, header + PROTOCOL, sizeof(protocol));
		position = sizeof(header);
		// The list of the parts is at the end, if the recording was finished.
		const auto parts = Value<int32_t>(header + PARTS);
		end = parts > static_cast<int32_t>(HEADER_SIZE) ? parts : static_cast<size_t>(-1);
		done = false;
		return true;
	}

	void DemoTimes::Read(size_t bytes)
	{
		const size_t stop = position + bytes;
		while (!done && position < stop) {
			if (position < end && ReadFrame())
				continue;
			done = true;
			length = part_start + last;
			file.close();
			message = {};
		}
	}

	void DemoTimes::ReadAll()
	{
		while (!done)
			Read(1 << 30);
	}

	bool DemoTimes::Skip(size_t size)
	{
		message.resize(size);
		position += size;
		return size == 0 || static_cast<bool>(file.read(message.data(), size));
	}

	// Returns false at the end, and if the file is broken.
	bool DemoTimes::ReadFrame()
	{
		enum { LOADING_MESSAGE, MESSAGE, START, COMMAND, CLIENT_DATA, END, EVENT, WEAPON_ANIMATION, SOUND, BUFFER };
		constexpr size_t FRAME_START = 9;
		if (!Skip(FRAME_START))
			return false;
		const int type = message[0];
		const double time = Value<float>(&message[1]);
		const auto sized = [&] {
			const auto size = Value<int32_t>(&message[message.size() - 4]);
			return size >= 0 && size <= static_cast<int32_t>(LONGEST_MESSAGE) && Skip(size);
		};
		// The time while loading is another one.
		if (part > 0 && time > last && time < 1000000)
			last = time;
		switch (type) {
		case LOADING_MESSAGE:
		case MESSAGE:
			if (!Skip(MESSAGE_START + 4))
				return false;
			in_level = Value<float>(&message[VIEW_TIME]);
			if (!sized())
				return false;
			ReadMessage(part_start + last);
			return true;
		case START: return true;
		case COMMAND: return Skip(64);
		case CLIENT_DATA: return Skip(32);
		case END:
			part_start += last;
			last = 0;
			++part;
			return true;
		case EVENT: return Skip(84);
		case WEAPON_ANIMATION: return Skip(8);
		case SOUND: return Skip(8) && sized() && Skip(16);
		case BUFFER: return Skip(4) && sized();
		default: return false;
		}
	}

	void DemoTimes::ReadMessage(double time)
	{
		const auto map = NewMap(message, protocol);
		if (!map.empty()) {
			levels.push_back({ map, time, {} });
			old_time = in_level;
			return;
		}
		// After loading, it's still the time from the level before for some messages.
		if (part == 0 || levels.empty() || !(in_level > 0) || in_level == old_time)
			return;
		old_time = 0;
		auto& moments = levels.back().moments;
		while (!moments.empty() && moments.back().second > in_level)
			moments.pop_back();
		if (moments.empty() || time >= moments.back().first + MOMENT)
			moments.emplace_back(time, in_level);
	}

	double DemoTimes::InDemo(size_t level, double time) const
	{
		const auto& moments = levels[level].moments;
		const auto after = std::lower_bound(moments.begin(), moments.end(), time, [](const auto& moment, double time) { return moment.second < time; });
		if (after == moments.begin())
			return moments.empty() || time < after->second ? levels[level].start : after->first;
		const auto before = after - 1;
		if (after == moments.end()) {
			const double next = level + 1 < levels.size() ? levels[level + 1].start : length;
			return std::max(before->first, std::min(before->first + time - before->second, next));
		}
		return before->first + (after->first - before->first) * (time - before->second) / (after->second - before->second);
	}

	size_t DemoTimes::LevelAt(double time) const
	{
		size_t level = 0;
		while (level + 1 < levels.size() && levels[level + 1].start <= time)
			++level;
		return level;
	}

	double DemoTimes::InLevel(size_t level, double time) const
	{
		const auto& moments = levels[level].moments;
		const auto after = std::lower_bound(moments.begin(), moments.end(), time, [](const auto& moment, double time) { return moment.first < time; });
		if (after == moments.begin())
			return moments.empty() ? 0 : after->second;
		const auto before = after - 1;
		if (after == moments.end())
			return before->second;
		return before->second + (after->second - before->second) * (time - before->first) / (after->first - before->first);
	}

	size_t DemoTimes::Find(const std::string& map, size_t guess, double time) const
	{
		if (guess < levels.size() && levels[guess].map == map)
			return guess;
		for (size_t i = 0; i < levels.size(); ++i) {
			const auto& level = levels[i];
			if (level.map == map && !level.moments.empty() && time >= level.moments.front().second - 1 && time <= level.moments.back().second + 1)
				return i;
		}
		return levels.size();
	}
}
