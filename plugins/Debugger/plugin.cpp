// Reads what is printed to the console, explains the errors in it, and checks the plugins when it's asked to.
//
// The name of the folder starts with an upper case letter, so that it's loaded before the others and sees their errors
// and crashes. What was printed before it was loaded is still found in the list of plugins.

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <hlsdk.hpp>

#include <bxt_plugin.h>

#ifndef _WIN32
#include <dlfcn.h>
#endif

#include "crash.hpp"
#include "explain.hpp"
#include "log.hpp"
#include "plugins.hpp"
#include "times.hpp"

using namespace debugger;

namespace
{
	namespace fs = std::filesystem;

	constexpr char SELF[] = "Debugger";
	constexpr char NEW_CRASH[] = "crash-new.txt";
	constexpr size_t MOST_LINES = 300, MOST_SHOWN = 100;

	const bxt_api* api;
	bxt_plugin* plugin;
	bxt_cvar* explain;
	bxt_cvar* log_on;
	bxt_cvar* log_size;
	bxt_cvar* show_times;
	fs::path own_folder;
	std::unique_ptr<PluginFolder> plugins;
	std::thread::id main_thread;

	void (__cdecl* next_VGuiWrap2_ConPrintf)(const char* text);
	void (__cdecl* next_Cbuf_AddText)(const char* text);
	int (__cdecl* next_CL_ReadDemoMessage_OLD)();

	// The console.
	bool own_text; // While this plugin prints.
	bool reads_console;
	std::string unfinished;
	std::deque<std::string> lines; // For the report.
	std::vector<Explanation> waiting; // Shown in the next frame, below everything else that belongs to the error.
	std::vector<Explanation> history;
	std::set<std::string> shown;
	std::vector<std::string> missing_features;
	std::set<std::string> all_missing_features;
	bool inside_demo;

	// The list of plugins, which the plugin system prints.
	enum class For { START, CHECK, REPORT };
	For list_for = For::START;
	bool reading_list;
	ListReader list;
	std::string state_commands;
	std::vector<Explanation> conflicts;
	bool plugins_changed = true;

	fs::path game_folder; // Where the game is installed.
	std::string game_name;
	std::string last_crash; // The whole report.
	bool crash_is_new;
	bool first_frame = true;

	// The log files. They are deleted when the plugin is unloaded. If the game closes without that, Windows has already
	// ended their thread, and waiting for it could hang the game, so this isn't a smart pointer.
	LogFiles* logs;
	Repeats repeats;
	std::set<std::string> logged_problems; // The ones that are still in the list of plugins later.
	std::string demo; // The last one that was played.

	using Clock = std::chrono::steady_clock;
	constexpr char GENERAL[] = "general";
	constexpr double SUMMARY_SECONDS = 10, SCREEN_SECONDS = 0.5;
	bool measuring;
	bool map_loaded;
	const cvar_t* fps_max; // Null until it's found.
	Clock::time_point last_frame;
	FrameTimes log_times, screen_times;
	std::vector<std::string> screen_lines;

	void Print(const std::string& text)
	{
		own_text = true;
		api->print(plugin, text.c_str());
		own_text = false;
	}

	void Show(const Explanation& explanation)
	{
		Print("[Debugger] " + explanation.Text());
	}

	void Explained(Explanation explanation, bool show)
	{
		if (!shown.insert(explanation.Text()).second)
			return;
		history.push_back(explanation);
		if (show && api->cvar_float(plugin, explain) != 0)
			waiting.push_back(std::move(explanation));
	}

	// Passwords and the name of the Windows user don't belong into files that are given to others.
	std::string WithoutPrivate(std::string line)
	{
		const auto lower = Lower(line);
		if (lower.find("password") != std::string::npos || lower.find("rcon") != std::string::npos)
			return "(a line with a password was left out)";
		#ifdef _WIN32
		const char* const home = std::getenv("USERPROFILE");
		#else
		const char* const home = std::getenv("HOME");
		#endif
		const auto folder = Lower(home ? home : "");
		if (folder.size() > 3)
			for (auto at = Lower(line).find(folder); at != std::string::npos; at = Lower(line).find(folder))
				line.replace(at, folder.size(), "(home)");
		return line;
	}

