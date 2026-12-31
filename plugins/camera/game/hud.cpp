#include "hud.hpp"

#include <cmath>
#include <cstdlib>
#include <map>

#include "game_menu.hpp"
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
		bool crosshair_drawn = false; // By the engine, since the last HUD.
		int huds_without = 0; // How many HUDs in a row there were without the engine's crosshair.
		constexpr int ENOUGH_HUDS = 10;

		// What the game told the engine to draw.
		struct
		{
			bool known = false;
			HSPRITE_HL sprite = 0;
			wrect_t area = {};
			int r = 0, g = 0, b = 0;
		} game_crosshair;

		void (__cdecl* original_SetCrosshair)(HSPRITE_HL, wrect_t, int, int, int);

		void __cdecl SetCrosshair(HSPRITE_HL sprite, wrect_t area, int r, int g, int b)
		{
			game_crosshair = { true, sprite, area, r, g, b };
			original_SetCrosshair(sprite, area, r, g, b);
		}

		bool MovesBxtCross()
		{
			return MovesCrosshair() && !GameHudHidden() && GameNumber("bxt_cross") != 0 && GameNumber("bxt_hud") != 0;
		}

		// Its middle is at that point, like the engine draws it.
		void DrawGameCrosshair(int x, int y)
		{
			const auto client = game->Client();
			if (game_crosshair.known && client && client->pfnSPR_Set && client->pfnSPR_DrawHoles) {
				if (!game_crosshair.sprite)
					return;
				const auto& area = game_crosshair.area;
				client->pfnSPR_Set(game_crosshair.sprite, game_crosshair.r, game_crosshair.g, game_crosshair.b);
				client->pfnSPR_DrawHoles(0, x - (area.right - area.left) / 2, y - (area.bottom - area.top) / 2, &area);
				return;
			}
			constexpr int GAP = 3, LENGTH = 6;
			const Color color = { 1, 1, 1, 0.8f };
			FillRectangle({ x - GAP - LENGTH, y, LENGTH, 1 }, color);
			FillRectangle({ x + GAP + 1, y, LENGTH, 1 }, color);
			FillRectangle({ x, y - GAP - LENGTH, 1, LENGTH }, color);
			FillRectangle({ x, y + GAP + 1, 1, LENGTH }, color);
		}

		void __cdecl DrawCrosshair(int x, int y)
		{
			crosshair_drawn = true;
			// The crosshair of the player doesn't belong to any view of a grid.
			if (GameHudHidden() || view->HasGrid())
				return;
			if (MovesCrosshair()) {
				bxt_screen screen;
				api->screen(plugin, &screen);
				float right, down;
				if (!CrosshairOffset(screen.width, screen.height, right, down))
					return;
				x += static_cast<int>(std::lround(right));
				y += static_cast<int>(std::lround(down));
			}
			next_DrawCrosshair(x, y);
		}
	}

	cvar_t* FindVariable(const char* name)
	{
		return Find(name);
	}

	std::string GameText(const char* name)
	{
		const auto cvar = Find(name);
		return cvar && cvar->string ? cvar->string : "";
	}

	float GameNumber(const char* name)
	{
		return std::strtof(GameText(name).c_str(), nullptr);
	}

	HiddenHud::HiddenHud() : all(GameHudHidden()), cross(MovesBxtCross())
	{
		if (all) {
			Change("bxt_disable_hud", 1);
			Change("bxt_hud", 0);
		}
		if (cross)
			Change("bxt_cross", 0);
	}

	HiddenHud::~HiddenHud()
	{
		if (all) {
			Restore("bxt_disable_hud");
			Restore("bxt_hud");
		}
		if (cross)
			Restore("bxt_cross");
	}

	void HookSetCrosshair()
	{
		static bool tried = false;
		const auto client = game->Client();
		if (tried || !client || !client->pfnSetCrosshair)
			return;
		tried = true;
		Hook(client->pfnSetCrosshair, SetCrosshair, &original_SetCrosshair);
	}

	void UpdateCrosshair()
	{
		if (!GameHudHidden() && !MovesCrosshair()) {
			ShowCrosshair();
			return;
		}
		// Not every version of the game has DrawCrosshair(), or draws its crosshair with it.
		if (!crosshair_hidden && HasFunction("engine:DrawCrosshair") && huds_without < ENOUGH_HUDS)
			return;
		Change("crosshair", 0);
		crosshair_hidden = true;
	}

	void ShowCrosshair()
	{
		if (crosshair_hidden)
			Restore("crosshair");
		crosshair_hidden = false;
		huds_without = 0;
	}

	void DrawOwnCrosshairs(const bxt_screen& screen)
	{
		huds_without = crosshair_drawn ? 0 : huds_without + 1;
		crosshair_drawn = false;
		if (GameHudHidden() || !MovesCrosshair())
			return;
		const bool own = crosshair_hidden && GameNumber("crosshair") != 0, cross = MovesBxtCross();
		float right, down;
		if ((!own && !cross) || !CrosshairOffset(screen.width, screen.height, right, down))
			return;
		const auto x = std::lround(right), y = std::lround(down);
		if (own)
			DrawGameCrosshair(screen.width / 2 + static_cast<int>(x), screen.height / 2 + static_cast<int>(y));
		if (cross)
			DrawBxtCross(screen.width / 2.0f + x, screen.height / 2.0f + y);
	}

	std::string CrosshairStatus()
	{
		std::string text = std::string("Crosshair: ") + (!HasFunction("engine:DrawCrosshair") ? "not found" : huds_without >= ENOUGH_HUDS ? "not drawn" : "drawn")
			+ ", replaced: " + (crosshair_hidden ? "yes" : "no") + ", picture: "
			+ (!game_crosshair.known ? "unknown" : game_crosshair.sprite ? "yes" : "none") + ", bxt_cross: " + (GameNumber("bxt_cross") != 0 ? "yes" : "no");
		if (!MovesCrosshair())
			return text + ", moved: no";
		bxt_screen screen;
		api->screen(plugin, &screen);
		float right, down;
		return text + ", moved: " + (CrosshairOffset(screen.width, screen.height, right, down) ? NumberText(right) + " " + NumberText(down) : "behind")
			+ ", " + AimStatus();
	}

	void BXT_CALL HudCommand(bxt_plugin*, int, const char* const*, void*)
	{
		const bool hide = !Enabled(cvars.hide_hud);
		SetNumber(cvars.hide_hud, hide);
		StopShowingHud();
		Print(hide ? "The HUD is hidden." : "The HUD is shown.");
	}

	std::vector<Function> HudFunctions()
	{
		return { FUNCTION("engine", DrawCrosshair, nullptr) };
	}
}
