#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace console
{
	struct Filter
	{
		std::string text;
		// Lines that had it since the plugin was loaded.
		unsigned count = 0;
	};

	// Whether the filter's text is somewhere in the line. Upper and lower case are the same, and * is any text.
	bool Matches(const std::string& line, const std::string& filter);

	// The list of filters, which is also in a file with one filter on each line.
	class Filters
	{
	public:
		enum class Result
		{
			OK,
			NOT_SAVED, // The list was still changed.
			INVALID,
			EXISTS,
			NOT_FOUND,
		};

		explicit Filters(std::filesystem::path path);

		Result Add(const std::string& text);
		// The number in the list, starting from 1, or the text. Gives back the text of the removed filter.
		Result Remove(const std::string& which, std::string& removed);
		Result Clear();

		const std::vector<Filter>& All() const { return filters; }
		// Whether the line has the text of a filter. Also counts it for the first one that matches.
		bool Match(const std::string& line);

	private:
		std::vector<Filter>::iterator Find(const std::string& text);
		Result Save() const;

		std::filesystem::path path;
		std::vector<Filter> filters;
		bool readable = true;
	};
}