	// The map or the demo that the game is running.
	std::string Where()
	{
		const auto playing = static_cast<int*>(api->get_interface(plugin, "engine:demoplayback"));
		const auto client = static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
		if (playing ? *playing != 0 : client && client->pDemoAPI && client->pDemoAPI->IsPlayingback())
			return demo.empty() ? "a demo" : "demo " + demo;
		const auto level = client && client->pfnGetLevelName ? client->pfnGetLevelName() : nullptr;
		return level && *level ? fs::path(level).stem().u8string() : "no map";
	}

	void Log(const std::string& name, const std::string& text)
	{
		if (!logs || text.empty())
			return;
		constexpr float SMALLEST = 0.01f, LARGEST = 1000;
		const auto megabytes = std::min(std::max(api->cvar_float(plugin, log_size), SMALLEST), LARGEST);

		std::string entry;
		std::istringstream in(text);
		for (std::string line; std::getline(in, line);)
			entry += (entry.empty() ? Now() + "  " : "    ") + WithoutPrivate(line) + '\n';
		logs->Write(name, entry, static_cast<size_t>(megabytes * 1024 * 1024));
	}

	// Without the text that is different for the same problem in the list of plugins.
	std::string ProblemKey(const Explanation& explanation)
	{
		return explanation.plugin + '\n' + explanation.why;
	}

	void LogError(const std::string& line, const Explanation* explanation)
	{
		// The plugin that the error is about can be another one than the one that printed it.
		const auto printing = api->version >= 6 ? api->printing_plugin(plugin) : nullptr;
		const std::string name = explanation && !explanation->plugin.empty() && plugins->Exists(explanation->plugin) ? explanation->plugin
			: printing ? printing : GENERAL;
		if (explanation)
			logged_problems.insert(ProblemKey(*explanation));
		if (repeats.IsNew(name, line))
			Log(name, "[" + Where() + "] " + line + (explanation ? '\n' + explanation->Text() : ""));
	}

	void ReadLine(const std::string& line)
	{
		if (reading_list) {
			list.Read(line);
			if (line.compare(0, 16, "PLUGIN CONFLICT:") == 0)
				if (const auto conflict = Explain(line, *plugins))
					conflicts.push_back(*conflict);
			return;
		}

		const auto kept = WithoutPrivate(line);
		lines.push_back(kept);
		if (lines.size() > MOST_LINES)
			lines.pop_front();
		AddConsoleLine(kept);

		constexpr char PLAYING[] = "Playing demo from ";
		if (line.compare(0, sizeof(PLAYING) - 1, PLAYING) == 0) {
			demo = line.substr(sizeof(PLAYING) - 1);
			if (!demo.empty() && demo.back() == '.')
				demo.pop_back();
		}

		const auto feature = MissingFeature(line);
		if (!feature.empty()) {
			if (all_missing_features.insert(feature).second)
				missing_features.push_back(feature);
			if (logs)
				LogError(line, nullptr);
		} else if (auto explanation = Explain(line, *plugins)) {
			if (logs)
				LogError(line, &*explanation);
			Explained(std::move(*explanation), true);
		} else if (logs && LooksLikeError(line)) {
			LogError(line, nullptr);
		}
	}

	void ReadText(const char* text)
	{
		unfinished += text;
		for (size_t end; (end = unfinished.find('\n')) != std::string::npos;) {
			auto line = unfinished.substr(0, end);
			unfinished.erase(0, end + 1);
			while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
				line.pop_back();
			// The first character can be a mark for the color.
			if (!line.empty() && (line[0] == 1 || line[0] == 2))
				line.erase(0, 1);
			if (!line.empty())
				ReadLine(line);
		}
		constexpr size_t LONGEST = 4096;
		if (unfinished.size() > LONGEST)
			unfinished.clear();
	}

