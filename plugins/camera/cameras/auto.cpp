// Selects the next camera without the player.

#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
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

			bool MovesBehindPlayer(const PlacedCamera& camera)
			{
				return camera.follow.mode == Follow::Mode::BEHIND && camera.follow.entity == 0 && camera.settings.wait == 0;
			}

			bool TakesPart(const PlacedCamera& camera)
			{
				return camera.settings.auto_use != 0 && (!camera.away || camera.Travels());
			}

			void Select(CameraList& list, size_t number)
			{
				const auto old = list.Selected();
				if (old->id == list.At(number).id)
					return;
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
			bool SelectNext(CameraList& list)
			{
				const auto& all = list.All();
				const size_t selected = list.Selected() - all.data();
				std::vector<size_t> others;
				for (size_t i = 1; i < all.size(); ++i)
					if (TakesPart(all[(selected + i) % all.size()]))
						others.push_back((selected + i) % all.size());
				if (others.empty())
					return false;
				Select(list, others[list.Selected()->settings.auto_random != 0 ? Random(static_cast<int>(others.size())) : 0]);
				return true;
			}

			// The nearest one that stands somewhere and sees the player.
			bool SelectSeeing(CameraList& list)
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
				Select(list, seeing[list.Selected()->settings.auto_random != 0 ? Random(static_cast<int>(seeing.size())) : 0].second);
				return true;
			}

			void SelectForView(CameraList& list)
			{
				const auto& selected = *list.Selected();
				if (MovesBehindPlayer(selected)) {
					// This is only for when no other camera sees the player, but it also stays for a moment.
					if (now.selected >= selected.settings.auto_lost)
						SelectSeeing(list);
					return;
				}
				if (now.lost < selected.settings.auto_lost || SelectSeeing(list))
					return;
				const auto& all = list.All();
				const auto behind = std::find_if(all.begin(), all.end(), [](const PlacedCamera& camera) {
					return TakesPart(camera) && MovesBehindPlayer(camera);
				});
				if (behind != all.end())
					Select(list, behind - all.begin());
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
				Select(list, number);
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
			// The player changes the cameras.
			bool Waits()
			{
				return control::enabled || MenuShowsCameras();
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
					list.SelectAt(first == all.end() ? 0 : first - all.begin());
				}
				UpdateSettings();
				now = {};
				last_moment = {};
			}

			void Step(double passed)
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
				if (when != When::TIME) {
					const bool sees = SeesPlayer(selected);
					now.lost = sees ? 0 : now.lost + passed;
					if (now.seen)
						now.since_seen += passed;
					now.seen |= sees;
				}
				if (when == When::VIEW) {
					SelectForView(list);
				} else if (when == When::SEEN && !now.seen) {
					// The player may never come here, for example because they were here before.
					if (settings.auto_wait > 0 && now.selected >= settings.auto_wait && !SelectSeeing(list) && !SelectNext(list))
						now = {};
				} else if ((when == When::TIME ? now.selected : now.since_seen) >= settings.auto_seconds && !SelectNext(list)) {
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
			if (!demo_started || (Waits() && demo::Moving()))
				return;
			demo_started = false;
			constexpr double START = 1;
			if (On() && !control::enabled && (!Waits() || demo::GetTimeline().position < START))
				SelectFirst();
		}

		void Update(double passed)
		{
			if (!On() || Waits())
				return;
			SelectForDemo(cameras[Map()]);
			// While a demo goes somewhere else, much time passes in every frame.
			constexpr double STEP = 0.1;
			constexpr int MOST_STEPS = 50;
			const int steps = std::min(static_cast<int>(passed / STEP) + 1, MOST_STEPS);
			for (int i = 0; i < steps; ++i)
				Step(passed / steps);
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
			if (Waits())
				text = "stands still while you fly a camera or change its settings. ";
			const auto after = [](double time, float whole) { return NumberText(static_cast<float>(time)) + " of " + NumberText(whole) + " seconds"; };
			switch (static_cast<When>(settings.auto_when)) {
			case When::NEVER: return text + name + "never switches";
			case When::TIME: return text + name + "switches after its time, " + after(now.selected, settings.auto_seconds);
			case When::SEEN:
				return text + name + (now.seen ? "saw you, " + after(now.since_seen, settings.auto_seconds)
					: "didn't see you yet, " + after(now.selected, settings.auto_wait));
			case When::VIEW:
				return text + name + (now.lost > 0 ? "doesn't see you, " + after(now.lost, settings.auto_lost) : "sees you");
			}
			return text;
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
