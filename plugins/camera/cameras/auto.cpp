// Selects the next camera without the player.

#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <random>
#include <utility>

#include "demo.hpp"
#include "game_menu.hpp"
#include "times.hpp"

namespace camera
{
	namespace auto_switch
	{
		namespace
		{
			// About the selected camera, in seconds of the game.
			struct
			{
				int camera = 0;
				double selected = 0;
				bool seen = false; // It saw the player.
				double since_seen = 0;
				double lost = 0; // How long the player is out of its view.
				bool on_path = false; // It wasn't at the end of its path.
			} now;
			When last_when = When::NEVER;
			bool demo_started = false;

			// The one whose camera was selected last.
			struct Moment
			{
				int camera = 0;
				double time = -1;

				bool operator==(const Moment& other) const { return camera == other.camera && time == other.time; }
			} last_moment;

			// While the player uses the menu, the selected camera stays, because they may change its settings.
			constexpr double MENU_SECONDS = 3;
			int menu_uses = 0;
			double menu_unused = 0; // How long the player hasn't used it.

			// For bxt_camera_status.
			constexpr size_t MOST_SWITCHES = 6;
			std::deque<std::string> last_switches;

			bool MovesBehindPlayer(const PlacedCamera& camera)
			{
				return camera.follow.mode == Follow::Mode::BEHIND && camera.follow.entity == 0 && camera.settings.wait == 0;
			}

			bool TakesPart(const PlacedCamera& camera)
			{
				return camera.settings.auto_use != 0 && (!camera.away || camera.Travels());
			}

			void Remember(const std::string& from, const std::string& to, const char* why)
			{
				const auto timeline = demo::GetTimeline();
				last_switches.push_back((timeline.length > 0 ? MomentText(timeline.position) + " " : "") + "\"" + from + "\" to \"" + to + "\" (" + why + ")");
				if (last_switches.size() > MOST_SWITCHES)
					last_switches.pop_front();
			}

			void Select(CameraList& list, size_t number, const char* why)
			{
				const auto old = list.Selected();
				if (old->id == list.At(number).id)
					return;
				Remember(old->name, list.At(number).name, why);
				// If it waits for the player, it does that at its own place again.
				old->Restart();
				SelectCamera(static_cast<int>(number), false);
			}

			int Random(int count)
			{
				static std::mt19937 random(std::random_device{}());
				return static_cast<int>(std::uniform_int_distribution<int>(0, count - 1)(random));
			}

			// The next one in the list, or any other one. Returns false if there's no other.
			bool SelectNext(CameraList& list, const char* why)
			{
				const auto& all = list.All();
				const size_t selected = list.Selected() - all.data();
				std::vector<size_t> others;
				for (size_t i = 1; i < all.size(); ++i)
					if (TakesPart(all[(selected + i) % all.size()]))
						others.push_back((selected + i) % all.size());
				if (others.empty())
					return false;
				Select(list, others[list.Selected()->settings.auto_random != 0 ? Random(static_cast<int>(others.size())) : 0], why);
				return true;
			}

			// The nearest one that stands somewhere and sees the player.
			bool SelectSeeing(CameraList& list, const char* why)
			{
				const auto& all = list.All();
				const auto selected = list.Selected();
				std::vector<std::pair<float, size_t>> seeing;
				for (size_t i = 0; i < all.size(); ++i) {
					if (all[i].id == selected->id || !TakesPart(all[i]) || MovesBehindPlayer(all[i]) || !SeesPlayer(all[i]))
						continue;
					const auto& from = all[i].place.origin;
					seeing.push_back({ std::hypot(std::hypot(from.x - player_head.x, from.y - player_head.y), from.z - player_head.z), i });
				}
				if (seeing.empty())
					return false;
				std::sort(seeing.begin(), seeing.end());
				Select(list, seeing[list.Selected()->settings.auto_random != 0 ? Random(static_cast<int>(seeing.size())) : 0].second, why);
				return true;
			}

			void SelectForView(CameraList& list)
			{
				const auto& selected = *list.Selected();
				if (MovesBehindPlayer(selected)) {
					// This is only for when no other camera sees the player, but it also stays for a moment.
					if (now.selected >= selected.settings.auto_lost)
						SelectSeeing(list, "it sees you");
					return;
				}
				if (now.lost < selected.settings.auto_lost || SelectSeeing(list, "out of view"))
					return;
				const auto& all = list.All();
				const auto behind = std::find_if(all.begin(), all.end(), [](const PlacedCamera& camera) {
					return TakesPart(camera) && MovesBehindPlayer(camera);
				});
				if (behind != all.end())
					Select(list, behind - all.begin(), "no camera sees you");
			}

