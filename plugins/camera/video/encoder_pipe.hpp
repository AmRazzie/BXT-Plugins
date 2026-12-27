#pragma once

#include <cstdint>

// How the plugin talks to video-encoder.exe. The messages go to its input. It answers with one line of text when it's
// ready, "ok " and the name of the encoder, and with "ok" when the file is finished. If something goes wrong, it answers
// with what it was and closes. ENCODER.md also explains this.
namespace camera
{
	enum class MessageType : uint32_t
	{
		PICTURE, // NV12, for count frames.
		SOUND, // 16-bit samples for the left and the right side.
		FINISH, // Also happens if the input is closed, for example because the game crashed.
	};

	struct Message
	{
		MessageType type;
		uint32_t count;
		uint32_t size; // Bytes after this.
	};
}
