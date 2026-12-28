#include "crash.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace debugger
{
	namespace
	{
		using Place = CrashInfo::Place;

		constexpr char SELF[] = "Debugger";
		constexpr char FOR_AUTHORS[] = "--- For the author ---";
		constexpr char AT_START[] = "Crashed at the start: ";

		struct Writer
		{
			char* out;
			size_t size;
			size_t length = 0;

			void Add(const char* format, ...)
			{
				if (length + 1 >= size)
					return;
				va_list arguments;
				va_start(arguments, format);
				const int added = vsnprintf(out + length, size - length, format, arguments);
				va_end(arguments);
				if (added > 0)
					length = std::min(length + added, size - 1);
			}
		};

		bool IsPlugin(const Place& place)
		{
			return (place.owner == Place::PLUGIN || place.owner == Place::UNLOADED_PLUGIN) && std::strcmp(place.name, SELF) != 0;
		}

		bool IsGame(const Place& place)
		{
			return place.owner == Place::BXT || place.owner == Place::ENGINE || place.owner == Place::CLIENT || place.owner == Place::SERVER;
		}

		// The plugin that's the closest to the crash, or null.
		const Place* FindPlugin(const CrashInfo& crash)
		{
			const auto end = crash.places + crash.count;
			const auto it = std::find_if(crash.places, end, IsPlugin);
			return it == end ? nullptr : it;
		}

		const char* Name(const Place& place)
		{
			switch (place.owner) {
			case Place::PLUGIN:
			case Place::UNLOADED_PLUGIN:
			case Place::OTHER_FILE: return place.name;
			case Place::BXT: return "Bunnymod XT";
			case Place::ENGINE: return "engine";
			case Place::CLIENT: return "client";
			case Place::SERVER: return "server";
			default: return "unknown";
			}
		}

		void WriteCause(const CrashInfo& crash, Writer& w)
		{
			// Small addresses come from a pointer to nothing, plus the position of what was wanted from it.
			const bool nothing = crash.address < 0x10000;
			// Most things are at a multiple of 4, so otherwise the pointer itself had a wrong value.
			const bool wrong = nothing && crash.address % 4 != 0;
			switch (crash.kind) {
			case CrashInfo::READ:
			case CrashInfo::WRITE:
				w.Add(wrong ? "It tried to %s something that's missing or that the game had already removed.\n"
					: nothing ? "It tried to %s something that doesn't exist (a null pointer).\n"
					: "It tried to %s memory that isn't there. Usually it kept something that the game had already removed.\n",
					crash.kind == CrashInfo::READ ? "use" : "change");
				break;
			case CrashInfo::EXECUTE:
				w.Add(nothing ? "It called a function that doesn't exist (a null pointer).\n"
					: "It called a function at a place where there's no code.\n");
				break;
			case CrashInfo::STACK_OVERFLOW:
				w.Add("A function called itself again and again without an end.\n");
				break;
			case CrashInfo::DIVISION:
				w.Add("It divided a number by zero.\n");
				break;
			case CrashInfo::BAD_INSTRUCTION:
				w.Add("It ran something that isn't code. A function may have been changed the wrong way.\n");
				break;
			case CrashInfo::CPP_EXCEPTION:
				w.Add("It reported an error (a C++ exception) that nothing handled.\n");
				break;
			default:
				w.Add("Windows stopped it with the error 0x%08X.\n", static_cast<unsigned>(crash.code));
			}
		}
	}

	const Place* FindCulprit(const CrashInfo& crash)
	{
		// The game often crashes in its own code because of what a plugin gave it. But when more of the game's functions
		// are in between, the plugin may only be there because it's in the calls of every frame.
		const auto plugin = FindPlugin(crash);
		if (plugin) {
			constexpr auto MOST_BETWEEN = 2;
			if (std::count_if(&crash.places[0], plugin, IsGame) <= MOST_BETWEEN)
				return plugin;
		}
		for (size_t i = 0; i < crash.count; ++i)
			if (crash.places[i].owner != Place::UNKNOWN && !IsPlugin(crash.places[i]))
				return &crash.places[i];
		return nullptr;
	}

	size_t WriteCrash(const CrashInfo& crash, char* out, size_t size)
	{
		Writer w{ out, size };
		const auto culprit = crash.deleted_weapon ? nullptr : FindCulprit(crash);
		const bool sure = culprit == &crash.places[0];
		const auto plugin = FindPlugin(crash);
		const auto owner = culprit ? culprit->owner : Place::UNKNOWN;

		w.Add("The game crashed on %s.\n", crash.time);
		if (*crash.game)
			w.Add("  Game: %s\n", crash.game);
		w.Add("  Where: ");
		if (crash.deleted_weapon)
			w.Add("In the game itself, when it used the weapon in your hands.\n");
		else switch (owner) {
		case Place::PLUGIN:
			w.Add(sure ? "In the plugin \"%s\".\n" : "Not in a plugin itself, but the plugin \"%s\" was probably running, so it's the most likely cause.\n",
				culprit->name);
			break;
		case Place::UNLOADED_PLUGIN:
			w.Add("In the plugin \"%s\", after it was unloaded.\n", culprit->name);
			break;
		case Place::BXT:
			w.Add("In Bunnymod XT itself.");
			break;
		case Place::ENGINE:
		case Place::CLIENT:
		case Place::SERVER:
			w.Add("In the game's %s.", Name(*culprit));
			break;
		case Place::OTHER_FILE:
			w.Add("In %s, which belongs to Windows, a driver or another program.", culprit->name);
			break;
		default:
			w.Add("It couldn't be found out.");
		}
		if (!crash.deleted_weapon && owner != Place::PLUGIN && owner != Place::UNLOADED_PLUGIN) {
			if (plugin)
				w.Add(" The plugin \"%s\" ran some time before, but nothing shows that it's the cause.\n", plugin->name);
			else
				w.Add(" No DLL plugin was found in the crash.\n");
		}

		w.Add("  Why: ");
		if (crash.deleted_weapon)
			w.Add("Most likely a known bug of the game, not a plugin. If you pick up a weapon that you don't have yet while it's still falling, "
				"the game can delete it from your hands afterwards. It crashes when it uses that weapon again.\n");
		else if (owner == Place::UNLOADED_PLUGIN)
			w.Add("The game still used a function of the plugin, because the plugin didn't undo all its changes.\n");
		else
			WriteCause(crash, w);

		w.Add("  What to do: ");
		if (crash.deleted_weapon)
			w.Add("Let a new weapon land before you pick it up. If you didn't pick up a falling weapon, try the same with bxt_plugins_enable 0 "
				"to see if a plugin is the cause.\n");
		else if (owner == Place::PLUGIN)
			w.Add("Turn it off with %sunload %s and see if the crash is gone. Then send this file to its author.\n", crash.commands, culprit->name);
		else if (owner == Place::UNLOADED_PLUGIN)
			w.Add("Restart the game instead of unloading this plugin while playing, and send this file to its author. It has to undo "
				"its changes in BXT_EVENT_UNLOAD.\n");
		else
			w.Add("Try the same with bxt_plugins_enable 0. If it still crashes, the plugins aren't the cause.\n");
		if (crash.starting) {
			w.Add("  Good to know: It crashed while the game was starting. Plugins may be off the next time, to be safe. After turning off the plugin "
				"with the problem, turn them on again with bxt_plugins_enable 1.\n");
		}

		w.Add("\n%s\n", FOR_AUTHORS);
		if (crash.starting && owner == Place::PLUGIN)
			w.Add("%s%s\n", AT_START, culprit->name);
		w.Add("Error 0x%08X", static_cast<unsigned>(crash.code));
		if (crash.kind == CrashInfo::READ || crash.kind == CrashInfo::WRITE || crash.kind == CrashInfo::EXECUTE)
			w.Add(" at the address 0x%08X", static_cast<unsigned>(crash.address));
		w.Add("\n\nWhere it happened, and what called it. The later lines can be left over from earlier calls.\n");
		for (size_t i = 0; i < crash.count; ++i) {
			const auto& place = crash.places[i];
			if (place.owner == Place::UNKNOWN)
				w.Add("  0x%08X\n", static_cast<unsigned>(place.address));
			else
				w.Add("  %s%s + 0x%X\n", Name(place), place.owner == Place::UNLOADED_PLUGIN ? " (unloaded)" : "", static_cast<unsigned>(place.offset));
		}
		w.Add("\n%s\nThe last lines of the console:\n%s", crash.about, crash.lines);
		return w.length;
	}

	std::string CrashSummary(const std::string& report)
	{
		return report.substr(0, report.find("\n\n") == std::string::npos ? report.size() : report.find("\n\n") + 1);
	}

	std::string CrashedAtStart(const std::string& report)
	{
		// The console lines at the end can have any text, so it's only looked for right after the heading.
		const auto start = std::string(FOR_AUTHORS) + '\n' + AT_START;
		const auto at = report.find(start);
		if (at == std::string::npos)
			return "";
		const auto name = at + start.size();
		return report.substr(name, report.find('\n', name) - name);
	}
}
