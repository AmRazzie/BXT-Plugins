#include "filters.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <utility>

namespace console
{
	namespace
	{
		bool SameLetter(unsigned char a, unsigned char b)
		{
			return std::tolower(a) == std::tolower(b);
		}

		// A filter without any text would hide everything.
		bool Valid(const std::string& text)
		{
			return std::none_of(text.begin(), text.end(), [](unsigned char c) { return c < ' '; })
				&& std::any_of(text.begin(), text.end(), [](char c) { return c != ' ' && c != '*'; });
		}
	}

	bool Matches(const std::string& line, const std::string& filter)
	{
		auto position = line.begin();
		for (size_t start = 0; start <= filter.size();) {
			const auto end = std::min(filter.find('*', start), filter.size());
			const auto part = filter.begin() + start;
			const auto found = std::search(position, line.end(), part, filter.begin() + end, SameLetter);
			if (found == line.end() && end != start)
				return false;
			position = found + (end - start);
			start = end + 1;
		}
		return true;
	}

	Filters::Filters(std::filesystem::path path)
		: path(std::move(path))
	{
		std::error_code error;
		const bool exists = std::filesystem::exists(this->path, error);
		std::ifstream file(this->path);
		// Don't replace the file later if it can't be read now.
		readable = !error && (!exists || file);
		for (std::string line; std::getline(file, line);) {
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			if (Valid(line) && Find(line) == filters.end())
				filters.push_back({ line });
		}
	}

	std::vector<Filter>::iterator Filters::Find(const std::string& text)
	{
		return std::find_if(filters.begin(), filters.end(), [&](const Filter& filter) {
			return std::equal(filter.text.begin(), filter.text.end(), text.begin(), text.end(), SameLetter);
		});
	}

	Filters::Result Filters::Add(const std::string& text)
	{
		if (!Valid(text))
			return Result::INVALID;
		if (Find(text) != filters.end())
			return Result::EXISTS;
		filters.push_back({ text });
		return Save();
	}

	Filters::Result Filters::Remove(const std::string& which, std::string& removed)
	{
		auto it = filters.end();
		const bool number = !which.empty() && which.size() < 6
			&& std::all_of(which.begin(), which.end(), [](unsigned char c) { return std::isdigit(c); });
		if (number) {
			const auto index = std::stoul(which);
			if (index >= 1 && index <= filters.size())
				it = filters.begin() + (index - 1);
		}
		if (it == filters.end())
			it = Find(which);
		if (it == filters.end())
			return Result::NOT_FOUND;
		removed = it->text;
		filters.erase(it);
		return Save();
	}

	Filters::Result Filters::Clear()
	{
		filters.clear();
		return Save();
	}

	bool Filters::Hides(const std::string& line)
	{
		for (auto& filter : filters) {
			if (Matches(line, filter.text)) {
				++filter.hidden;
				return true;
			}
		}
		return false;
	}

	Filters::Result Filters::Save() const
	{
		if (!readable)
			return Result::NOT_SAVED;

		// The old file stays if something goes wrong in the middle.
		std::error_code error;
		auto temporary = path;
		temporary += ".tmp";
		{
			std::ofstream file(temporary);
			for (const auto& filter : filters)
				file << filter.text << '\n';
			file.close();
			if (!file) {
				std::filesystem::remove(temporary, error);
				return Result::NOT_SAVED;
			}
		}
		std::filesystem::rename(temporary, path, error);
		return error ? Result::NOT_SAVED : Result::OK;
	}
}