	void __cdecl VGuiWrap2_ConPrintf(const char* text)
	{
		if (text && !own_text && std::this_thread::get_id() == main_thread) {
			const bool hide = reading_list;
			ReadText(text);
			if (hide)
				return;
		}
		next_VGuiWrap2_ConPrintf(text);
	}

	int __cdecl CL_ReadDemoMessage_OLD()
	{
		inside_demo = true;
		const int result = next_CL_ReadDemoMessage_OLD();
		inside_demo = false;
		return result;
	}

	void __cdecl Cbuf_AddText(const char* text)
	{
		if (inside_demo && text)
			if (auto explanation = ExplainDemoCommand(text))
				Explained(std::move(*explanation), true);
		next_Cbuf_AddText(text);
	}

	// The folder that the game is started with, such as "gearbox".
	std::string FolderFromStart()
	{
		std::string folder;
		#ifdef _WIN32
		std::istringstream in(fs::path(GetCommandLineW()).u8string());
		for (std::string word; in >> std::quoted(word, '"', '\0');) {
			if (Lower(word) == "-game" && in >> std::quoted(word, '"', '\0'))
				folder = word;
		}
		#endif
		return folder.empty() ? "valve" : folder;
	}

	// Remembers which game this is, for the crash reports too.
	void FindGame()
	{
		const auto client = static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
		const auto name = client && client->pfnGetGameDirectory ? client->pfnGetGameDirectory() : nullptr;
		auto folder = fs::u8path(name && *name ? name : FolderFromStart());
		if (!folder.has_filename())
			folder = folder.parent_path();
		const int build = api->build_number(plugin);
		game_name = (game_folder.filename() / folder.filename()).u8string() + ", " + (build ? "version " + std::to_string(build) : "version not known");
		SetGame(game_name);
	}

	std::string About()
	{
		std::string text = "Version of the plugin system: " + std::to_string(api->version) + "\nPlugins:\n";
		for (const auto& listed : list.plugins) {
			static const char* const states[] = { "loaded", "loaded in a moment", "not loaded", "error: " };
			text += "  " + listed.name + (listed.version.empty() ? "" : " " + listed.version) + ", " + states[listed.state] + listed.error + '\n';
		}
		return text;
	}

	void FindLibraries()
	{
		using Owner = CrashInfo::Place::Owner;
		static const std::pair<const char*, Owner> names[] = {
			{ "engine", Owner::ENGINE }, { "client", Owner::CLIENT }, { "server", Owner::SERVER },
		};
		for (const auto& name : names) {
			size_t size = 0;
			if (const auto start = api->module(plugin, name.first, &size))
				SetLibrary(name.second, start, size);
		}
	}

	// Asks the plugin system for its list. The answer is hidden from the console and comes to Finish().
	void AskForList(For reason)
	{
		list_for = reason;
		api->run(plugin, ("_bxt_debug_list 1;" + state_commands + ";_bxt_debug_list 0").c_str());
	}

	// Plugins with unusable files can be ones that the player never tried to load, so they are only in the checks.
	std::vector<Explanation> Problems(bool with_unusable)
	{
		std::vector<Explanation> problems;
		for (const auto& listed : list.plugins) {
			// Conflicts have their own explanation.
			if (listed.state != Listed::FAILED || (listed.unusable && !with_unusable) || std::any_of(conflicts.begin(), conflicts.end(), [&](const auto& conflict) {
					return conflict.plugin == listed.name;
				}))
				continue;
			problems.push_back(ExplainPluginError(listed.name, listed.error, *plugins));
			problems.back().error = listed.error;
		}
		problems.insert(problems.end(), conflicts.begin(), conflicts.end());
		return problems;
	}

