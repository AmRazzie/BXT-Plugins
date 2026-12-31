#include "plugin.hpp"

#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>

#include "game_menu.hpp"

namespace camera
{
	const bxt_api* api;
	bxt_plugin* plugin;
	std::unique_ptr<BxtGame> game;
	std::unique_ptr<Camera> view;
	std::unique_ptr<Mixer> mixer;
	std::unique_ptr<Recording> recording;
	Cvars cvars;
	std::string* printed = nullptr;

	void Print(const std::string& text)
	{
		if (printed)
			*printed += (printed->empty() ? "" : "\n") + text;
		api->print(plugin, (text + '\n').c_str());
	}

	bool Enabled(bxt_cvar* cvar)
	{
		return api->cvar_float(plugin, cvar) != 0;
	}

	bool PluginHidden()
	{
		return api->version >= 9 && api->hud_hidden(plugin);
	}

	bool KeysOff()
	{
		return api->version >= 9 && api->keys_off(plugin);
	}

	bool NoHud()
	{
		return (Enabled(cvars.hide_hud) && !MenuShowsHud()) || PluginHidden();
	}

	bool GameHudHidden()
	{
		// A video shouldn't have a HUD only because the player uses a pinned menu.
		return Enabled(cvars.hide_hud) && (!MenuShowsHud() || recording->Active());
	}

	float Number(bxt_cvar* cvar, float min, float max)
	{
		const float value = api->cvar_float(plugin, cvar);
		return value != value ? min : std::min(std::max(value, min), max);
	}

	void SetNumber(bxt_cvar* cvar, float number)
	{
		api->cvar_set(plugin, cvar, NumberText(number).c_str());
	}

	std::string Text(bxt_cvar* cvar)
	{
		std::string text(512, '\0');
		text.resize(std::min(api->cvar_string(plugin, cvar, &text[0], text.size()), text.size() - 1));
		return text;
	}

	std::string LowerText(bxt_cvar* cvar)
	{
		char text[32];
		api->cvar_string(plugin, cvar, text, sizeof(text));
		std::string lower(text);
		for (auto& letter : lower)
			letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
		return lower;
	}

	double Now()
	{
		return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	std::string NumberText(double number)
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%g", std::round(number * 1000) / 1000);
		return text;
	}

	std::string DateText()
	{
		char text[64];
		const auto now = std::time(nullptr);
		std::strftime(text, sizeof(text), "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
		return text;
	}

	std::string JoinName(int argc, const char* const* argv)
	{
		std::string name;
		for (int i = 0; i < argc; ++i)
			name += (i > 0 ? " " : "") + std::string(argv[i]);
		return name;
	}

	std::string Map()
	{
		const auto client = game->Client();
		const auto level = client ? client->pfnGetLevelName() : nullptr;
		std::string name = level ? level : "";
		if (name.compare(0, 5, "maps/") == 0)
			name.erase(0, 5);
		if (name.size() > 4 && name.compare(name.size() - 4, 4, ".bsp") == 0)
			name.resize(name.size() - 4);
		return name;
	}

	std::string LoadedMap()
	{
		const auto map = Map();
		if (map.empty())
			Print("Load a map first.");
		return map;
	}

	int TextWidth(const std::string& text)
	{
		int length = 0, height = 0;
		if (const auto client = game->Client())
			client->pfnDrawConsoleStringLen(text.c_str(), &length, &height);
		return length;
	}

	bool HasFunction(const char* name)
	{
		return api->game_function(plugin, name) != nullptr;
	}

	void CallGame(const char* name)
	{
		if (const auto function = reinterpret_cast<void (__cdecl*)()>(api->game_function(plugin, name)))
			function();
	}
}
