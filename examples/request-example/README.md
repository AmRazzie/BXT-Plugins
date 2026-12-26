# Request example

Hooks the same function of the game as [offer-example](../offer-example), and shows its own count and the one that offer-example gives it. It also prints when another plugin is loaded or unloaded. See [the guide](../../docs/dll-plugins.md#working-with-other-plugins).

Both counts go up while you play, also when you load the plugins in another order or unload one of them. The numbers differ, because each plugin counts from when it was loaded.

It has no commands or variables. Needs plugin API 5.
