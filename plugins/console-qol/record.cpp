#include "record.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <utility>

#include "filters.hpp"
#include "typed.hpp"

namespace console
{
	namespace
	{
		constexpr size_t MAX_LENGTH = 4096;

		std::string Format(const RecordedLine& line)
		{
			return '[' + line.moment.time + "] " + line.text + '\n';
		}
	}

	Moment Now()
	{
		const auto now = std::chrono::system_clock::now();
		const auto seconds = std::chrono::system_clock::to_time_t(now);
		const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
		std::tm local{};
		#ifdef _WIN32
		localtime_s(&local, &seconds);
		#else
		localtime_r(&seconds, &local);
		#endif

		char date[32], time[32], text[48];
		std::strftime(date, sizeof(date), "%Y-%m-%d", &local);
		std::strftime(time, sizeof(time), "%H:%M:%S", &local);
		snprintf(text, sizeof(text), "%s.%03d", time, static_cast<int>(milliseconds));
		return { date, text };
	}

	Record::Record(std::filesystem::path folder)
		: folder(std::move(folder))
	{
	}

	void Record::Print(const std::string& text)
	{
		for (const char c : text) {
			if (c == '\n' || waiting.size() >= MAX_LENGTH) {
				AddLine(waiting);
				waiting.clear();
			}
			// The others are for colors and sounds.
			if (static_cast<unsigned char>(c) >= ' ' || c == '\t')
				waiting += c;
		}
	}

	void Record::AddLine(const std::string& line)
	{
		// Older consoles print what the player types.
		if (!line.empty() && line[0] == ']' && IsPrivate(line))
			return;
		lines.push_back({ Now(), line });
		if (lines.size() > MAX_LINES)
			lines.pop_front();
		if (logging)
			Log(lines.back());
	}

	std::vector<const RecordedLine*> Record::Find(const std::string& text) const
	{
		std::vector<const RecordedLine*> found;
		for (const auto& line : lines)
			if (Matches(line.text, text))
				found.push_back(&line);
		return found;
	}

	std::filesystem::path Record::Save() const
	{
		std::error_code error;
		std::filesystem::create_directories(folder, error);
		const auto now = Now();
		auto time = now.time;
		std::replace(time.begin(), time.end(), ':', '-');
		std::replace(time.begin(), time.end(), '.', '-');
		const auto path = folder / ("saved-" + now.date + '-' + time + ".txt");
		std::ofstream file(path);
		for (const auto& line : lines)
			file << Format(line);
		file.close();
		return file ? path : std::filesystem::path();
	}

	void Record::SetLogging(bool value)
	{
		if (value == logging)
			return;
		logging = value;
		failed = told = unsaved = false;
		log.close();
		log.clear();
		log_date.clear();
	}

	void Record::Log(const RecordedLine& line)
	{
		if (failed)
			return;
		if (log_date != line.moment.date) {
			std::error_code error;
			std::filesystem::create_directories(folder, error);
			log.close();
			log.clear();
			log.open(folder / (line.moment.date + ".txt"), std::ios::app);
			log_date = line.moment.date;
		}
		log << Format(line);
		unsaved = true;
		failed = !log;
	}

	bool Record::Update()
	{
		if (unsaved) {
			log.flush();
			unsaved = false;
			failed = !log;
		}
		if (!failed || told)
			return true;
		told = true;
		return false;
	}
}
