// Makes an MP4 file with the encoder of Windows, and checks what's in it.

#define NOMINMAX
#include <Windows.h>

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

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

int main(int, char** argv)
{
	const auto path = std::filesystem::absolute(argv[0]).parent_path() / "camera-test.mp4";
	std::filesystem::remove(path);

	// White on the top, and black on the bottom. The source is a pixel bigger than the video.
	const int width = 641, height = 361;
	std::vector<uint8_t> pixels(width * height * 4);
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width * 4; ++x)
			pixels[y * width * 4 + x] = y > height / 2 ? 255 : 0;

	VideoFormat format;
	format.width = 640;
	format.height = 360;
	VideoWriter writer(MakeMp4Encoder, path, width, format);
	for (int i = 0; i < 40; ++i)
		writer.Add(pixels, i % 2 + 1);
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
	REQUIRE(frames == 60);
	REQUIRE(std::abs((last - first) / 10000 - 983) <= 2);
	type->Release();
	reader->Release();
	MFShutdown();
	std::filesystem::remove(path);
	return 0;
}
