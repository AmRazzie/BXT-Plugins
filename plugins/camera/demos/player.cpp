// Pausing demos and moving in them.

#include "demo.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "game_menu.hpp"
#include "playback.hpp"
#include "times.hpp"

namespace camera
{
	namespace demo
	{
		std::string name;

		namespace
		{
			int (__cdecl* next_Host_FilterTime)(float);
			void (__cdecl* next_Cbuf_Execute)();
			void (__cdecl* next_Cbuf_AddText)(const char*);

			// The code of a function in the engine. Bunnymod XT moves the first instructions somewhere else, with a jump to the rest.
			struct EngineCode
			{
				uintptr_t engine = 0;
				size_t engine_size = 0;
				uintptr_t rest = 0; // Where the function continues in the engine.
				std::vector<uint8_t> moved; // The instructions from the start that aren't there.

				explicit EngineCode(const char* name)
				{
					engine = reinterpret_cast<uintptr_t>(api->module(plugin, "engine", &engine_size));
					const auto function = reinterpret_cast<uintptr_t>(api->game_function(plugin, name));
					if (!engine || !function)
						return;
					rest = function;
					const auto start = Read(function, 32);
					for (size_t i = 5; i + 5 <= start.size(); ++i) {
						int32_t distance;
						std::memcpy(&distance, &start[i + 1], 4);
						const uintptr_t target = function + i + 5 + distance;
						if (start[i] == 0xE9 && Contains(target)) {
							moved.assign(start.begin(), start.begin() + i);
							rest = target;
							return;
						}
					}
				}

				bool Contains(uintptr_t address) const { return engine && address >= engine && address < engine + engine_size; }

				static std::vector<uint8_t> Read(uintptr_t address, size_t size)
				{
					std::vector<uint8_t> code;
					uint8_t bytes[16];
					for (size_t i = 0; i < size; i += sizeof(bytes)) {
						if (!api->read_memory(plugin, reinterpret_cast<void*>(address + i), bytes, sizeof(bytes)))
							break;
						code.insert(code.end(), bytes, bytes + sizeof(bytes));
					}
					return code;
				}
			};

			Playback playback;
			DemoTimes times;
			bool times_open = false;
			bool at_end = false;
			double last_position = 0, moving_to = -1; // In seconds from the start of the demo.

			double* clock = nullptr; // The engine's time, see ClockFinder.
			// The engine's time is behind the real one by this, only while it draws a frame.
			double behind = 0;
			bool changed = false;
			double last_time = 0;

			double TimeLeft(const Playback::State& state);

			Playback::State State()
			{
				Playback::State state;
				const auto client = game->Client();
				state.playing = game->PlayingDemo();
				if (!state.playing)
					return state;
				const auto player = client->GetLocalPlayer();
				state.time = client->GetClientTime();
				state.ready = player && player->curstate.messagenum > 0 && state.time > 0;
				return state;
			}

			void FindClock(float passed, int& result)
			{
				static ClockFinder finder([](uintptr_t address, void* out, size_t size) {
					return api->read_memory(plugin, reinterpret_cast<void*>(address), out, size) != 0;
				});
				if (!finder.Started()) {
					const EngineCode function("engine:Host_FilterTime");
					if (function.rest) {
						auto code = function.moved;
						const auto rest = EngineCode::Read(function.rest, 640);
						code.insert(code.end(), rest.begin(), rest.end());
						finder.Start(code, function.engine, function.engine_size);
					}
				}
				finder.Before();
				result = next_Host_FilterTime(passed);
				clock = reinterpret_cast<double*>(finder.After(passed));
				if (clock)
					last_time = *clock;
			}

			// How far a demo is depends on the engine's time. So for a pause that time stands still in every frame, and the
			// real one continues when the engine checks if it's time for the next frame.
			int __cdecl Host_FilterTime(float passed)
			{
				int run = 0;
				if (!clock) {
					FindClock(passed, run);
					return run;
				}
				if (changed)
					*clock += behind;
				changed = false;
				run = next_Host_FilterTime(passed);
				if (!run)
					return run;

				const double time = *clock;
				const double real = std::min(std::max(time - last_time, 0.0), 1.0);
				last_time = time;
				const auto state = State();
				const bool moving = playback.Moving();
				const double left = TimeLeft(state);
				if (left <= 0 && !playback.Paused()) {
					playback.Pause();
					at_end = true;
				}
				const double wanted = std::min(playback.Step(real, state), std::max(left, 0.0));
				if (moving && !playback.Moving()) {
					mixer->Restart();
					moving_to = -1;
				}
				game->video_waits = playback.Paused() || playback.Moving();
				if (!state.playing && !playback.Moving()) {
					// The time shouldn't go back for the engine after a demo.
					if (behind < 0) {
						*clock -= behind;
						last_time = *clock;
					}
					behind = 0;
					return run;
				}
				behind += real - wanted;
				*clock = time - behind;
				changed = true;
				if (wanted != real)
					if (const auto frame_time = static_cast<double*>(api->get_interface(plugin, "engine:host_frametime")))
						*frame_time = std::max(wanted, 0.00001); // The engine may divide by it.
				return run;
			}

