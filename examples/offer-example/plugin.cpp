// Counts how often the game asks for the player's movement, and offers the number to other plugins.
// ../request-example uses it, and hooks the same function of the game.

#include "offer_example.h"

#include <hlsdk.hpp>

#include <stdio.h>

namespace
{
	const bxt_api* api;
	bxt_plugin* plugin;
	void* target;
	int count;

	void (__cdecl* original_CL_CreateMove)(float frametime, usercmd_t* cmd, int active);
	void (__cdecl* next_HUD_Init)();

	void __cdecl CL_CreateMove(float frametime, usercmd_t* cmd, int active)
	{
		++count;
		original_CL_CreateMove(frametime, cmd, active);
	}

	void HookClient()
	{
		target = api->symbol(plugin, "client", "CL_CreateMove");
		if (target && !api->hook(plugin, target, (void*)CL_CreateMove, (void**)&original_CL_CreateMove))
			target = NULL;
	}

	// The game can load its client library again, and then the function has to be hooked again.
	void __cdecl HUD_Init()
	{
		if (target)
			api->unhook(plugin, target);
		HookClient();
		next_HUD_Init();
	}

	int BXT_CALL Count()
	{
		return count;
	}

	const offer_example functions = { Count };

	void BXT_CALL Draw(bxt_plugin*, const char*, void*)
	{
		bxt_screen screen;
		api->screen(plugin, &screen);
		char line[128];
		if (target)
			snprintf(line, sizeof(line), "offer-example: counted %d", count);
		else
			snprintf(line, sizeof(line), "offer-example: couldn't hook the game's function");
		api->draw_text(plugin, 10, screen.height / 3, line, NULL);
	}
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* self)
{
	// offer() and request() are in version 5.
	if (bxt->version < 5)
		return 0;

	api = bxt;
	plugin = self;
	if (!api->offer(plugin, OFFER_EXAMPLE_NAME, OFFER_EXAMPLE_VERSION, &functions))
		return 0;
	if (!api->hook_bxt(plugin, "client:HUD_Init", (void*)HUD_Init, (void**)&next_HUD_Init))
		return 0;
	HookClient(); // For when the game is already running.
	api->on(plugin, BXT_EVENT_HUD, Draw, NULL);
	return 1;
}
