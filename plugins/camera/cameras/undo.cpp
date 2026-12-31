#include "undo.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "game_menu.hpp"
#include "scene.hpp"
#include "setups.hpp"

namespace camera
{
	namespace
	{
		constexpr size_t MOST_STEPS = 50;

		struct Step
		{
			std::string what;
			std::vector<SavedCamera> cameras; // For going back or forward.
		};

		// For each map, demo or folder with its own cameras.
		struct History
		{
			std::vector<Step> done, undone;
			std::vector<SavedCamera> now;
			std::string text; // See CamerasText().
			std::string seen; // Changes that the player maybe isn't done with, since this time.
			double seen_at = 0;
			bool started = false;
		};

		std::map<std::string, History> histories;
		double watched_at = -1;

		// Variables have less digits than the cameras.
		bool Same(double a, double b)
		{
			return std::abs(a - b) <= 0.001 * std::max({ 1.0, std::abs(a), std::abs(b) });
		}

		bool SamePath(const SavedCamera& a, const SavedCamera& b)
		{
			const auto count = [](const SavedCamera& camera) { return camera.path ? camera.path->points.size() : 0; };
			if (count(a) != count(b))
				return false;
			for (size_t i = 0; i < count(a); ++i) {
				const auto &x = a.path->points[i], &y = b.path->points[i];
				const double pairs[][2] = { { x.place.origin.x, y.place.origin.x }, { x.place.origin.y, y.place.origin.y },
					{ x.place.origin.z, y.place.origin.z }, { x.place.angles.x, y.place.angles.x }, { x.place.angles.y, y.place.angles.y },
					{ x.fov, y.fov }, { x.time, y.time } };
				if (!std::all_of(std::begin(pairs), std::end(pairs), [](const auto& pair) { return Same(pair[0], pair[1]); }))
					return false;
			}
			return true;
		}

		Follow::Mode ModeOf(const SavedCamera& camera)
		{
			return camera.follow ? camera.follow->mode : Follow::Mode::OFF;
		}

		// What is different about a camera with the same name, or an empty text.
		std::string Changed(const SavedCamera& before, const SavedCamera& after)
		{
			const auto name = "the camera \"" + after.name + "\"";
			if (ModeOf(before) != ModeOf(after) || (before.follow && after.follow && ModeOf(after) != Follow::Mode::OFF
				&& (before.follow->entity != after.follow->entity || before.follow->what != after.follow->what)))
				return "changing what " + name + " follows";
			if (!SamePath(before, after))
				return "changing the campath of " + name;
			const auto locked = [](const SavedCamera& camera) { return camera.settings.count("locked") != 0; };
			if (locked(before) != locked(after))
				return (locked(after) ? "locking " : "unlocking ") + name;
			// One that follows or has a path moves by itself.
			constexpr int PLACE = 3, ANGLES = 5;
			const int first = ModeOf(after) == Follow::Mode::BEHIND || after.path ? ANGLES : 0;
			const int last = ModeOf(after) == Follow::Mode::LOOK ? PLACE : ANGLES;
			for (int i = first; i < last; ++i)
				if (!Same(before.values[i], after.values[i]))
					return "moving " + name;
			if (!Same(before.values[ANGLES], after.values[ANGLES]))
				return "changing the field of view of " + name;
			auto all = before.settings;
			all.insert(after.settings.begin(), after.settings.end());
			for (const auto& setting : all) {
				const auto a = before.settings.find(setting.first), b = after.settings.find(setting.first);
				if (a == before.settings.end() || b == after.settings.end() || !Same(a->second, b->second))
					return "changing the settings of " + name;
			}
			return "";
		}

		History& Current()
		{
			const auto place = UsedPlace();
			return histories[PlaceText(place)];
		}

		// Returns whether there was a change.
		bool Record(History& history, const std::vector<SavedCamera>& cameras, const std::string& text)
		{
			const auto what = Difference(history.now, cameras);
			if (!what.empty()) {
				history.done.push_back({ what, history.now });
				if (history.done.size() > MOST_STEPS)
					history.done.erase(history.done.begin());
				history.undone.clear();
			}
			history.now = cameras;
			history.text = history.seen = text;
			return !what.empty();
		}

