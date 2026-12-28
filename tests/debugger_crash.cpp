// Makes mistakes on purpose, for the tests of Debugger.

#include <Windows.h>

#include <stdexcept>

#include <bxt_plugin.h>

static volatile int zero;

#ifdef _MSC_VER
#pragma warning(disable : 4717) // The function without an end.
#define KEEP __declspec(noinline)
#else
#define KEEP __attribute__((noinline))
#endif

static KEEP int Endless(volatile int* previous)
{
	volatile int here[64];
	here[0] = *previous + 1;
	return Endless(here) + here[0];
}

BXT_PLUGIN_EXPORT int BXT_CALL Read()
{
	int* volatile nothing = nullptr;
	return nothing[3];
}

BXT_PLUGIN_EXPORT int BXT_CALL Write()
{
	int* volatile gone = reinterpret_cast<int*>(0x7FFF0000);
	*gone = 1;
	return 0;
}

BXT_PLUGIN_EXPORT int BXT_CALL Call()
{
	int (*volatile function)() = nullptr;
	return function() + 1;
}

BXT_PLUGIN_EXPORT int BXT_CALL Divide()
{
	return 1 / zero;
}

BXT_PLUGIN_EXPORT int BXT_CALL Overflow()
{
	return Endless(&zero);
}

// The game's own code crashes with what the plugin gives it.
BXT_PLUGIN_EXPORT int BXT_CALL Give(int (BXT_CALL *game)(int*))
{
	return game(nullptr) + 1;
}

BXT_PLUGIN_EXPORT int BXT_CALL Nothing()
{
	return 0;
}
