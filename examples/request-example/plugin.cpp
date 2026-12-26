// Hooks the same function of the game as ../offer-example, and shows its own count next to the one it gets from there.

#include "../offer-example/offer_example.h"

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

	void BXT_CALL Draw(bxt_plugin*, const char*, void*)
	{
		bxt_screen screen;
		api->screen(plugin, &screen);
		char line[128];
		if (target)
			snprintf(line, sizeof(line), "request-example: counted %d", count);
		else
			snprintf(line, sizeof(line), "request-example: couldn't hook the game's function");
		api->draw_text(plugin, 10, screen.height / 3 + 2 * screen.line_height, line, NULL);

		// The other plugin can be unloaded at any time, so ask every time instead of keeping the pointer.
		const auto other = static_cast<const offer_example*>(
			api->request(plugin, OFFER_EXAMPLE_NAME, OFFER_EXAMPLE_VERSION));
		if (other)
			snprintf(line, sizeof(line), "request-example: offer-example says %d", other->count());
		else
			snprintf(line, sizeof(line), "request-example: offer-example isn't loaded");
		api->draw_text(plugin, 10, screen.height / 3 + 3 * screen.line_height, line, NULL);
	}

	void BXT_CALL OnPluginLoad(bxt_plugin*, const char* name, void*)
	{
		char line[128];
		snprintf(line, sizeof(line), "request-example: %s was loaded.\n", name);
		api->print(plugin, line);
	}

	void BXT_CALL OnPluginUnload(bxt_plugin*, const char* name, void*)
	{
		char line[128];
		snprintf(line, sizeof(line), "request-example: %s is about to be unloaded.\n", name);
		api->print(plugin, line);
	}
}

BXT_PLUGIN_EXPORT int BXT_CALL bxt_plugin_main(const bxt_api* bxt, bxt_plugin* self)
{
	// offer() and request() are in version 5.
	if (bxt->version < 5)
		return 0;

	api = bxt;
	plugin = self;
	if (!api->hook_bxt(plugin, "client:HUD_Init", (void*)HUD_Init, (void**)&next_HUD_Init))
		return 0;
	HookClient(); // For when the game is already running.
	api->on(plugin, BXT_EVENT_HUD, Draw, NULL);
	api->on(plugin, BXT_EVENT_PLUGIN_LOAD, OnPluginLoad, NULL);
	api->on(plugin, BXT_EVENT_PLUGIN_UNLOAD, OnPluginUnload, NULL);
	return 1;
}