	// Whether other DLL plugins can change the engine's functions.
	std::string EngineProblem()
	{
		#ifdef _WIN32
		const auto engine = static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
		MEMORY_BASIC_INFORMATION info;
		constexpr DWORD EXECUTABLE = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
		if (engine && engine->Con_Printf && VirtualQuery(reinterpret_cast<void*>(engine->Con_Printf), &info, sizeof(info))
			&& !(info.Protect & EXECUTABLE))
			return "In this version of the game, the engine is in memory that isn't marked as code. If a DLL plugin says that it couldn't "
				"hook or change a function of the engine, this is the likely reason. Its author can mark the function with VirtualProtect() first.";
		#endif
		return "";
	}

	std::string MissingFunctions()
	{
		static const struct { const char* library; const char* function; const char* feature; } functions[] = {
			{ "engine", "engine:VGuiWrap2_ConPrintf", "explaining errors as they happen" },
			{ "engine", "engine:R_DrawSkyBox", "bxt_skybox_remove" },
			{ "engine", "engine:R_DrawSequentialPoly", "bxt_wallhack" },
			{ "engine", "engine:Mod_LeafPVS", "bxt_novis" },
			{ "engine", "engine:VGuiWrap_Paint", "bxt_disable_vgui" },
			{ "engine", "engine:EmitWaterPolys", "bxt_water_remove" },
			{ "client", "client:V_CalcRefdef", "the speed display in demos" },
			{ "client", "client:HUD_Redraw", "bxt_disable_hud" },
			{ "client", "client:HUD_Frame", "the timer" },
			{ "client", "client:HUD_DrawTransparentTriangles", "drawing in the world" },
			{ "server", "server:PM_Jump", "bxt_autojump" },
			{ "server", "server:PM_PreventMegaBunnyJumping", "bxt_bhopcap" },
		};
		std::string text;
		for (const auto& entry : functions)
			if (api->module(plugin, entry.library, nullptr) && !api->game_function(plugin, entry.function))
				text += (text.empty() ? "" : ", ") + std::string(entry.feature);
		return text;
	}

	std::string CheckText()
	{
		std::string text = "Game: " + game_name + ". Version of the plugin system: " + std::to_string(api->version) + ".\n";

		std::string loaded, soon, not_loaded;
		for (const auto& listed : list.plugins) {
			auto& names = listed.state == Listed::LOADED ? loaded : listed.state == Listed::SOON ? soon : not_loaded;
			if (listed.state != Listed::FAILED)
				names += (names.empty() ? "" : ", ") + listed.name + (listed.version.empty() ? "" : " " + listed.version);
		}
		if (list.plugins.empty())
			text += "The list of plugins couldn't be read. " + Command("list") + " shows it.\n";
		if (!loaded.empty())
			text += "Working: " + loaded + '\n';
		if (!soon.empty())
			text += "Loaded in a moment: " + soon + '\n';
		if (!not_loaded.empty())
			text += "Not loaded: " + not_loaded + ". Load one with " + Command("load") + " <name>.\n";

		const auto problems = Problems(true);
		for (const auto& problem : problems)
			text += "\nPROBLEM: " + problem.Text();

		const auto missing = MissingFunctions();
		if (!missing.empty())
			text += "\nBunnymod XT couldn't find some functions in this version of the game or this mod. This doesn't work: " + missing + ".\n";
		const auto engine = EngineProblem();
		if (!engine.empty())
			text += '\n' + engine + '\n';
		if (!last_crash.empty())
			text += "\nThe last crash:\n" + CrashSummary(last_crash);
		if (problems.empty() && !list.plugins.empty())
			text += "\nNo problems with your plugins were found.\n";
		return text;
	}

	bool SameProblem(const Explanation& a, const Explanation& b)
	{
		return a.plugin == b.plugin && a.why == b.why;
	}