			void SelectForDemo(CameraList& list)
			{
				const auto timeline = demo::GetTimeline();
				if (timeline.length <= 0)
					return;
				Moment latest;
				size_t number = 0;
				for (size_t i = 0; i < list.All().size(); ++i)
					for (const auto time : list.At(i).moments)
						if (time <= timeline.position && time > latest.time) {
							latest = { list.At(i).id, time };
							number = i;
						}
				// The player can select another one until the next moment.
				if (latest.time < 0 || latest == last_moment)
					return;
				last_moment = latest;
				Select(list, number, "moment");
			}
		}

		bool On()
		{
			// In version 2.32, this had words such as "time".
			const auto text = LowerText(cvars.auto_on);
			return text != "0" && text != "off";
		}

		namespace
		{
			// A video that is made should show the same as without the menu, which the player also needs to stop it.
			bool MenuHolds()
			{
				return MenuShowsCameras() && (MenuBusy() || (menu_unused < MENU_SECONDS && !recording->Active()));
			}

			void CheckMenu(double passed)
			{
				constexpr double MOST = 0.25; // For when a demo moves to another place.
				if (std::exchange(menu_uses, MenuUses()) != MenuUses())
					menu_unused = 0;
				else
					menu_unused += std::min(passed, MOST);
			}

			// So that everything is the same every time the demo plays.
			void SelectFirst()
			{
				UpdateSettings();
				for (auto& each : cameras) {
					auto& list = each.second;
					const auto& all = list.All();
					if (std::none_of(all.begin(), all.end(), [](const PlacedCamera& camera) {
						return static_cast<When>(camera.settings.auto_when) != When::NEVER || !camera.moments.empty();
					}))
						continue;
					const auto first = std::find_if(all.begin(), all.end(), TakesPart);
					const size_t number = first == all.end() ? 0 : first - all.begin();
					if (list.Selected()->id != all[number].id)
						Remember(list.Selected()->name, all[number].name, "start of the demo");
					list.SelectAt(number);
				}
				UpdateSettings();
				now = {};
				last_moment = {};
			}

			// If the camera has to stay, this only looks if it sees the player, so that nothing is missed.
			void Step(double passed, bool stays)
			{
				auto& list = cameras[Map()];
				const auto& selected = *list.Selected();
				const auto& settings = selected.settings;
				const auto when = static_cast<When>(settings.auto_when);
				if (now.camera != selected.id || when != last_when) {
					now = {};
					now.camera = selected.id;
				}
				last_when = when;
				if (when == When::NEVER)
					return;
				now.selected += passed;
				if (when == When::PATH) {
					const bool ended = path::Ended(selected);
					now.on_path |= !ended && path::Moves(selected);
					if (ended && now.on_path && !stays && !SelectNext(list, "end of its path"))
						now = {};
					return;
				}
				if (when != When::TIME) {
					const bool sees = SeesPlayer(selected);
					now.lost = sees ? 0 : now.lost + passed;
					if (now.seen)
						now.since_seen += passed;
					now.seen |= sees;
				}
				if (stays)
					return;
				if (when == When::VIEW) {
					SelectForView(list);
				} else if ((when == When::TIME ? now.selected : now.since_seen) >= settings.auto_seconds && !SelectNext(list, "after its seconds")) {
					now = {};
				}
			}
		}

		void DemoStarted()
		{
			demo_started = true;
		}

		void CheckStart()
		{
			// While the menu is open, it only counts if the player really goes to the start, and not a few seconds back.
			if (!demo_started || ((control::enabled || MenuShowsCameras()) && demo::Moving()))
				return;
			demo_started = false;
			constexpr double START = 1;
			if (On() && !control::enabled && (!MenuShowsCameras() || demo::GetTimeline().position < START))
				SelectFirst();
			else
				now = {}; // It may have seen the player at a later place.
		}

		void Update(double passed)
		{
			CheckMenu(passed);
			if (!On() || control::enabled)
				return;
			const bool stays = MenuHolds();
			if (!stays)
				SelectForDemo(cameras[Map()]);
			// While a demo goes somewhere else, much time passes in every frame.
			constexpr double STEP = 0.1;
			constexpr int MOST_STEPS = 50;
			const int steps = std::min(static_cast<int>(passed / STEP) + 1, MOST_STEPS);
			for (int i = 0; i < steps; ++i)
				Step(passed / steps, stays);
		}

