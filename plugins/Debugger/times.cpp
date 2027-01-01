#include "times.hpp"

#include <algorithm>
#include <cstdio>

namespace debugger
{
	namespace
	{
		constexpr double SLOW_FRAME = 0.02, SLOW_PLUGIN = 0.005; // Seconds.
		constexpr double TIMES_SLOWER = 3;
		constexpr size_t FIRST_FRAMES = 50; // Until it's known what's usual.
		constexpr size_t MOST_SLOW_FRAMES = 10;
		constexpr double SHOWN = 0.0001; // Plugins below this aren't worth a mention.

		std::string Milliseconds(double seconds)
		{
			char text[32];
			std::snprintf(text, sizeof(text), "%.2f ms", seconds * 1000);
			return text;
		}

		std::string Number(double number)
		{
			char text[32];
			std::snprintf(text, sizeof(text), "%.6g", number);
			return text;
		}

		std::string Split(const FrameTimes::Parts& parts, double frames)
		{
			char text[160];
			std::snprintf(text, sizeof(text), "HUD %.2f, world %.2f, frame %.2f, commands and other events %.2f", parts.hud * 1000 / frames,
				parts.world * 1000 / frames, parts.frame * 1000 / frames, parts.other * 1000 / frames);
			return text;
		}

		void Follow(double& usual, double seconds, size_t frames)
		{
			// At first a normal average. After that one slow frame doesn't change much.
			if (frames < FIRST_FRAMES)
				usual += (seconds - usual) / static_cast<double>(frames + 1);
			else
				usual += (std::min(seconds, usual * TIMES_SLOWER + 0.0001) - usual) * 0.02;
		}
	}

	void FrameTimes::Start()
	{
		*this = {};
	}

	void FrameTimes::AddPlugin(size_t index, const char* name, const bxt_plugin_times& times)
	{
		if (index >= plugins.size() || plugins[index].name != name) {
			// Something was loaded or unloaded.
			const auto it = std::find_if(plugins.begin() + std::min(index, plugins.size()), plugins.end(), [&](const auto& plugin) { return plugin.name == name; });
			if (it != plugins.end()) {
				plugins.erase(plugins.begin() + index, it);
			} else {
				Plugin plugin;
				plugin.name = name;
				plugin.before = times;
				plugins.insert(plugins.begin() + std::min(index, plugins.size()), std::move(plugin));
			}
		}

		auto& plugin = plugins[index];
		// The newest frame isn't part of what's usual yet.
		if (plugin.frames++ > 0)
			Follow(plugin.usual, plugin.last.All(), plugin.frames - 2);
		auto& before = plugin.before;
		const auto part = [](double now, double& before) {
			// It starts from zero again if the plugin was loaded again.
			const double result = now >= before ? now - before : now;
			before = now;
			return result;
		};
		plugin.last.hud = part(times.hud, before.hud);
		plugin.last.world = part(times.world, before.world);
		plugin.last.frame = part(times.frame, before.frame);
		plugin.last.other = part(times.other_events, before.other_events) + part(times.commands, before.commands);

		plugin.sum.hud += plugin.last.hud;
		plugin.sum.world += plugin.last.world;
		plugin.sum.frame += plugin.last.frame;
		plugin.sum.other += plugin.last.other;
		plugin.slowest = std::max(plugin.slowest, plugin.last.All());
	}

	void FrameTimes::SetFpsMax(double value)
	{
		// The newest frame may have started before a change.
		previous_fps_max = fps_max;
		fps_max = std::max(value, 0.0);
		if (fps_max == previous_fps_max || fps_max == 0)
			return;
		// What was usual before the change isn't usual now.
		usual = 1 / fps_max;
		measured = std::max(measured, FIRST_FRAMES);
	}

	void FrameTimes::AddFrame(double seconds, size_t plugin_count, bool loaded_map)
	{
		plugins.resize(std::min(plugins.size(), plugin_count));
		// A frame during a change says nothing about what's usual.
		const bool changed = fps_max != previous_fps_max;
		if (measured++ > 0 && !changed && !last_changed)
			Follow(usual, last, measured - 2);
		last_changed = changed;
		last = seconds;
		sum += seconds;
		auto& most = loaded_map ? slowest_load : slowest;
		most = std::max(most, seconds);
		loads += loaded_map;
		lowest_fps_max = frames ? std::min(lowest_fps_max, fps_max) : fps_max;
		highest_fps_max = frames ? std::max(highest_fps_max, fps_max) : fps_max;
		++frames;

		double wanted = 0; // By fps_max.
		for (const double limit : { fps_max, previous_fps_max })
			if (limit > 0)
				wanted = std::max(wanted, 1 / limit);
		slow = !loaded_map && measured >= FIRST_FRAMES && seconds > wanted + SLOW_FRAME && seconds > usual * TIMES_SLOWER;
		for (const auto& plugin : plugins)
			slow |= !SlowPlugin(plugin).empty();
		slow = slow && ++slow_frames <= MOST_SLOW_FRAMES;
	}

