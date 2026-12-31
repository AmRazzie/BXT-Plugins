#include "filter.hpp"

#include <algorithm>
#include <sstream>

namespace hli::filter
{
	// There can be many of these, and what they think is rarely interesting.
	const char* const DEFAULTS = "monster_cockroach|monster_barnacle|monster_satchel|monster_turret|monster_miniturret|monster_sentry";

	namespace
	{
		constexpr char SEPARATOR = '|';

		std::vector<std::string> Split(const std::string& text)
		{
			std::vector<std::string> names;
			std::istringstream stream(text);
			for (std::string name; std::getline(stream, name, SEPARATOR);)
				if (!name.empty())
					names.push_back(name);
			return names;
		}

		void Save(const std::vector<std::string>& names)
		{
			// All of them are in one variable, so that they are remembered after restarting the game.
			std::string text;
			for (const auto& name : names)
				text += (text.empty() ? "" : std::string(1, SEPARATOR)) + name;
			Set(cvars.excluded, text);
		}

		std::vector<std::string>::iterator Find(std::vector<std::string>& names, const std::string& name)
		{
			return std::find_if(names.begin(), names.end(), [&](const auto& other) { return Lower(other) == Lower(name); });
		}
	}

	std::vector<std::string> Names()
	{
		return Split(Text(cvars.excluded));
	}

	bool Has(const std::string& name)
	{
		auto names = Names();
		return Find(names, name) != names.end();
	}

	bool Add(const std::string& name)
	{
		auto names = Names();
		if (Find(names, name) != names.end())
			return false;
		names.push_back(name);
		Save(names);
		return true;
	}

	bool Remove(const std::string& name)
	{
		auto names = Names();
		const auto found = Find(names, name);
		if (found == names.end())
			return false;
		names.erase(found);
		Save(names);
		return true;
	}

	void Clear()
	{
		Save({});
	}

	void AddDefaults()
	{
		for (const auto& name : Split(DEFAULTS))
			Add(name);
	}

	bool Valid(const std::string& name)
	{
		return !name.empty() && name.find(SEPARATOR) == std::string::npos;
	}

	bool Matches(const std::string& pattern, const std::string& name)
	{
		const auto wanted = Lower(pattern), text = Lower(name);
		size_t at = 0, in = 0, star = std::string::npos, star_in = 0;
		while (in < text.size()) {
			if (at < wanted.size() && wanted[at] == '*') {
				star = at++;
				star_in = in;
			} else if (at < wanted.size() && wanted[at] == text[in]) {
				++at;
				++in;
			} else if (star != std::string::npos) {
				// The star takes one more letter.
				at = star + 1;
				in = ++star_in;
			} else {
				return false;
			}
		}
		return wanted.find_first_not_of('*', at) == std::string::npos;
	}

	bool Matches(const std::string& pattern, std::initializer_list<std::string> names)
	{
		return std::any_of(names.begin(), names.end(), [&](const auto& name) { return !name.empty() && Matches(pattern, name); });
	}

	bool Excludes(std::initializer_list<std::string> names)
	{
		// This is asked for every monster in every frame, and the variable rarely changes.
		static std::string parsed_from;
		static std::vector<std::string> parsed;
		const auto value = Text(cvars.excluded);
		if (value != parsed_from) {
			parsed_from = value;
			parsed = Split(value);
		}
		return std::any_of(parsed.begin(), parsed.end(), [&](const auto& pattern) { return Matches(pattern, names); });
	}
}