		std::string Status()
		{
			const auto placed = Selected();
			if (!placed)
				return "no camera";
			if (!On())
				return "off for all cameras";
			const auto& settings = placed->settings;
			const auto name = "\"" + placed->name + "\" ";
			std::string text;
			if (control::enabled)
				text = "stands still while you fly a camera. ";
			else if (MenuHolds())
				text = "waits until you don't use the menu for 3 seconds. ";
			const auto after = [](double time, float whole) { return NumberText(static_cast<float>(time)) + " of " + NumberText(whole) + " seconds"; };
			switch (static_cast<When>(settings.auto_when)) {
			case When::NEVER: return text + name + "never switches";
			case When::TIME: return text + name + "switches after its time, " + after(now.selected, settings.auto_seconds);
			case When::SEEN:
				return text + name + (now.seen ? "saw you, " + after(now.since_seen, settings.auto_seconds)
					: "waits until it sees you");
			case When::PATH: return text + name + "switches at the end of its campath";
			case When::VIEW:
				return text + name + (now.lost > 0 ? "doesn't see you, " + after(now.lost, settings.auto_lost) : "sees you");
			}
			return text;
		}

		std::string LastSwitches()
		{
			std::string text;
			for (const auto& each : last_switches)
				text += (text.empty() ? "" : ", ") + each;
			return text.empty() ? "none" : text;
		}

		void BXT_CALL CopyCommand(bxt_plugin*, int, const char* const*, void*)
		{
			const auto placed = FindCamera();
			if (!placed)
				return;
			auto& list = cameras[Map()];
			for (size_t i = 0; i < list.All().size(); ++i)
				for (const auto& setting : follow_settings)
					if (setting.switching && setting.value != &FollowSettings::auto_use)
						list.At(i).settings.*setting.value = placed->settings.*setting.value;
			Print("All cameras of this map switch like \"" + placed->name + "\" now.");
		}

		std::string MomentText(double time)
		{
			const int tenths = static_cast<int>(time * 10 + 0.001) % 10;
			return TimeText(time) + (tenths ? "." + std::to_string(tenths) : "");
		}

		namespace
		{
			std::string MomentsText(const PlacedCamera& camera)
			{
				std::string text;
				for (const auto moment : camera.moments)
					text += (text.empty() ? "" : ", ") + MomentText(moment);
				return text.empty() ? "The camera \"" + camera.name + "\" has no moments."
					: "The camera \"" + camera.name + "\" gets selected at " + text + ".";
			}
		}

		bool RemoveMoment(PlacedCamera& camera, double time, double most_away)
		{
			auto& moments = camera.moments;
			const auto away = [&](double moment) { return std::abs(moment - time); };
			const auto nearest = std::min_element(moments.begin(), moments.end(), [&](double a, double b) { return away(a) < away(b); });
			if (nearest == moments.end() || away(*nearest) > most_away)
				return false;
			moments.erase(nearest);
			return true;
		}

		void BXT_CALL MomentCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			const auto placed = FindCamera();
			if (!placed)
				return;
			double time = argc == 1 ? ReadTime(argv[0]) : -1;
			if (argc > 1 || (argc == 1 && time < 0)) {
				Print("Usage: bxt_camera_auto_moment [seconds or minutes:seconds]. Without a time, it's the one of the demo now.\n" + MomentsText(*placed));
				return;
			}
			if (argc == 0) {
				const auto timeline = demo::GetTimeline();
				if (timeline.length <= 0) {
					Print("There's no demo now, or its time isn't known yet.");
					return;
				}
				time = timeline.position;
			}
			// Only one camera can have the same one.
			auto& list = cameras[Map()];
			for (size_t i = 0; i < list.All().size(); ++i)
				RemoveMoment(list.At(i), time, 0.1);
			auto& moments = placed->moments;
			if (moments.size() >= MOST_MOMENTS) {
				Print("This camera already has " + std::to_string(MOST_MOMENTS) + " moments.");
				return;
			}
			moments.insert(std::upper_bound(moments.begin(), moments.end(), time), time);
			Print(MomentsText(*placed) + (On() ? "" : " bxt_camera_auto 1 turns that on."));
		}

		void BXT_CALL RemoveMomentCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			const auto placed = FindCamera();
			if (!placed)
				return;
			const double time = argc == 1 ? ReadTime(argv[0]) : -1;
			if (argc == 1 && std::string(argv[0]) == "all")
				placed->moments.clear();
			else if (time < 0 || !RemoveMoment(*placed, time, 1))
				Print("Usage: bxt_camera_auto_moment_remove <seconds, minutes:seconds or all>");
			Print(MomentsText(*placed));
		}
	}
}
