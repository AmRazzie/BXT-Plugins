#include "hud.hpp"

#include <cmath>
#include <cstdlib>
#include <map>

#include "menu.hpp"
#include "scene.hpp"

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
			if (Enabled(cvars.hide_hud))
				return;
			if (MovesCrosshair()) {
				bxt_screen screen;
				api->screen(plugin, &screen);
				float right, down;
				if (!CrosshairOffset(screen.width, right, down))
					return;
				x += static_cast<int>(std::lround(right));
				y += static_cast<int>(std::lround(down));
			}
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
		if ((!Enabled(cvars.hide_hud) && !MovesCrosshair()) || HasFunction("engine:DrawCrosshair")) {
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

	void DrawOwnCrosshair(const bxt_screen& screen)
	{
		if (Enabled(cvars.hide_hud) || !crosshair_hidden || !MovesCrosshair())
			return;
		const auto wanted = Find("crosshair");
		float right, down;
		if ((wanted && wanted->string && std::strtof(wanted->string, nullptr) == 0) || !CrosshairOffset(screen.width, right, down))
			return;
		const int x = screen.width / 2 + static_cast<int>(std::lround(right)), y = screen.height / 2 + static_cast<int>(std::lround(down));
		constexpr int GAP = 3, LENGTH = 6;
		const Color color = { 1, 1, 1, 0.8f };
		FillRectangle({ x - GAP - LENGTH, y, LENGTH, 1 }, color);
		FillRectangle({ x + GAP + 1, y, LENGTH, 1 }, color);
		FillRectangle({ x, y - GAP - LENGTH, 1, LENGTH }, color);
		FillRectangle({ x, y + GAP + 1, 1, LENGTH }, color);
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
