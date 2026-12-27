#include "hud.hpp"

#include <cstdlib>
#include <map>

namespace camera
{
	namespace
	{
		void (__cdecl* next_DrawCrosshair)(int, int);

		// A variable of the game or of Bunnymod XT. Only its number is changed, and not its text. So the console still shows
		// what the player chose, and the game saves that to its config.
		cvar_t* Find(const std::string& name)
		{
			static std::map<std::string, cvar_t*> found;
			auto& cvar = found[name];
			const auto all = static_cast<cvar_t**>(api->get_interface(plugin, "engine:cvar_vars"));
			for (auto it = all ? *all : nullptr; !cvar && it; it = it->next)
				if (it->name && name == it->name)
					cvar = it;
			return cvar;
		}

		void Change(const char* name, float value)
		{
			if (const auto cvar = Find(name))
				cvar->value = value;
		}

		void Restore(const char* name)
		{
			const auto cvar = Find(name);
			if (cvar && cvar->string)
				cvar->value = std::strtof(cvar->string, nullptr);
		}

		bool crosshair_hidden = false;

		void __cdecl DrawCrosshair(int x, int y)
		{
			if (!Enabled(cvars.hide_hud))
				next_DrawCrosshair(x, y);
		}
	}

	HiddenHud::HiddenHud()
	{
		if (!Enabled(cvars.hide_hud))
			return;
		Change("bxt_disable_hud", 1);
		Change("bxt_hud", 0);
	}

	HiddenHud::~HiddenHud()
	{
		if (!Enabled(cvars.hide_hud))
			return;
		Restore("bxt_disable_hud");
		Restore("bxt_hud");
	}

	void UpdateCrosshair()
	{
		// Not every version of the game has DrawCrosshair().
		if (!Enabled(cvars.hide_hud) || HasFunction("engine:DrawCrosshair")) {
			ShowCrosshair();
			return;
		}
		Change("crosshair", 0);
		crosshair_hidden = true;
	}

	void ShowCrosshair()
	{
		if (crosshair_hidden)
			Restore("crosshair");
		crosshair_hidden = false;
	}

	void BXT_CALL HudCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const bool hide = !Enabled(cvars.hide_hud);
		SetNumber(cvars.hide_hud, hide);
		Print(hide ? "The HUD is hidden." : "The HUD is shown.");
	}

	std::vector<Function> HudFunctions()
	{
		return { FUNCTION("engine", DrawCrosshair, nullptr) };
	}
}