	void Report(const std::string& check)
	{
		// The ones that aren't already in the check.
		std::string earlier;
		const auto problems = Problems(true);
		for (const auto& old : history)
			if (std::none_of(problems.begin(), problems.end(), [&](const auto& problem) { return SameProblem(old, problem); }))
				earlier += '\n' + old.Text();

		const auto path = own_folder / "report.txt";
		std::ofstream file(path, std::ios::trunc);
		file << "Report of the plugin Debugger\n\n" << check;
		if (!earlier.empty())
			file << "\n--- Earlier errors ---\n" << earlier;
		if (!last_crash.empty())
			file << "\n--- The last crash ---\n" << last_crash;
		file << "\n--- The last lines of the console ---\n";
		for (const auto& line : lines)
			file << line << '\n';
		file.close();
		Print(file ? "[Debugger] Wrote report.txt in bxt_plugins/Debugger. You can send it to the author of a plugin. It has the last lines of "
			"your console, so read it first.\n" : "[Debugger] Couldn't write report.txt in bxt_plugins/Debugger.\n");
	}

	void Finish()
	{
		FindGame();
		SetAbout(About());
		if (list_for == For::START) {
			Log(GENERAL, "Game: " + game_name + '\n' + About());
			// Everything that went wrong before this plugin was loaded.
			for (auto& problem : Problems(false)) {
				if (logs && logged_problems.insert(ProblemKey(problem)).second)
					Log(problem.plugin.empty() ? GENERAL : problem.plugin, problem.Text());
				const bool known = std::any_of(history.begin(), history.end(), [&](const auto& old) { return SameProblem(old, problem); });
				if (!known)
					Explained(std::move(problem), true);
			}
			return;
		}
		const auto text = CheckText();
		if (list_for == For::REPORT)
			Report(text);
		else
			Print("[Debugger] " + text + "\nRun bxt_debug_report to write this and the last lines of the console to a file.\n");
	}

	void BXT_CALL List(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (argc == 1 && std::string(argv[0]) == "1") {
			list = {};
			conflicts.clear();
			unfinished.clear();
			reading_list = reads_console;
		} else if (argc == 1 && std::string(argv[0]) == "0") {
			reading_list = false;
			Finish();
		}
	}

	void BXT_CALL Check(bxt_plugin*, int, const char* const*, void*)
	{
		AskForList(For::CHECK);
	}

	void BXT_CALL WriteReport(bxt_plugin*, int, const char* const*, void*)
	{
		AskForList(For::REPORT);
	}

	void BXT_CALL What(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (argc != 1) {
			Print("Usage: bxt_debug_what \"message\"\nExplains an error message. Copy the whole line, and put it in quotes.\n");
			return;
		}
		const std::string line = argv[0];
		const auto feature = MissingFeature(line);
		if (!feature.empty())
			Print("[Debugger] Bunnymod XT couldn't find a function that it needs for this in your version of the game or your mod. The rest of "
				"Bunnymod XT still works.\n");
		else if (const auto explanation = Explain(line, *plugins))
			Show(*explanation);
		else
			Print("[Debugger] I don't know this message. If it's from a plugin, its author can help. bxt_debug_report writes a file for them.\n");
	}

	void BXT_CALL ShowCrash(bxt_plugin*, int, const char* const*, void*)
	{
		if (last_crash.empty())
			Print("[Debugger] No crash was found. Only crashes while this plugin is loaded are found.\n");
		else
			Print("[Debugger] " + CrashSummary(last_crash) + "The whole report is in bxt_plugins/Debugger/crashes.\n");
	}

	void WriteSummaries()
	{
		for (const auto& line : repeats.Finish())
			Log(line.first, line.second);
		if (log_times.Seconds() > 0) {
			const auto where = "[" + Where() + "] ";
			Log(GENERAL, where + log_times.Summary());
			for (const auto& entry : log_times.Plugins())
				Log(entry.name, where + log_times.Summary(entry));
			log_times.Reset();
		}
		if (logs->Failed())
			Print("[Debugger] Couldn't write to bxt_plugins/Debugger/logs. Check that the folder isn't read-only and that the disk isn't full.\n");
	}

	void StopLogs()
	{
		if (!logs)
			return;
		WriteSummaries();
		Log(GENERAL, "The log was turned off.");
		delete logs;
		logs = nullptr;
	}

