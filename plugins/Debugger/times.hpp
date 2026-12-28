#pragma once

// How long the frames of the game take, and how much of that each plugin uses.

#include <cstddef>
#include <string>
#include <vector>

#include <bxt_plugin.h>

namespace debugger
{
	class FrameTimes
	{
	public:
		// Seconds in one frame, or in many.
		struct Parts
		{
			double hud = 0, world = 0, frame = 0, other = 0;
			double All() const { return hud + world + frame + other; }
		};
		struct Plugin
		{
			std::string name;
			Parts last; // The newest frame.
			Parts sum;
			double slowest = 0;
			double usual = 0; // An average of the last frames that changes slowly.
			size_t frames = 0;
			bxt_plugin_times before = {};
		};

		// Forgets everything.
		void Start();
		// Call these every frame. The index is the one of the plugin in the plugin system.
		void AddPlugin(size_t index, const char* name, const bxt_plugin_times& times);
		// The variable fps_max of the game, or 0 if it's not known. Lower values make the frames longer on purpose.
		void SetFpsMax(double value);
		// Loading a map always takes long, so it's only counted for the summary.
		void AddFrame(double seconds, size_t plugin_count, bool loaded_map = false);

		// Whether the newest frame was slow enough to be noticed. Only the first ones between two summaries count.
		bool IsSlow() const { return slow; }
		std::string SlowFrame() const;
		// The same for one plugin, or empty.
		std::string SlowPlugin(const Plugin& plugin) const;

		// These are about the frames since the last Reset().
		double Seconds() const { return sum; }
		std::string Summary() const;
		std::string Summary(const Plugin& plugin) const;
		// Short lines for the screen. The plugins that take the longest are first.
		std::vector<std::string> ScreenLines() const;
		void Reset();

		const std::vector<Plugin>& Plugins() const { return plugins; }

	private:
		std::vector<Plugin> plugins;
		double last = 0, sum = 0, slowest = 0, slowest_load = 0, usual = 0;
		double fps_max = 0, previous_fps_max = 0;
		double lowest_fps_max = 0, highest_fps_max = 0;
		size_t frames = 0;
		size_t measured = 0; // Since Start().
		size_t slow_frames = 0, loads = 0;
		bool slow = false;
		bool last_changed = false; // Whether fps_max changed in the newest frame.
	};
}
