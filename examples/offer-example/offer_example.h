// What offer-example gives to other DLL plugins. Copy this file to your plugin to use it.
#ifndef OFFER_EXAMPLE_H
#define OFFER_EXAMPLE_H

#include <bxt_plugin.h>

#define OFFER_EXAMPLE_NAME "offer-example"
// Only add functions to the end, and increase the version when that happens.
#define OFFER_EXAMPLE_VERSION 1

typedef struct offer_example
{
	// How many times the game has asked for the player's movement since the plugin was loaded.
	int (BXT_CALL *count)();
} offer_example;

#endif