			void SetName(const std::string& new_name)
			{
				if (name != new_name)
					times_open = false;
				name = new_name;
			}

			void Started(const std::string& new_name)
			{
				// The same file could have another demo now.
				if (!playback.Moving())
					times_open = false;
				SetName(new_name);
				if (!playback.Moving())
					at_end = false;
				playback.NewDemo();
			}

			void __cdecl Cbuf_AddText(const char* text)
			{
				const std::string command = text ? text : "";
				// When a level loads, the game lets go of all keys, and that's also in the demo. Mouse look isn't a key for
				// most players, so it would stay off for the menu, the camera, and the game after the demo.
				if (command.substr(0, command.find_first_of("\r\n")) == "-mlook" && game->PlayingDemo())
					return;
				if (command.compare(0, 9, "playdemo ") == 0) {
					const auto start = command.find_first_not_of(" \t\"", 9);
					const bool quoted = start != std::string::npos && command[start - 1] == '"';
					const auto end = command.find_first_of(quoted ? "\"\r\n" : " \t\";\r\n", start);
					if (start != std::string::npos)
						Started(command.substr(start, end == std::string::npos ? end : end - start));
				}
				next_Cbuf_AddText(text);
			}

			// The name of the demo, if that was the last command.
			std::string LastCommand()
			{
				const auto client = game->Client();
				if (!client || !client->Cmd_Argc || client->Cmd_Argc() < 2)
					return "";
				const std::string command = client->Cmd_Argv(0);
				return command == "playdemo" ? client->Cmd_Argv(1) : "";
			}

			void __cdecl Cbuf_Execute()
			{
				next_Cbuf_Execute();
				// For the ways that don't use Cbuf_AddText().
				const auto last = LastCommand();
				if (!last.empty())
					SetName(last);
			}

			// Returns false and says why if there's no demo that can be controlled.
			bool HasDemo()
			{
				if (!game->PlayingDemo()) {
					Print("This only works while a demo plays.");
					return false;
				}
				if (!clock) {
					Print("The time of this game wasn't found, so demos can't be paused and moved.");
					return false;
				}
				return true;
			}

			// Big demos take some frames, unless all of it is needed now. Returns false if the times aren't known.
			bool ReadTimes(bool all)
			{
				if (!times_open) {
					times_open = true;
					times = DemoTimes();
					last_position = 0;
					// The game also looks into valve, and adds the end of the name if it's missing.
					for (const auto& folder : { GameFolder(), std::filesystem::path("valve") })
						if (!name.empty() && (times.Open(folder / (name + ".dem")) || times.Open(folder / name)))
							break;
				}
				if (all)
					times.ReadAll();
				else
					times.Read(8 << 20);
				return times.Done() && !times.Levels().empty() && times.Length() > 0;
			}

			// The level that plays now, from 0.
			size_t Level()
			{
				return times.Find(Map(), static_cast<size_t>(playback.Level()) - 1, State().time);
			}

			// The demo stops a moment before its end while the menu is open, because the game shows its main menu after it.
			// Returns how many seconds are left until then.
			double TimeLeft(const Playback::State& state)
			{
				constexpr double ANY = 1000000, BEFORE_END = 0.1;
				if (!MenuOpen() || !state.playing || !state.ready || playback.Moving() || !ReadTimes(false))
					return ANY;
				const auto last = times.Levels().size() - 1;
				return Level() == last ? times.InLevel(last, times.Length()) - BEFORE_END - state.time : ANY;
			}