	std::string FrameTimes::SlowPlugin(const Plugin& plugin) const
	{
		const double seconds = plugin.last.All();
		if (seconds < SLOW_PLUGIN || plugin.frames < FIRST_FRAMES || seconds < plugin.usual * TIMES_SLOWER)
			return "";
		return "SLOW FRAME: the plugin took " + Milliseconds(seconds) + ", usually " + Milliseconds(plugin.usual) + ". " + Split(plugin.last, 1) + ".";
	}

	std::string FrameTimes::SlowFrame() const
	{
		auto sorted = plugins;
		std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.last.All() > b.last.All(); });
		double rest = last;
		std::string names;
		for (const auto& plugin : sorted) {
			rest -= plugin.last.All();
			if (plugin.last.All() >= SHOWN)
				names += plugin.name + ' ' + Milliseconds(plugin.last.All()) + ", ";
		}
		return "SLOW FRAME: " + Milliseconds(last) + ", usually " + Milliseconds(usual) + (fps_max > 0 ? " with fps_max " + Number(fps_max) : "") + '.'
			+ (plugins.empty() ? "" : " " + names + "everything else " + Milliseconds(std::max(rest, 0.0)) + '.');
	}

	std::string FrameTimes::Summary() const
	{
		if (frames == 0 || sum <= 0)
			return "";
		double all = 0;
		for (const auto& plugin : plugins)
			all += plugin.sum.All();
		char text[160];
		std::snprintf(text, sizeof(text), "%.0f fps, a frame took %.2f ms, the slowest %.2f ms.", static_cast<double>(frames) / sum,
			sum * 1000 / static_cast<double>(frames), slowest * 1000);
		std::string result = text;
		if (!plugins.empty())
			result += " All plugins together took " + Milliseconds(all / static_cast<double>(frames)) + " of it.";
		if (highest_fps_max > 0) {
			result += " fps_max was " + (lowest_fps_max == highest_fps_max ? Number(fps_max)
				: "changed between " + Number(lowest_fps_max) + " and " + Number(highest_fps_max)) + '.';
		}
		if (loads)
			result += " Maps were loaded " + std::to_string(loads) + (loads == 1 ? " time, in " : " times, in at most ") + Milliseconds(slowest_load) + '.';
		if (slow_frames > MOST_SLOW_FRAMES)
			result += " There were " + std::to_string(slow_frames) + " slow frames, and only the first " + std::to_string(MOST_SLOW_FRAMES) + " are listed.";
		return result;
	}

	std::string FrameTimes::Summary(const Plugin& plugin) const
	{
		if (frames == 0)
			return "";
		const auto count = static_cast<double>(frames);
		return "Took " + Milliseconds(plugin.sum.All() / count) + " in a frame, the slowest " + Milliseconds(plugin.slowest) + ". "
			+ Split(plugin.sum, count) + '.';
	}

	std::vector<std::string> FrameTimes::ScreenLines() const
	{
		if (frames == 0 || sum <= 0)
			return {};
		const auto count = static_cast<double>(frames);
		char text[128];
		std::snprintf(text, sizeof(text), "%.0f fps, %.2f ms, slowest %.2f ms", count / sum, sum * 1000 / count, slowest * 1000);
		std::vector<std::string> lines{ text };
		auto sorted = plugins;
		std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.sum.All() > b.sum.All(); });
		for (const auto& plugin : sorted)
			lines.push_back(plugin.name + ": " + Milliseconds(plugin.sum.All() / count) + ", slowest " + Milliseconds(plugin.slowest));
		return lines;
	}

	void FrameTimes::Reset()
	{
		sum = slowest = slowest_load = 0;
		frames = slow_frames = loads = 0;
		slow = false;
		for (auto& plugin : plugins) {
			plugin.sum = {};
			plugin.slowest = 0;
		}
	}
}
