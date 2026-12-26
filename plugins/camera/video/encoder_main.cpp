// video-encoder.exe, which makes the videos of the camera. The encoder of Windows needs hundreds of megabytes for a big
// picture, and a 32-bit game doesn't have that much room. Graphics drivers also don't always have a 32-bit encoder.

#define NOMINMAX
#include <Windows.h>
#include <fcntl.h>
#include <io.h>

#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <future>
#include <string>
#include <thread>
#include <vector>

#include "encoder_pipe.hpp"
#include "video.hpp"

using namespace camera;

static bool Read(void* to, size_t size)
{
	return size == 0 || std::fread(to, 1, size, stdin) == size;
}

static int Answer(const std::string& text)
{
	std::printf("%s\n", text.c_str());
	std::fflush(stdout);
	return text.compare(0, 2, "ok") == 0 ? 0 : 1;
}

int wmain(int argc, wchar_t** argv)
{
	if (argc != 10)
		return Answer("The camera plugin uses this program to make videos. It does nothing by itself.");
	_setmode(_fileno(stdin), _O_BINARY);

	VideoFormat format;
	format.width = _wtoi(argv[2]);
	format.height = _wtoi(argv[3]);
	format.fps = _wtoi(argv[4]);
	format.bitrate = _wtoi(argv[5]);
	format.sound_rate = _wtoi(argv[6]);
	format.encoder = static_cast<VideoFormat::Encoder>(_wtoi(argv[7]));
	format.h265 = _wtoi(argv[8]) != 0;
	format.quality = _wtoi(argv[9]);

	// The game waits for the answer, but a driver may never return.
	std::promise<void> started;
	std::thread watchdog([&] {
		if (started.get_future().wait_for(std::chrono::seconds(10)) == std::future_status::timeout) {
			Answer("the encoder doesn't answer, try bxt_camera_record_encoder cpu");
			TerminateProcess(GetCurrentProcess(), 1);
		}
	});

	std::string error;
	const auto encoder = MakeMp4Encoder(argv[1], format, error);
	started.set_value();
	watchdog.join();
	if (!encoder)
		return Answer(error);
	Answer("ok " + encoder->Name());

	Message message;
	std::vector<uint8_t> picture;
	std::vector<int16_t> sound;
	const size_t picture_size = static_cast<size_t>(format.width) * format.height * 3 / 2;
	while (Read(&message, sizeof(message)) && message.type != MessageType::FINISH) {
		if (message.type == MessageType::PICTURE && message.size == picture_size) {
			picture.resize(message.size);
			if (!Read(picture.data(), message.size))
				break;
			if (!encoder->Write(picture, static_cast<int>(message.count)))
				return Answer(encoder->Error());
		} else if (message.type == MessageType::SOUND && message.size % 4 == 0 && message.size < 100000000) {
			sound.resize(message.size / 2);
			if (!Read(sound.data(), message.size))
				break;
			if (!encoder->WriteSound(sound))
				return Answer(encoder->Error());
		} else {
			return Answer("video-encoder.exe is from another version of the plugin");
		}
	}
	return Answer(encoder->Finish() ? "ok" : encoder->Error());
}