		void Go(bool back)
		{
			if (LoadedMap().empty())
				return;
			UpdateSetup();
			UpdateSettings();
			auto& history = Current();
			const auto cameras = UsedCameras();
			// The last change can be from a moment ago.
			if (history.started)
				Record(history, cameras, CamerasText(cameras));
			auto& from = back ? history.done : history.undone;
			if (from.empty()) {
				Print(back ? "There's nothing to undo." : "There's nothing to redo.");
				return;
			}
			const auto step = from.back();
			from.pop_back();
			(back ? history.undone : history.done).push_back({ step.what, history.now });
			PutCameras(step.cameras);
			history.now = UsedCameras();
			history.text = history.seen = CamerasText(history.now);
			Print((back ? "Took back " : "Did it again: ") + step.what + "." + (back ? " bxt_camera_redo does it again." : ""));
		}
	}

	std::string Difference(const std::vector<SavedCamera>& before, const std::vector<SavedCamera>& after)
	{
		// The ones of a demo can have the same name on more than one map.
		const auto missing = [](const std::vector<SavedCamera>& some, const std::vector<SavedCamera>& others) {
			std::vector<const SavedCamera*> all;
			std::vector<bool> used(others.size());
			for (const auto& camera : some) {
				size_t i = 0;
				while (i < others.size() && (used[i] || others[i].name != camera.name || !SameName(others[i].map, camera.map)))
					++i;
				// One that travels has the map where it is now.
				for (size_t j = 0; i == others.size() && j < others.size(); ++j)
					if (!used[j] && others[j].name == camera.name)
						i = j;
				if (i < others.size())
					used[i] = true;
				else
					all.push_back(&camera);
			}
			return all;
		};
		const auto removed = missing(before, after), added = missing(after, before);
		const auto cameras = [](const std::vector<const SavedCamera*>& some) {
			return some.size() == 1 ? "the camera \"" + some.front()->name + "\"" : std::to_string(some.size()) + " cameras";
		};
		if (removed.size() == 1 && added.size() == 1 && Changed(*removed.front(), *added.front()).empty())
			return "renaming the camera \"" + removed.front()->name + "\" to \"" + added.front()->name + "\"";
		if (!removed.empty() && !added.empty())
			return "replacing the cameras";
		if (!removed.empty())
			return "removing " + cameras(removed);
		if (!added.empty())
			return "adding " + cameras(added);
		std::string what;
		for (const auto& camera : after) {
			auto same = std::find_if(before.begin(), before.end(), [&](const SavedCamera& other) { return other.name == camera.name && SameName(other.map, camera.map); });
			if (same == before.end())
				same = std::find_if(before.begin(), before.end(), [&](const SavedCamera& other) { return other.name == camera.name; });
			const auto changed = Changed(*same, camera);
			if (changed.empty())
				continue;
			if (!what.empty())
				return "changing more than one camera";
			what = changed;
		}
		return what;
	}

	void WatchChanges()
	{
		constexpr double SECONDS = 0.2, SETTLED = 0.4;
		const double now = Now();
		if (Map().empty() || std::abs(now - watched_at) < SECONDS)
			return;
		watched_at = now;
		// Flying a camera is one change, and so is what the player drags or types.
		if ((control::enabled && !freecam::camera) || MenuBusy() || click::Holds())
			return;
		auto& history = Current();
		const auto cameras = UsedCameras();
		const auto text = CamerasText(cameras);
		if (!history.started) {
			history.started = true;
			history.now = cameras;
			history.text = history.seen = text;
			return;
		}
		if (text == history.text) {
			history.seen = text;
			return;
		}
		if (cameras.size() == history.now.size()) {
			if (text != history.seen) {
				history.seen = text;
				history.seen_at = now;
				return;
			}
			if (std::abs(now - history.seen_at) < SETTLED)
				return;
		}
		Record(history, cameras, text);
	}

	bool CanUndo()
	{
		const auto& history = Current();
		return !history.done.empty() || history.seen != history.text;
	}

	void BXT_CALL UndoCommand(bxt_plugin*, int, const char* const*, void*)
	{
		Go(true);
	}

	void BXT_CALL RedoCommand(bxt_plugin*, int, const char* const*, void*)
	{
		Go(false);
	}

	std::vector<Command> UndoCommands()
	{
		return {
			{ "bxt_camera_undo", UndoCommand },
			{ "bxt_camera_redo", RedoCommand },
		};
	}
}
