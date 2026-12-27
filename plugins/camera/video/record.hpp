// Recording the camera's view and its sound.
#pragma once

#include "plugin.hpp"

namespace camera
{
	void StopRecording();
	// In every frame.
	void UpdateRecording();
	void BXT_CALL RecordCommand(bxt_plugin*, int argc, const char* const* argv, void*);

	// The sounds of the server, for videos and for demos.
	void HookServerSounds();
	// The sounds of the player's own weapons.
	void HookEventSounds();
	std::vector<Function> SoundFunctions();
}