			// Where the demo is, or where it goes. The times have to be known.
			double Position()
			{
				if (playback.Moving() && moving_to >= 0)
					return moving_to;
				const auto state = State();
				const auto level = Level();
				if (state.ready && level < times.Levels().size())
					last_position = times.InDemo(level, state.time);
				return last_position;
			}

			void Goto(double position)
			{
				at_end = false;
				// The demo shouldn't end there.
				constexpr double BEFORE_END = 0.25;
				position = std::max(std::min(position, times.Length() - BEFORE_END), 0.0);
				if (std::abs(position - Position()) < 0.01)
					return;
				moving_to = position;
				const auto now = Level();
				const int current = now < times.Levels().size() ? static_cast<int>(now) + 1 : playback.Level();
				const auto level = times.LevelAt(position);
				if (playback.MoveTo(current, static_cast<int>(level) + 1, static_cast<float>(times.InLevel(level, position)), State()))
					api->run(plugin, ("playdemo \"" + name + "\"").c_str());
			}

			void MoveDemo(int argc, const char* const* argv, float direction, const char* usage)
			{
				float seconds = Seconds();
				if (argc > 0) {
					char* end;
					seconds = std::strtof(argv[0], &end);
					if (argc > 1 || end == argv[0] || *end || !(seconds > 0) || seconds > 100000) {
						Print(usage);
						return;
					}
				}
				if (!HasDemo())
					return;
				if (ReadTimes(true)) {
					Goto(Position() + seconds * direction);
					return;
				}
				if (direction < 0 && name.empty()) {
					Print("To go back, start the demo with playdemo <name>.");
					return;
				}
				if (playback.Move(seconds * direction, State()))
					api->run(plugin, ("playdemo \"" + name + "\"").c_str());
			}
		}

		float Seconds()
		{
			return Number(cvars.demo_seconds, 0.1f, 100000);
		}

		void Play(const std::string& demo)
		{
			// Commands of plugins don't go through Cbuf_AddText() above.
			Started(demo);
			api->run(plugin, ("playdemo \"" + demo + "\"").c_str());
		}

		bool HasClock()
		{
			return clock != nullptr;
		}

		bool Paused()
		{
			return playback.Paused();
		}

		bool AtEnd()
		{
			return at_end && playback.Paused();
		}

		bool Moving()
		{
			return playback.Moving();
		}

		void NewLevel()
		{
			playback.NewLevel();
		}

		void ResetPlayback()
		{
			if (changed && behind > 0)
				*clock += behind;
			changed = false;
			behind = 0;
		}

		void BXT_CALL PauseCommand(bxt_plugin*, int, const char* const*, void*)
		{
			if (!HasDemo())
				return;
			const bool again = AtEnd();
			playback.Pause();
			if (again)
				Goto(0);
		}

		Timeline GetTimeline()
		{
			Timeline timeline;
			if (!game->PlayingDemo() || !clock || !ReadTimes(false))
				return timeline;
			timeline.length = times.Length();
			timeline.position = Position();
			for (const auto& level : times.Levels())
				timeline.levels.push_back({ level.start, level.map });
			return timeline;
		}

		void BXT_CALL GotoCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			const auto position = argc == 1 ? ReadTime(argv[0]) : -1;
			if (position < 0) {
				Print("Usage: bxt_camera_demo_goto <seconds or minutes:seconds>");
				return;
			}
			if (!HasDemo())
				return;
			if (!ReadTimes(true)) {
				Print("The file of this demo couldn't be read. Start the demo with playdemo <name>.");
				return;
			}
			Goto(position);
		}

		void BXT_CALL ForwardCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			MoveDemo(argc, argv, 1, "Usage: bxt_camera_demo_forward [seconds]");
		}

		void BXT_CALL BackCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			MoveDemo(argc, argv, -1, "Usage: bxt_camera_demo_back [seconds]");
		}

		std::vector<Function> PlaybackFunctions()
		{
			return {
				FUNCTION("engine", Host_FilterTime, "demos can't be paused and moved"),
				FUNCTION("engine", Cbuf_Execute, nullptr),
				FUNCTION("engine", Cbuf_AddText, nullptr),
			};
		}

		std::vector<Command> Commands()
		{
			return {
				{ "bxt_camera_demo_pause", PauseCommand },
				{ "bxt_camera_demo_record", RecordCommand },
				{ "bxt_camera_demo_forward", ForwardCommand },
				{ "bxt_camera_demo_back", BackCommand },
				{ "bxt_camera_demo_goto", GotoCommand },
			};
		}
	}
}