	// Read in every measured frame, because keys can change it at any time.
	double FpsMax()
	{
		if (!fps_max) {
			const auto all = static_cast<cvar_t**>(api->get_interface(plugin, "engine:cvar_vars"));
			for (fps_max = all ? *all : nullptr; fps_max && Lower(fps_max->name) != "fps_max";)
				fps_max = fps_max->next;
		}
		if (fps_max)
			return fps_max->value;
		const auto client = static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
		return client && client->pfnGetCvarFloat ? client->pfnGetCvarFloat(const_cast<char*>("fps_max")) : 0;
	}

	// Does nothing except for two checks while the log and the times are off.
	void Measure()
	{
		const bool want_log = api->cvar_float(plugin, log_on) != 0;
		const bool want_screen = api->cvar_float(plugin, show_times) != 0;
		if (want_log != (logs != nullptr)) {
			if (want_log) {
				logs = new LogFiles(own_folder / "logs");
				repeats = {};
				logged_problems.clear();
				log_times.Start();
				Log(GENERAL, "The log was turned on.");
				if (crash_is_new)
					Log(GENERAL, CrashSummary(last_crash));
				plugins_changed = true; // Writes the list of plugins and their problems.
				Print("[Debugger] The logs are in bxt_plugins/Debugger/logs. Turn them off with bxt_debug_log 0.\n");
				if (api->version < 6)
					Print("[Debugger] The time of each plugin needs a newer BunnymodXT-Plugin.dll. The logs still have the errors and the frames.\n");
			} else {
				StopLogs();
				Print("[Debugger] The logs are off.\n");
			}
		}

		const auto now = Clock::now();
		const bool measure = want_log || want_screen;
		if (measure != measuring) {
			measuring = measure;
			if (api->version >= 6)
				api->measure(plugin, measuring);
			log_times.Start();
			screen_times.Start();
			screen_lines.clear();
			map_loaded = false;
			last_frame = now;
			return;
		}
		if (!measuring)
			return;

		const double seconds = std::chrono::duration<double>(now - last_frame).count();
		last_frame = now;
		int count = 0;
		if (api->version >= 6) {
			bxt_plugin_times times;
			for (; const auto name = api->plugin_times(plugin, count, &times); ++count) {
				if (want_log)
					log_times.AddPlugin(count, name, times);
				if (want_screen)
					screen_times.AddPlugin(count, name, times);
			}
		}

		if (want_log) {
			log_times.SetFpsMax(FpsMax());
			log_times.AddFrame(seconds, count, map_loaded);
			if (log_times.IsSlow()) {
				const auto where = "[" + Where() + "] ";
				Log(GENERAL, where + log_times.SlowFrame() + (map_loaded ? " A map was loaded." : ""));
				for (const auto& entry : log_times.Plugins()) {
					const auto text = log_times.SlowPlugin(entry);
					if (!text.empty())
						Log(entry.name, where + text);
				}
			}
			if (log_times.Seconds() >= SUMMARY_SECONDS)
				WriteSummaries();
		}

		if (want_screen) {
			screen_times.AddFrame(seconds, count, map_loaded);
			if (screen_times.Seconds() >= SCREEN_SECONDS) {
				screen_lines = screen_times.ScreenLines();
				screen_times.Reset();
			}
		} else {
			screen_lines.clear();
		}
		map_loaded = false;
	}

	void BXT_CALL Draw(bxt_plugin*, const char*, void*)
	{
		if (screen_lines.empty())
			return;
		bxt_screen screen;
		api->screen(plugin, &screen);
		int y = screen.height / 3;
		for (const auto& line : screen_lines) {
			api->draw_text(plugin, 10, y, line.c_str(), nullptr);
			y += screen.line_height;
		}
	}

