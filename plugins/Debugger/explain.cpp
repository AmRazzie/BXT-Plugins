#include "explain.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace debugger
{
	namespace
	{
		std::string commands = NEW_COMMANDS;

		bool Has(const std::string& text, const char* part)
		{
			return text.find(part) != std::string::npos;
		}

		bool StartsWith(const std::string& text, const std::string& start)
		{
			return text.compare(0, start.size(), start) == 0;
		}

		bool EndsWith(const std::string& text, const std::string& end)
		{
			return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
		}

		// The text between two others, or empty. Without an end it's everything after the start.
		std::string Between(const std::string& text, const std::string& start, const std::string& end = "")
		{
			auto from = text.find(start);
			if (from == std::string::npos)
				return "";
			from += start.size();
			const auto to = end.empty() ? text.size() : text.find(end, from);
			return to == std::string::npos ? "" : text.substr(from, to - from);
		}

		std::string Quoted(const std::string& text)
		{
			return '"' + text + '"';
		}

		// "main.lua:12: message"
		bool SplitLocation(const std::string& error, std::string& file, int& line, std::string& message)
		{
			const auto name = error.find(".lua:");
			if (name == std::string::npos || error.find(' ') < name)
				return false;
			const auto number = name + 5;
			auto end = number;
			while (end < error.size() && std::isdigit(static_cast<unsigned char>(error[end])))
				++end;
			if (end == number || end - number > 7 || error.compare(end, 2, ": ") != 0)
				return false;
			file = error.substr(0, name + 4);
			line = std::atoi(error.c_str() + number);
			message = error.substr(end + 2);
			return true;
		}

		// A function that starts with "bxt." in the line and that the plugin system doesn't have, or empty.
		std::string UnknownFunction(const std::string& code)
		{
			static const std::vector<std::string> known = {
				"print", "run", "command", "cvar", "getcvar", "append_text", "date", "time", "map", "build", "timer",
				"player", "view", "angle_vectors", "plugin", "system", "api", "on", "to_screen", "entities", "entity",
				"player_entity", "trace", "in_pvs", "move", "set_ground_entity", "entity_from_address", "memory",
			};
			for (auto at = code.find("bxt."); at != std::string::npos; at = code.find("bxt.", at + 1)) {
				if (at > 0 && (std::isalnum(static_cast<unsigned char>(code[at - 1])) || code[at - 1] == '_' || code[at - 1] == '.'))
					continue;
				auto end = at + 4;
				while (end < code.size() && (std::isalnum(static_cast<unsigned char>(code[end])) || code[end] == '_'))
					++end;
				const auto name = code.substr(at + 4, end - at - 4);
				if (!name.empty() && std::find(known.begin(), known.end(), name) == known.end())
					return "bxt." + name;
			}
			return "";
		}

		const char* const CHECK_FOR_NIL = "Check the value before using it, for example with \"if value then\". Functions such as "
			"bxt.player_entity() and bxt.trace() return nil in demos, on other servers and in the menu.";

		// The errors of Luau and of the functions for scripts.
		void ExplainScript(const std::string& message, Explanation& e)
		{
			const auto field = Between(message, "with '", "'");

			if (Has(message, "attempt to index nil")) {
				e.why = "The script wants " + (field.empty() ? "something" : Quoted(field))
					+ " from a value that is nil, which means that there's nothing there.";
				e.fix = CHECK_FOR_NIL;
			} else if (Has(message, "attempt to index ")) {
				e.why = "The script wants " + Quoted(field) + " from a " + Between(message, "attempt to index ", " with")
					+ ", which doesn't have it.";
				e.fix = "Check the spelling, and that the variable has what you expect. print(value) shows it.";
			} else if (Has(message, "attempt to call a nil value")) {
				const auto unknown = UnknownFunction(e.code);
				e.why = unknown.empty() ? "The script calls a function that doesn't exist."
					: "The script calls " + unknown + ", which the plugin system doesn't have.";
				e.fix = "Check the spelling. Upper and lower case matter, and a local function has to be above the line that uses it.";
			} else if (Has(message, "attempt to call missing method")) {
				e.why = "The script calls " + Quoted(Between(message, "method '", "'")) + " on a " + Between(message, "' of ")
					+ ", which has no function with this name.";
				e.fix = "Check the spelling, and that the function works in this event. The guide for Luau plugins has a list of them.";
			} else if (Has(message, "attempt to call a ")) {
				e.why = "The script uses a " + Between(message, "attempt to call a ", " value") + " as if it was a function.";
				e.fix = "Look for a variable with the same name as the function, or for a missing comma in the line.";
			} else if (Has(message, "attempt to perform arithmetic")) {
				const auto values = Between(message, ") on ");
				e.why = "The script calculates with " + (values.empty() ? "something that isn't a number" : values) + ".";
				e.fix = Has(values, "nil") ? CHECK_FOR_NIL : "Text has to be changed with tonumber() first.";
			} else if (Has(message, "attempt to concatenate")) {
				e.why = "The script joins texts with \"..\", but one of the values is " + (Has(message, "nil") ? std::string("nil, so there's nothing to join")
					: "not text: " + Between(message, "concatenate ")) + ".";
				e.fix = "Use tostring(value), or check the value first.";
			} else if (Has(message, "attempt to compare")) {
				e.why = "The script compares two values that can't be compared: " + Between(message, "compare ") + ".";
				e.fix = "Both have to be numbers, or both text. The arguments of commands are always text, so change them with tonumber().";
			} else if (Has(message, "attempt to get length of") || Has(message, "attempt to iterate over")) {
				e.why = "The script expects a list, but the value is a " + Between(message, " a ", " value") + ".";
				e.fix = CHECK_FOR_NIL;
			} else if (Has(message, "attempt to modify a readonly table")) {
				e.why = "The script changes something that belongs to Luau or to the plugin system, and that isn't allowed.";
				e.fix = "Put it in a table or a local variable of your own.";
			} else if (Has(message, "it ran for longer than")) {
				e.why = "One call of the script took too long, and the game stands still during that time. Often it's a loop that never ends.";
				e.fix = "Check that every loop ends. Divide a lot of work over several \"frame\" events.";
			} else if (Has(message, "not enough memory")) {
				e.why = "The script used more than the 64 MB of memory that a script can have.";
				e.fix = "Look for a table that gets bigger in every frame and is never cleared.";
			} else if (Has(message, "stack overflow")) {
				e.why = "A function of the script calls itself again and again without an end.";
				e.fix = "Add a condition that stops it.";
			} else if (Has(message, "this can only be used in the")) {
				e.why = "The script uses a function outside of the " + Quoted(Between(message, "in the \"", "\"")) + " event, and it only works there.";
				e.fix = "Move the line into bxt.on(\"" + Between(message, "in the \"", "\"") + "\", function(...) ... end).";
			} else if (Has(message, "there's no such event")) {
				e.why = "The script uses bxt.on() with an event that doesn't exist.";
				e.fix = "The events are hud, world, frame, map, timer, stuck, unload, plugin_load and plugin_unload.";
			} else if (Has(message, "can't add a function to an event while")) {
				e.why = "The script calls bxt.on() for an event from inside of the same event.";
				e.fix = "Call bxt.on() once, when the script is loaded.";
			} else if (StartsWith(message, "couldn't read ") && EndsWith(message, ".lua")) {
				e.why = "The script needs the file " + message.substr(14) + " from its own folder, and it isn't there.";
				e.fix = "Copy the whole folder of the plugin again. If you write the plugin, check the name in require().";
			} else if (Has(message, "requires itself")) {
				e.why = "Two files of the script need each other, so neither of them can be loaded first.";
				e.fix = "Move what both of them need to a third file.";
			} else if (Has(message, "entities don't have a field called")) {
				e.why = "The script wants " + Quoted(Between(message, "field called ")) + " from an entity, and entities don't have it.";
				e.fix = "Use the names from entvars_t in the Half-Life SDK, such as origin or classname.";
			} else if (Has(message, "this entity doesn't exist anymore")) {
				e.why = "The script kept an entity that the game has removed since then.";
				e.fix = "Check entity.valid before using it.";
			} else if (Has(message, "patterns look like")) {
				e.why = "The script searches the memory with a pattern that isn't written correctly.";
				e.fix = "Write it as pairs of hexadecimal digits, with ?? for any byte. It can't start with ??.";
			} else if (Has(message, "invalid argument #") || Has(message, "missing argument #")) {
				auto function = Between(message, " to '", "'");
				function = function.empty() ? "a function" : Quoted(function);
				const auto detail = Between(message, "(", ")");
				e.why = "The script gives " + function + (Has(message, "missing") ? " too few values" : " a wrong value") + ". The problem is value number "
					+ std::to_string(std::atoi(Between(message, "argument #").c_str())) + (detail.empty() ? "" : ": " + detail) + ".";
				e.fix = Has(message, "got nil") ? CHECK_FOR_NIL : "Compare the line with the guide for Luau plugins.";
			} else if (Has(message, "invalid 'for' ")) {
				e.why = "A loop of the script starts or ends with something that isn't a number: " + Between(message, "(", ")") + ".";
				e.fix = CHECK_FOR_NIL;
			} else if (StartsWith(message, "Expected 'end'")) {
				e.why = "The script has a syntax error: an \"end\" is missing for the " + Quoted(Between(message, "(to close '", "'"))
					+ " at " + Between(message, "' at ", ")") + ".";
				e.fix = "Every function, if, for and while needs its own \"end\".";
			} else if (Has(message, "Expected <eof>, got 'end'")) {
				e.why = "The script has a syntax error: there's one \"end\" too many before or in this line.";
				e.fix = "Remove it, or add the line that it belongs to.";
			} else if (StartsWith(message, "Malformed string")) {
				e.why = "The script has a syntax error: a text starts with a quote but doesn't end with one.";
				e.fix = "Add the missing quote.";
			} else if (StartsWith(message, "Expected ") && Has(message, "(to close '") && Has(message, "' at line ")) {
				e.why = "The script has a syntax error: the " + Quoted(Between(message, "(to close '", "'")) + " in line "
					+ Between(message, "' at line ", ")") + " is never closed.";
				e.fix = "Add the missing " + Between(message, "Expected ", " (to close") + ".";
			} else if (StartsWith(message, "Expected ") || StartsWith(message, "Incomplete statement") || StartsWith(message, "Malformed ")) {
				e.why = "The script has a syntax error, so Luau can't read it: " + message + ".";
				e.fix = "Look for a missing bracket, comma or word in this line, or in the one above it.";
			}
		}

		void ExplainMissingLibraries(const std::string& plugin, const PluginFolder& folder, Explanation& e)
		{
			const auto missing = folder.MissingLibraries(plugin);
			std::string names;
			bool runtime = false, debug = false, mingw = false;
			for (const auto& name : missing) {
				names += (names.empty() ? "" : ", ") + name;
				const auto lower = Lower(name);
				const bool microsoft = StartsWith(lower, "vcruntime") || StartsWith(lower, "msvcp") || StartsWith(lower, "ucrtbase");
				debug = debug || (microsoft && (EndsWith(lower, "d.dll")));
				runtime = runtime || (microsoft && !EndsWith(lower, "d.dll"));
				mingw = mingw || StartsWith(lower, "libgcc") || StartsWith(lower, "libstdc++") || StartsWith(lower, "libwinpthread");
			}
			e.why = names.empty() ? "The plugin uses another DLL file that Windows can't find, or that itself needs a missing one."
				: "The plugin needs files that aren't on this computer: " + names + ".";
			if (debug)
				e.fix = "This is a debug build, which only works on computers with Visual Studio. Its author has to build it as Release.";
			else if (runtime)
				e.fix = "Install the \"Visual C++ Redistributable\" from Microsoft. Choose x86, also on 64-bit Windows, because the game is 32-bit.";
			else if (mingw)
				e.fix = "Its author has to build it with -static, so that it doesn't need these files.";
			else
				e.fix = "Copy the whole folder of the plugin again. If the files aren't in it, ask its author for them.";
		}

		void ExplainLibrary(const std::string& plugin, const std::string& error, const PluginFolder& folder, Explanation& e)
		{
			if (Has(error, "needs another library which is missing")) {
				ExplainMissingLibraries(plugin, folder, e);
			} else if (Has(error, "isn't a 32-bit library")) {
				const auto library = folder.PluginLibrary(plugin);
				if (library.readable && !library.is_32_bit) {
					e.why = "Its plugin.dll was built for 64-bit programs, and the game is a 32-bit program.";
					e.fix = "Its author has to build it for 32 bits: \"cmake -B build -A Win32\", or x86 in Visual Studio.";
				} else {
					e.why = library.readable ? "Windows can't use its plugin.dll, or a DLL that it needs is a 64-bit one."
						: "Its plugin.dll is damaged or isn't a DLL. The download may be incomplete.";
					e.fix = "Download the plugin again.";
				}
			} else if (Has(error, "doesn't export bxt_plugin_main")) {
				e.why = "Its plugin.dll is a normal DLL and not a plugin, or it was built the wrong way.";
				e.fix = "Its author has to write BXT_PLUGIN_EXPORT in front of bxt_plugin_main. It's in bxt_plugin.h.";
			} else if (Has(error, "it refused to load")) {
				e.why = "The plugin itself decided that it can't work here. It should have printed the reason just above. If it didn't, "
					"the cause is often an older Bunnymod XT, a version of the game that it doesn't support, or a command or "
					"variable name that is already used.";
				e.fix = "Read the lines above, and its README for the versions it supports. Try the newest BunnymodXT-Plugin.dll.";
			} else if (Has(error, "couldn't load plugin.dll, Windows error")) {
				const int code = std::atoi(Between(error, "Windows error ").c_str());
				if (code == 5 || code == 32) {
					e.why = "Windows doesn't let the game open its plugin.dll. Another program may be using or blocking it.";
					e.fix = "Close programs that use the file, and check your antivirus.";
				} else if (code == 127) {
					e.why = "It needs a function that isn't in the DLL files on this computer, so one of them has another version.";
					e.fix = "Copy the whole folder of the plugin again. Old versions of Windows may be too old for the plugin.";
				} else if (code == 225 || code == 226) {
					e.why = "Your antivirus blocked its plugin.dll.";
					e.fix = "Only allow it in the antivirus if you trust where you got the plugin.";
				} else if (code == 577 || code == 1260 || code == 4551) {
					e.why = "A security setting of Windows doesn't allow its plugin.dll, because the file isn't signed.";
					e.fix = "Only allow it if you trust where you got the plugin.";
				} else if (code == 1114) {
					e.why = "Its plugin.dll was found, but it failed while it was starting.";
					e.fix = "This is a mistake in the plugin. Its author should look at DllMain and at global variables.";
				} else {
					e.why = "Windows couldn't load its plugin.dll. The number of the error is " + std::to_string(code) + ".";
					e.fix = "Download the plugin again. If that doesn't help, search for \"Windows error " + std::to_string(code) + "\".";
				}
			} else if (Has(error, "couldn't read plugin")) {
				e.why = "The game can't open the plugin's DLL. Another program may be using or blocking it.";
				e.fix = "Close programs that use the file, and check your antivirus.";
			}
		}

		// Problems with the folder of a plugin, before any of its code runs.
		void ExplainFolder(const std::string& error, Explanation& e)
		{
			if (Has(error, "it has both")) {
				e.why = "A plugin is either a script (main.lua) or a DLL (plugin.dll), and this folder has both.";
				e.fix = "Delete the folder and copy the plugin again. This can happen if you copy a new version over an old one.";
			} else if (Has(error, "it has no version for")) {
				e.why = "The plugin was only made for another operating system.";
				e.fix = "Ask its author for a version for " + Between(error, "no version for ") + ".";
			} else if (Has(error, " in its folder. Move ")) {
				const auto inner = Between(error, ". Move ", " from it");
				e.why = "The plugin is one folder too deep. This often happens when a zip file is extracted.";
				e.fix = "Move the inner folder " + Quoted(inner) + " to bxt_plugins, and delete the empty one.";
			} else if (Has(error, "there's no main.lua")) {
				e.why = "The folder has no main.lua or plugin.dll, so there's nothing to load. You may have downloaded the code of a DLL plugin "
					"instead of the finished plugin.";
				e.fix = "Download the compiled plugin. If the folder isn't a plugin, move it out of bxt_plugins.";
			} else if (Has(error, "plugin.json isn't valid JSON")) {
				e.why = "The file plugin.json in its folder has a typing mistake, such as a missing quote or comma.";
				e.fix = "Correct the file, or delete it. The plugin also works without it.";
			} else if (Has(error, "it needs a newer version of Bunnymod XT")) {
				e.why = "The plugin uses something that your BunnymodXT-Plugin.dll doesn't have yet.";
				e.fix = "Download the newest BunnymodXT-Plugin.dll.";
			} else if (Has(error, "folder name can only have")) {
				e.why = "The name of its folder has a space or another character that isn't allowed.";
				e.fix = "Rename the folder. It can have the letters a to z, digits, - and _.";
			} else if (Has(error, "use this name for all plugins")) {
				e.why = "Its folder is called \"all\", and " + Command("load all") + " means every plugin.";
				e.fix = "Rename the folder.";
			} else if (Has(error, "only differs in upper and lower case")) {
				e.why = "Two folders have the same name.";
				e.fix = "Delete the one that you don't need.";
			}
		}

		bool ExplainNames(const std::string& plugin, const std::string& error, Explanation& e)
		{
			if (Has(error, " is also used by the plugin ") || (StartsWith(error, "it uses ") && Has(error, " like "))) {
				const bool first = Has(error, " is also used by the plugin ");
				const auto name = first ? error.substr(0, error.find(" is also")) : Between(error, "it uses ", " like ");
				const auto other = Between(error, first ? "by the plugin " : " like ");
				e.what = "The plugins " + Quoted(plugin) + " and " + Quoted(other) + " can't be loaded together.";
				e.why = "Both add " + name + ", and a command or variable can only belong to one plugin. One of them may be an older "
					"plugin that is now included in the other.";
				e.fix = "Keep the one you want, and turn off the other with " + Command("unload ") + plugin + " or " + Command("unload ") + other
					+ ". Then load the first one with " + Command("load") + ".";
				return true;
			}
			if (Has(error, "the game or Bunnymod XT already uses this name")) {
				const auto name = Between(error, Has(error, "the command ") ? "the command " : "the variable ", ",");
				e.why = "The plugin wants to add " + name + ", but the game or Bunnymod XT already has a command or variable with this name.";
				e.fix = "Its author has to rename it. If an older Bunnymod XT worked, this one may have the feature itself.";
				return true;
			}
			if (Has(error, "names can only have letters, digits and _")) {
				e.why = "The plugin adds a command or variable with a name that isn't allowed.";
				e.fix = "Its author has to rename it with only letters, digits and _, and no digit at the start.";
				return true;
			}
			return false;
		}

		std::string AskAuthor(const std::string& plugin, const PluginFolder& folder)
		{
			const auto author = folder.Author(plugin);
			return "If it isn't your plugin, run bxt_debug_report and send the file to its author" + (author.empty() ? "" : ", " + author) + '.';
		}

		std::string FirstWord(const std::string& text)
		{
			const auto start = text.find_first_not_of(" \t");
			return start == std::string::npos ? "" : text.substr(start, text.find_first_of(" \t;\r\n", start) - start);
		}
	}

	std::string FindCommands(const std::filesystem::path& library)
	{
		std::string contents;
		const bool old = ReadWhole(library, contents) && Has(contents, (std::string(OLD_COMMANDS) + "load").c_str())
			&& !Has(contents, (std::string(NEW_COMMANDS) + "load").c_str());
		return old ? OLD_COMMANDS : NEW_COMMANDS;
	}

	std::string FindStateCommands(const std::filesystem::path& library)
	{
		std::string contents;
		const bool info = ReadWhole(library, contents) && Has(contents, "bxt_plugins_info");
		return info ? "bxt_plugins_info all;bxt_plugins_list" : FindCommands(library) + "list";
	}

	void UseCommands(const std::string& start)
	{
		commands = start;
	}

	std::string Command(const std::string& name)
	{
		return commands + name;
	}

	std::string Explanation::Text() const
	{
		std::string text = what + '\n';
		if (!error.empty())
			text += "  Error: " + error + '\n';
		if (!code.empty())
			text += "  Where: " + code + '\n';
		if (!why.empty())
			text += "  Why: " + why + '\n';
		if (!fix.empty())
			text += "  What to do: " + fix + '\n';
		return text;
	}

	Explanation ExplainPluginError(const std::string& plugin, const std::string& error, const PluginFolder& folder)
	{
		Explanation e;
		e.plugin = plugin;
		e.what = "The plugin " + Quoted(plugin) + " doesn't work.";

		std::string file, message = error;
		int line = 0;
		const bool script = SplitLocation(error, file, line, message);
		if (ExplainNames(plugin, message, e))
			return e;

		if (script) {
			e.code = folder.SourceLine(plugin, file, line);
			ExplainScript(message, e);
			e.code = file + ", line " + std::to_string(line) + (e.code.empty() ? "" : ": " + e.code);
			if (e.why.empty()) {
				e.why = "The script stopped with this message: " + message;
				e.fix = "Many plugins write such messages for the player, so read it first.";
			}
			e.fix += ' ' + AskAuthor(plugin, folder);
			return e;
		}

		ExplainFolder(error, e);
		if (e.why.empty())
			ExplainLibrary(plugin, error, folder, e);
		if (e.why.empty())
			ExplainScript(error, e);
		if (e.why.empty()) {
			e.why = "I don't know this error. The plugin system says: " + error;
			e.fix = AskAuthor(plugin, folder);
		}
		return e;
	}

	std::string MissingFeature(const std::string& line)
	{
		static const char* const endings[] = {
			" is not available.", " are not available.", " is unavailable.", " are unavailable.", " has no effect.",
		};
		for (const auto ending : endings)
			if (EndsWith(line, ending)) {
				auto feature = line.substr(0, line.size() - std::strlen(ending));
				// "[hw dll] " and the like say in which library of the game it is.
				if (feature[0] == '[' && Has(feature, " dll] "))
					feature = Between(feature, " dll] ");
				return feature;
			}
		return "";
	}

	std::optional<Explanation> ExplainDemoCommand(const std::string& command)
	{
		const auto name = Lower(FirstWord(command));
		Explanation e;
		e.what = "This demo ran the command " + name + ", which stays on after the demo.";
		if (name == "-mlook") {
			e.why = "Demos contain commands of the player who recorded them. This one stops the mouse from looking up and down.";
			e.fix = "Type +mlook in the console. No plugin is broken.";
		} else if (name == "+strafe") {
			e.why = "Demos contain commands of the player who recorded them. With this one the mouse moves you sideways instead of turning you.";
			e.fix = "Type -strafe in the console. No plugin is broken.";
		} else {
			return std::nullopt;
		}
		return e;
	}

	std::optional<Explanation> Explain(const std::string& line, const PluginFolder& folder)
	{
		Explanation e;

		if (StartsWith(line, "Plugin ")) {
			static const char* const parts[] = {
				" can't be loaded: ", " was turned off because of an error: ", " had an error while unloading: ",
			};
			for (const auto part : parts) {
				const auto at = line.find(part);
				if (at == std::string::npos)
					continue;
				const auto plugin = line.substr(7, at - 7);
				auto error = line.substr(at + std::strlen(part));
				if (part == parts[0] && EndsWith(error, "."))
					error.pop_back();
				e = ExplainPluginError(plugin, error, folder);
				if (part == parts[0])
					e.what = "The plugin " + Quoted(plugin) + " can't be loaded.";
				else if (part == parts[1])
					e.what = "The plugin " + Quoted(plugin) + " had an error, so it was turned off.";
				else
					e.what = "The plugin " + Quoted(plugin) + " had an error while it was being unloaded.";
				return e;
			}
			return std::nullopt;
		}

		if (StartsWith(line, "PLUGIN CONFLICT: ") && Has(line, " both use ")) {
			const auto first = Between(line, "PLUGIN CONFLICT: ", " and ");
			const auto second = Between(line, " and ", " both use ");
			ExplainNames(second, "it uses " + Between(line, " both use ", ", so only") + " like " + first, e);
			e.plugin = second;
			e.fix = "Type 1 in the console to turn off " + Quoted(first) + ", or 2 to turn off " + Quoted(second) + ". The other one is loaded then.";
			return e;
		}

		if (StartsWith(line, "The plugin with the command ") && EndsWith(line, " isn't loaded.")) {
			const auto command = Between(line, "with the command ", " isn't loaded.");
			const auto plugin = folder.FindName(command);
			e.what = "The command " + command + " did nothing.";
			e.why = plugin.empty() ? "It belongs to a plugin that isn't loaded anymore." : "It belongs to the plugin " + Quoted(plugin) + ", which isn't loaded.";
			e.fix = plugin.empty() ? "Run bxt_debug to see your plugins." : "Load it with " + Command("load ") + plugin + ". If it doesn't load, run bxt_debug.";
			e.plugin = plugin;
			return e;
		}

		if (StartsWith(line, "Unknown command: ")) {
			auto command = FirstWord(line.substr(17));
			// Other names are typing mistakes or belong to mods, and the game's own message is enough for them.
			const auto lower = Lower(command);
			const bool bxt = StartsWith(lower, "bxt_") || StartsWith(lower, "_bxt_") || StartsWith(lower, "+bxt_") || StartsWith(lower, "-bxt_");

			for (const char* const name : { "load", "unload", "reset", "list" }) {
				const auto now = Command(name);
				if (lower == now || (lower != NEW_COMMANDS + std::string(name) && lower != OLD_COMMANDS + std::string(name)))
					continue;
				e.what = "Your Bunnymod XT doesn't have the command " + command + ".";
				e.why = commands == NEW_COMMANDS ? "It was renamed. All commands for plugins start with bxt_plugins_ now."
					: "It's the name in newer versions, and your BunnymodXT-Plugin.dll is older.";
				e.fix = "Use " + now + " instead" + (commands == NEW_COMMANDS ? ", also in your configs and key binds."
					: ", or download the newest BunnymodXT-Plugin.dll.");
				return e;
			}

			const auto plugin = command.size() > 3 ? folder.FindName(command) : "";
			if (!bxt && plugin.empty())
				return std::nullopt;
			e.what = "The game doesn't know the command " + command + ".";
			e.plugin = plugin;
			if (plugin.empty()) {
				e.why = "Neither your Bunnymod XT nor a plugin in bxt_plugins has it. It may be misspelled, or from a plugin or a version of "
					"Bunnymod XT that you don't have.";
				e.fix = "Check the spelling, and your autoexec.cfg if you didn't type it yourself.";
			} else {
				e.why = "It's in the files of the plugin " + Quoted(plugin) + ", which isn't loaded or doesn't use this name anymore.";
				e.fix = "Run bxt_debug to see if the plugin has a problem, or load it with " + Command("load ") + plugin
					+ ". If this happens only when the game starts, a config runs the command before the plugins are loaded.";
			}
			return e;
		}

		if (StartsWith(line, "There's no plugin ") && Has(line, " in ")) {
			const auto plugin = Between(line, "There's no plugin ", " in ");
			const auto similar = folder.Similar(plugin);
			e.what = "There's no plugin called " + Quoted(plugin) + ".";
			e.why = "The name has to be the same as the plugin's folder in bxt_plugins.";
			e.fix = similar.empty() ? "Run " + Command("list") + " to see your plugins. A zip file has to be extracted first."
				: "Did you mean " + similar + "? " + Command("list") + " shows all of them.";
			return e;
		}

		if (StartsWith(line, "Couldn't save ") && Has(line, "won't be remembered after restarting the game")) {
			e.what = "Bunnymod XT can't write to the bxt_plugins folder.";
			e.why = "Windows doesn't allow it, or another program is using the file. This happens in Program Files, and with files that are read-only.";
			e.fix = "In the properties of the folder, turn off \"Read-only\", or move the game's folder out of Program Files.";
			return e;
		}

		if (StartsWith(line, "Couldn't read the settings of ")) {
			e.plugin = Between(line, "settings of ", ", so");
			e.what = "The settings of the plugin " + Quoted(e.plugin) + " are damaged.";
			e.why = "Its settings.json isn't valid. This can happen when the game crashes while saving, or after editing the file.";
			e.fix = "Correct the file, or run " + Command("reset ") + e.plugin + " to start with the default settings.";
			return e;
		}

		if (StartsWith(line, "Couldn't create the plugin folder ")) {
			e.what = "Bunnymod XT can't make the bxt_plugins folder.";
			e.why = "Windows doesn't allow it in the folder with BunnymodXT-Plugin.dll.";
			e.fix = "Make the folder yourself, or move the DLL to a folder where you can create files.";
			return e;
		}

		if (StartsWith(line, "Cbuf_AddText: overflow")) {
			e.what = "The game got more commands at once than it can keep, so some of them were lost.";
			e.why = "If it's when a demo starts, it's the data that Bunnymod XT saves in demos, and it's harmless. Otherwise a config or an alias "
				"is too long, or an alias runs itself.";
			e.fix = "For demos you can ignore it. The plugin console-qol stops these messages. Otherwise, divide the config into smaller files.";
			return e;
		}

		return std::nullopt;
	}

	static void ReadState(const std::string& state, Listed& listed)
	{
		if (state == "loaded") {
			listed.state = Listed::LOADED;
		} else if (state == "will be loaded in a moment") {
			listed.state = Listed::SOON;
		} else if (StartsWith(state, "can't be loaded, ") || StartsWith(state, "error, ")) {
			listed.state = Listed::FAILED;
			listed.error = Between(state, ", ");
			listed.unusable = StartsWith(state, "can't");
		}
	}

	void ListReader::Read(const std::string& line)
	{
		// "name:", and then lines such as "  State: loaded".
		if (StartsWith(line, "  State: ")) {
			if (!heading.empty()) {
				plugins.push_back({ heading, "", Listed::NOT_LOADED, "", false });
				ReadState(line.substr(9), plugins.back());
			}
			return;
		}
		if (StartsWith(line, "  Version: ")) {
			if (!plugins.empty() && plugins.back().name == heading)
				plugins.back().version = line.substr(11);
			return;
		}
		if (StartsWith(line, " "))
			return;
		heading = EndsWith(line, ":") ? line.substr(0, line.size() - 1) : "";

		// The list of older versions: "- name 1.0 by Author (script): loaded".
		if (!StartsWith(line, "- "))
			return;
		auto type = line.find(" (script): ");
		if (type == std::string::npos)
			type = line.find(" (native): ");
		if (type == std::string::npos)
			return;

		Listed listed{ line.substr(2, type - 2), "", Listed::NOT_LOADED, "", false };
		ReadState(line.substr(type + 11), listed);
		// Only a name that isn't allowed can have spaces, and then there's nothing after it.
		if (!Has(listed.error, "folder name can only have")) {
			const auto rest = listed.name;
			listed.name = rest.substr(0, rest.find(' '));
			if (rest.size() > listed.name.size() && !StartsWith(rest.substr(listed.name.size()), " by "))
				listed.version = FirstWord(rest.substr(listed.name.size()));
		}
		plugins.push_back(std::move(listed));
	}
}
