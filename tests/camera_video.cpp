// Makes an MP4 file with the encoder of Windows, and checks what's in it.

#define NOMINMAX
#include <Windows.h>

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <psapi.h>

#include <algorithm>
#include <cmath>
#include <iostream>

#include "video.hpp"

using namespace camera;

#define REQUIRE(condition) \
	do { \
		if (!(condition)) { \
			std::cout << "FAILED: " << __LINE__ << ": " #condition "\n"; \
			return 1; \
		} \
	} while (0)

// Megabytes that this process can still use, and what it uses.
static void PrintMemory(const char* when)
{
	PROCESS_MEMORY_COUNTERS memory = { sizeof(memory) };
	GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
	MEMORYSTATUSEX status = { sizeof(status) };
	GlobalMemoryStatusEx(&status);
	std::cout << when << ": " << memory.PagefileUsage / 1048576 << " MB used, at most " << memory.PeakPagefileUsage / 1048576 << ", "
		<< status.ullAvailVirtual / 1048576 << " MB of addresses free" << std::endl;
}

// The size of a big window.
static bool BigVideo(const std::filesystem::path& path, int width, int height, int fps)
{
	VideoFormat format;
	format.width = width;
	format.height = height;
	format.fps = fps;
	format.sound_rate = 44100;
	std::vector<uint8_t> pixels(width * height * 4);
	for (size_t i = 0; i < pixels.size(); ++i)
		pixels[i] = static_cast<uint8_t>((i * 7919) >> 9);
	VideoWriter writer(MakeMp4Encoder, path, width, format);
	for (int i = 0; i < fps; ++i) {
		writer.AddSound(std::vector<int16_t>(44100 / fps * 2));
		writer.Add(pixels, 1);
		if (i == fps / 2)
			PrintMemory("Halfway");
	}
	const bool finished = writer.Finish();
	std::error_code error;
	std::cout << width << "x" << height << " " << fps << ": " << (finished ? "ok" : writer.Error()) << ", "
		<< std::filesystem::file_size(path, error) << " bytes" << std::endl;
	std::filesystem::remove(path, error);
	return finished;
}

int main(int, char** argv)
{
	const auto path = std::filesystem::absolute(argv[0]).parent_path() / "camera-test.mp4";
	std::filesystem::remove(path);

	PrintMemory("Start");
	bool big = true;
	for (const auto& size : { std::pair<int, int>{ 1920, 1080 }, { 2560, 1440 } })
		for (const int fps : { 30, 60 })
			big = BigVideo(path, size.first, size.second, fps) && big;
	PrintMemory("End");
	REQUIRE(big);

	// White on the top, and black on the bottom. The source is a pixel bigger than the video.
	const int width = 641, height = 361;
	std::vector<uint8_t> pixels(width * height * 4);
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width * 4; ++x)
			pixels[y * width * 4 + x] = y > height / 2 ? 255 : 0;

	VideoFormat format;
	format.width = 640;
	format.height = 360;
	format.sound_rate = 44100;
	VideoWriter writer(MakeMp4Encoder, path, width, format);
	// Ten seconds, with a tone that starts after half of them.
	int written = 0;
	for (int i = 0; i < 400; ++i) {
		const int count = i % 2 + 1;
		std::vector<int16_t> tone(count * 735 * 2);
		for (int j = 0; j < count * 735; ++j, ++written)
			if (written >= 5 * 44100)
				tone[2 * j] = static_cast<int16_t>(10000 * std::sin(written * 0.0627));
		writer.AddSound(std::move(tone));
		writer.Add(pixels, count);
	}
	const bool finished = writer.Finish();
	std::cout << writer.Error() << "\n";
	REQUIRE(finished);

	REQUIRE(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
	REQUIRE(SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE)));
	IMFSourceReader* reader = nullptr;
	REQUIRE(SUCCEEDED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader)));
	IMFMediaType* type = nullptr;
	REQUIRE(SUCCEEDED(MFCreateMediaType(&type)));
	type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
	type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
	const DWORD video = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
	REQUIRE(SUCCEEDED(reader->SetCurrentMediaType(video, nullptr, type)));

	int frames = 0;
	LONGLONG first = 0, last = 0;
	for (;;) {
		DWORD flags = 0;
		LONGLONG time = 0;
		IMFSample* sample = nullptr;
		REQUIRE(SUCCEEDED(reader->ReadSample(video, 0, nullptr, &flags, &time, &sample)));
		if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
			break;
		if (!sample)
			continue;
		if (frames++ == 0)
			first = time;
		last = time;
		IMFMediaBuffer* buffer = nullptr;
		REQUIRE(SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)));
		BYTE* data;
		DWORD size;
		REQUIRE(SUCCEEDED(buffer->Lock(&data, nullptr, &size)));
		REQUIRE(size >= 640u * 360 * 3 / 2);
		REQUIRE(data[640 * 20 + 300] > 220 && data[640 * 340 + 300] < 30);
		buffer->Unlock();
		buffer->Release();
		sample->Release();
	}
	std::cout << frames << " frames, from " << first / 10000 << " to " << last / 10000 << " ms\n";
	REQUIRE(frames == 600);
	REQUIRE(std::abs((last - first) / 10000 - 9983) <= 2);

	IMFMediaType* sound_type = nullptr;
	REQUIRE(SUCCEEDED(MFCreateMediaType(&sound_type)));
	sound_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
	sound_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
	const DWORD sound = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
	REQUIRE(SUCCEEDED(reader->SetCurrentMediaType(sound, nullptr, sound_type)));
	std::vector<int16_t> samples;
	for (;;) {
		DWORD flags = 0;
		IMFSample* sample = nullptr;
		REQUIRE(SUCCEEDED(reader->ReadSample(sound, 0, nullptr, &flags, nullptr, &sample)));
		if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
			break;
		if (!sample)
			continue;
		IMFMediaBuffer* buffer = nullptr;
		REQUIRE(SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)));
		BYTE* data;
		DWORD size;
		REQUIRE(SUCCEEDED(buffer->Lock(&data, nullptr, &size)));
		const auto values = reinterpret_cast<const int16_t*>(data);
		samples.insert(samples.end(), values, values + size / 2);
		buffer->Unlock();
		buffer->Release();
		sample->Release();
	}
	const double seconds = samples.size() / 2 / 44100.0;
	size_t tone_start = 0;
	int other_side = 0;
	for (size_t i = 0; i + 1 < samples.size(); i += 2) {
		if (!tone_start && std::abs(samples[i]) > 3000)
			tone_start = i / 2;
		other_side = std::max(other_side, std::abs(static_cast<int>(samples[i + 1])));
	}
	std::cout << seconds << " seconds of sound, the tone starts at " << tone_start / 44100.0 << "\n";
	REQUIRE(std::abs(seconds - 10) < 0.1);
	REQUIRE(std::abs(tone_start / 44100.0 - 5) < 0.06);
	REQUIRE(other_side < 1000);
	sound_type->Release();
	type->Release();
	reader->Release();
	MFShutdown();
	std::filesystem::remove(path);
	return 0;
}