	void BXT_CALL Frame(bxt_plugin*, const char*, void*)
	{
		Alive();
		Measure();
		// If the game didn't get to the end of the list, don't hide more than that.
		reading_list = false;

		if (first_frame) {
			first_frame = false;
			if (crash_is_new)
				Print("[Debugger] " + CrashSummary(last_crash) + "The whole report is in bxt_plugins/Debugger/crashes. bxt_debug_crash shows this again.\n");
		}
		if (plugins_changed) {
			plugins_changed = false;
			FindLibraries();
			if (reads_console)
				AskForList(For::START);
		}

		if (!missing_features.empty()) {
			std::string names;
			for (const auto& feature : missing_features)
				names += (names.empty() ? "" : ", ") + feature;
			missing_features.clear();
			Explanation explanation;
			explanation.what = "Some features of Bunnymod XT don't work here: " + names + ".";
			explanation.why = "Bunnymod XT couldn't find the functions that they need in this version of the game or this mod.";
			explanation.fix = "Nothing, if you don't need them. The rest of Bunnymod XT and your plugins still work.";
			Explained(std::move(explanation), true);
		}

		// Printing can bring new lines, so the list has to be empty before that.
		const auto now = std::move(waiting);
		waiting.clear();
		for (const auto& explanation : now)
			Show(explanation);
	}

	void BXT_CALL Map(bxt_plugin*, const char*, void*)
	{
		// The game loads the server library with the first map.
		FindLibraries();
		map_loaded = true;
	}

	void BXT_CALL PluginLoads(bxt_plugin*, const char*, void*)
	{
		plugins_changed = true;
	}

	void BXT_CALL PluginUnloads(bxt_plugin*, const char* name, void*)
	{
		debugger::PluginUnloads(plugins->Path() / fs::u8path(name) / "plugin.dll", name);
		plugins_changed = true;
	}

	void BXT_CALL Unload(bxt_plugin*, const char*, void*)
	{
		StopLogs();
		StopWatching();
	}

