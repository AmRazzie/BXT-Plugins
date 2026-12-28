#include "log.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>

#include "plugins.hpp"

namespace debugger
{
	namespace fs = std::filesystem;

	std::string Now()
	{
		const auto now = std::time(nullptr);
		char text[32] = "";
		if (const auto local = std::localtime(&now))
			std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", local);
		return text;
	}

	bool LooksLikeError(const std::string& line)
	{
		static const char* const words[] = {
			"error", "warning", "couldn't", "could not", "can't", "cannot", "failed", "unable to", "not found", "invalid",
			"exception", "unknown command", "overflow",
		};
		const auto lower = Lower(line);
		return std::any_of(std::begin(words), std::end(words), [&](const char* word) { return lower.find(word) != std::string::npos; });
	}

	LogFiles::LogFiles(fs::path folder)
		: folder(std::move(folder))
		, thread(&LogFiles::Run, this)
	{
	}

	LogFiles::~LogFiles()
	{
		{
			const std::lock_guard<std::mutex> lock(mutex);
			stop = true;
		}
		changed.notify_one();
		thread.join();
	}

	void LogFiles::Write(const std::string& name, const std::string& text, size_t most_bytes)
	{
		// Only reached if the disk is stuck, or if something prints different errors all the time.
		constexpr size_t MOST_WAITING = 2000;
		{
			const std::lock_guard<std::mutex> lock(mutex);
			if (waiting.size() >= MOST_WAITING) {
				++left_out;
				return;
			}
			if (left_out > 0) {
				waiting.push_back({ name, Now() + "  " + std::to_string(left_out) + " entries were left out, because there were too many at once.\n", most_bytes });
				left_out = 0;
			}
			waiting.push_back({ name, text, most_bytes });
		}
		changed.notify_one();
	}

	bool LogFiles::Failed()
	{
		const std::lock_guard<std::mutex> lock(mutex);
		const bool result = failed;
		failed = false;
		return result;
	}

	void LogFiles::Run()
	{
		// Collects what comes at the same time, so that a file isn't opened for every line. It's short, because what is
		// still waiting is lost if the game crashes.
		constexpr auto COLLECT = std::chrono::milliseconds(200);

		std::unique_lock<std::mutex> lock(mutex);
		while (true) {
			changed.wait(lock, [&] { return stop || !waiting.empty(); });
			changed.wait_for(lock, COLLECT, [&] { return stop; });
			if (waiting.empty())
				return;

			const auto now = std::move(waiting);
			waiting.clear();
			lock.unlock();

			std::map<std::string, Text> files;
			bool ok = true;
			for (const auto& entry : now) {
				auto& file = files[entry.name];
				if (!file.text.empty() && file.text.size() + entry.text.size() > entry.most_bytes) {
					ok &= Append(entry.name, file.text, entry.most_bytes);
					file.text.clear();
				}
				file.text += entry.text;
				file.most_bytes = entry.most_bytes;
			}
			for (const auto& file : files)
				ok &= Append(file.first, file.second.text, file.second.most_bytes);

			lock.lock();
			failed |= !ok;
		}
	}

	bool LogFiles::Append(const std::string& name, const std::string& text, size_t most_bytes) const
	{
		std::error_code ec;
		fs::create_directories(folder, ec);
		const auto path = folder / fs::u8path(name + ".txt");
		const auto size = fs::file_size(path, ec);
		if (!ec && size > 0 && size + text.size() > most_bytes)
			// If another program has the file open, it grows a bit more, and this works the next time.
			fs::rename(path, folder / fs::u8path(name + "-old.txt"), ec);

		std::ofstream file(path, std::ios::binary | std::ios::app);
		file << text;
		file.close();
		return !file.fail();
	}

	bool Repeats::IsNew(const std::string& log, const std::string& error)
	{
		constexpr size_t MOST = 200;
		const auto it = counts.find({ log, error });
		if (it != counts.end()) {
			++it->second;
			return false;
		}
		if (counts.size() < MOST)
			counts[{ log, error }] = 0;
		return true;
	}

	std::map<std::string, std::string> Repeats::Finish()
	{
		std::map<std::string, std::string> lines;
		for (const auto& entry : counts)
			if (entry.second > 0)
				lines[entry.first.first] += "Happened " + std::to_string(entry.second) + (entry.second == 1 ? " more time: " : " more times: ")
					+ entry.first.second + '\n';
		counts.clear();
		return lines;
	}
}