	// The file that a function is in.
	fs::path FileOf(const void* function)
	{
		#ifdef _WIN32
		HMODULE module = nullptr;
		GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			static_cast<LPCWSTR>(function), &module);
		std::wstring path(32768, L'\0');
		path.resize(GetModuleFileNameW(module, &path[0], static_cast<DWORD>(path.size())));
		return fs::path(path);
		#else
		Dl_info info = {};
		dladdr(function, &info);
		return fs::path(info.dli_fname ? info.dli_fname : "");
		#endif
	}

	void FindBXT()
	{
		#ifdef _WIN32
		const auto address = reinterpret_cast<const void*>(api->print);
		MEMORY_BASIC_INFORMATION info;
		if (!VirtualQuery(address, &info, sizeof(info)))
			return;
		const auto start = static_cast<const char*>(info.AllocationBase);
		const auto headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(start + reinterpret_cast<const IMAGE_DOS_HEADER*>(start)->e_lfanew);
		SetLibrary(CrashInfo::Place::BXT, start, headers->OptionalHeader.SizeOfImage);
		#endif
	}

	// The report of a crash gets the time in its name when the game is started the next time.
	void FindCrash()
	{
		std::error_code ec;
		const auto folder = own_folder / "crashes";
		std::string report;
		if (ReadWhole(own_folder / NEW_CRASH, report)) {
			auto name = report.substr(0, report.find(".\r\n"));
			name = name.size() > 19 ? name.substr(name.size() - 19) : "unknown";
			std::replace(name.begin(), name.end(), ':', '-');
			std::replace(name.begin(), name.end(), ' ', '-');
			fs::create_directories(folder, ec);
			fs::rename(own_folder / NEW_CRASH, folder / ("crash-" + name + ".txt"), ec);
			if (ec)
				fs::remove(own_folder / NEW_CRASH, ec);
			crash_is_new = true;
		} else {
			fs::path newest;
			for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
				newest = std::max(newest, it->path());
			ReadWhole(newest, report);
		}
		report.erase(std::remove(report.begin(), report.end(), '\r'), report.end());
		last_crash = report;
	}

	// If a plugin crashes the game before there's a console, a window is the only way to say it.
	void WarnAboutStart()
	{
		#ifdef _WIN32
		const auto name = crash_is_new ? CrashedAtStart(last_crash) : "";
		if (name.empty() || !plugins->Exists(name))
			return;
		const auto text = "Last time the game crashed while it was starting, and the plugin \"" + name + "\" is the most likely cause.\n\n"
			"If it crashes again after this message:\n"
			"1. Start the game again. Plugins may be off then.\n"
			"2. Type " + Command("unload ") + name + " in the console.\n"
			"3. Type bxt_plugins_enable 1.\n\n"
			"If the game doesn't start at all, move the folder \"" + name + "\" out of bxt_plugins.\n\n"
			"The report is in bxt_plugins\\Debugger\\crashes.";
		MessageBoxA(NULL, text.c_str(), "Bunnymod XT - Debugger", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
		#endif
	}
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* self)
{
	if (bxt->version < 3) {
		bxt->print(self, "Debugger needs a newer BunnymodXT-Plugin.dll.\n");
		return 0;
	}

	api = bxt;
	plugin = self;
	main_thread = std::this_thread::get_id();
	own_folder = FileOf(reinterpret_cast<const void*>(&FileOf)).parent_path();
	const auto library = FileOf(reinterpret_cast<const void*>(api->print));
	const auto commands = FindCommands(library);
	state_commands = FindStateCommands(library);
	UseCommands(commands);
	SetCommands(commands);
	plugins = std::make_unique<PluginFolder>(own_folder.parent_path());
	first_frame = plugins_changed = true;
	crash_is_new = measuring = map_loaded = false;
	screen_lines.clear();
	fps_max = nullptr;

	explain = api->cvar(plugin, "bxt_debug_explain", "1");
	log_on = api->cvar(plugin, "bxt_debug_log", "0");
	log_size = api->cvar(plugin, "bxt_debug_log_size", "2");
	show_times = api->cvar(plugin, "bxt_debug_times", "0");
	if (!explain || !log_on || !log_size || !show_times || !api->command(plugin, "bxt_debug", Check, nullptr) || !api->command(plugin, "bxt_debug_report", WriteReport, nullptr)
		|| !api->command(plugin, "bxt_debug_what", What, nullptr) || !api->command(plugin, "bxt_debug_crash", ShowCrash, nullptr)
		|| !api->command(plugin, "_bxt_debug_list", List, nullptr))
		return 0;

	api->on(plugin, BXT_EVENT_FRAME, Frame, nullptr);
	api->on(plugin, BXT_EVENT_HUD, Draw, nullptr);
	api->on(plugin, BXT_EVENT_MAP, Map, nullptr);
	api->on(plugin, BXT_EVENT_UNLOAD, Unload, nullptr);
	if (api->version >= 5) {
		api->on(plugin, BXT_EVENT_PLUGIN_LOAD, PluginLoads, nullptr);
		api->on(plugin, BXT_EVENT_PLUGIN_UNLOAD, PluginUnloads, nullptr);
	}

	// All text of the console comes through this function.
	reads_console = api->hook_bxt(plugin, "engine:VGuiWrap2_ConPrintf", reinterpret_cast<void*>(VGuiWrap2_ConPrintf),
		reinterpret_cast<void**>(&next_VGuiWrap2_ConPrintf)) && api->game_function(plugin, "engine:VGuiWrap2_ConPrintf");
	if (!reads_console)
		Print("[Debugger] Errors can't be explained as they happen in this version of the game. Use bxt_debug_what \"message\" instead.\n");
	if (api->hook_bxt(plugin, "engine:CL_ReadDemoMessage_OLD", reinterpret_cast<void*>(CL_ReadDemoMessage_OLD),
			reinterpret_cast<void**>(&next_CL_ReadDemoMessage_OLD)))
		api->hook_bxt(plugin, "engine:Cbuf_AddText", reinterpret_cast<void*>(Cbuf_AddText), reinterpret_cast<void**>(&next_Cbuf_AddText));

	std::error_code ec;
	game_folder = fs::current_path(ec);
	FindGame();
	FindCrash();
	FindBXT();
	FindLibraries();
	WarnAboutStart();
	StartWatching(own_folder / NEW_CRASH);
	return 1;
}
