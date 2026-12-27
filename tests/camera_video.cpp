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
static bool BigVideo(const MakeEncoder& make_encoder, const std::filesystem::path& path, int width, int height, int fps)
{
	VideoFormat format;
	format.width = width;
	format.height = height;
	format.fps = fps;
	format.sound_rate = 44100;
	std::vector<uint8_t> pixels(width * height * 4);
	for (size_t i = 0; i < pixels.size(); ++i)
		pixels[i] = static_cast<uint8_t>((i * 7919) >> 9);
	VideoWriter writer(make_encoder, path, width, format);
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

// Makes a video and reads it back.
static int CheckVideo(const MakeEncoder& make_encoder, const std::filesystem::path& path)
{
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
	VideoWriter writer(make_encoder, path, width, format);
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

// Only if there's a path to ffmpeg.exe, which isn't a part of the plugin.
static int TestFfmpeg(const std::filesystem::path& path)
{
	const auto program = _wgetenv(L"BXT_FFMPEG");
	if (!program) {
		std::cout << "Without BXT_FFMPEG there are no tests with ffmpeg.exe." << std::endl;
		return 0;
	}
	const auto with_ffmpeg = [&](const std::filesystem::path& to, const VideoFormat& format, std::string& error) {
		return MakeFfmpegEncoder(program, to, format, error);
	};
	REQUIRE(CheckVideo(with_ffmpeg, path) == 0);
	REQUIRE(BigVideo(with_ffmpeg, path, 2560, 1440, 60));

	using Kind = VideoFormat::Encoder;
	std::string error;
	uintmax_t sizes[2] = {};
	for (const bool h265 : { false, true })
		for (const auto kind : { Kind::AUTO, Kind::GPU, Kind::NVENC, Kind::CPU })
			for (const int quality : { 0, 20, 90 }) {
				VideoFormat format;
				format.width = 640;
				format.height = 360;
				format.fps = 240;
				format.sound_rate = 44100;
				format.encoder = kind;
				format.h265 = h265;
				format.quality = quality;
				const auto encoder = with_ffmpeg(path, format, error);
				std::cout << "ffmpeg " << static_cast<int>(kind) << (h265 ? " H.265: " : " H.264: ") << (encoder ? encoder->Name() : error) << std::endl;
				REQUIRE(encoder || !error.empty());
				REQUIRE(encoder || kind == Kind::GPU || kind == Kind::NVENC);
				if (!encoder)
					break; // The quality doesn't matter then.
				std::vector<uint8_t> picture(640 * 360 * 3 / 2);
				unsigned random = 1;
				for (int i = 0; i < 60; ++i) {
					for (auto& value : picture)
						value = static_cast<uint8_t>(100 + ((random = random * 1103515245 + 12345) >> 26));
					REQUIRE(encoder->WriteSound(std::vector<int16_t>(44100 / 240 * 2)) && encoder->Write(picture, 1));
				}
				const bool finished = encoder->Finish();
				std::cout << encoder->Error() << std::endl;
				REQUIRE(finished);
				if (kind == Kind::CPU && !h265 && quality)
					sizes[quality > 50] = std::filesystem::file_size(path);
			}
	std::cout << "Quality 20: " << sizes[0] << " bytes, 90: " << sizes[1] << " bytes" << std::endl;
	REQUIRE(sizes[0] > 0 && sizes[1] > 2 * sizes[0]);

	// A folder that isn't there, names with other letters and spaces, and the game closes early.
	VideoFormat small_format;
	small_format.width = small_format.height = 320;
	small_format.encoder = Kind::CPU;
	const std::vector<uint8_t> picture(320 * 320 * 3 / 2, 100);
	{
		const auto encoder = with_ffmpeg(path.parent_path() / "no such folder" / "test.mp4", small_format, error);
		REQUIRE(encoder);
		bool works = true;
		for (int i = 0; i < 100 && works; ++i)
			works = encoder->Write(picture, 1);
		REQUIRE(!(works && encoder->Finish()));
		std::cout << encoder->Error() << std::endl;
		REQUIRE(encoder->Error().find("No such file") != std::string::npos);
	}
	const auto other = path.parent_path() / L"k\u00e4mera \u65e5 100% 'a'.mp4";
	{
		const auto encoder = with_ffmpeg(other, small_format, error);
		REQUIRE(encoder && encoder->Write(picture, 60));
	}
	REQUIRE(std::filesystem::file_size(other) >= 1000);
	std::filesystem::remove(other);
	std::filesystem::remove(path);
	// A file that isn't a program.
	REQUIRE(!MakeFfmpegEncoder(PROGRAM L".txt", path, small_format, error));
	std::cout << error << std::endl;
	REQUIRE(error.find("starting ffmpeg.exe") != std::string::npos);
	return 0;
}

int main(int, char** argv)
{
	const auto path = std::filesystem::absolute(argv[0]).parent_path() / "camera-test.mp4";
	std::filesystem::remove(path);

	PrintMemory("Start");
	const auto other_program = [](const std::filesystem::path& to, const VideoFormat& format, std::string& error) {
		return MakeProcessEncoder(PROGRAM, to, format, error);
	};
	REQUIRE(BigVideo(other_program, path, 2560, 1440, 60));
	PrintMemory("End");
	REQUIRE(BigVideo(MakeMp4Encoder, path, 2560, 1440, 30));

	// The file is also finished when the game closes, and errors come from the other program.
	{
		std::string error;
		VideoFormat small_format;
		small_format.width = small_format.height = 320;
		{
			const auto encoder = other_program(path, small_format, error);
			REQUIRE(encoder);
			REQUIRE(encoder->Write(std::vector<uint8_t>(320 * 320 * 3 / 2), 60));
		}
		uintmax_t size = 0;
		for (int i = 0; i < 100 && size < 1000; ++i) {
			Sleep(50);
			std::error_code ignored;
			size = std::filesystem::file_size(path, ignored);
			if (ignored)
				size = 0;
		}
		std::cout << "Closed early: " << size << " bytes" << std::endl;
		REQUIRE(size >= 1000);
		Sleep(500); // Until it's closed.
		REQUIRE(!other_program(path.parent_path() / "no such folder" / "test.mp4", small_format, error));
		std::cout << error << std::endl;
		REQUIRE(error.find("making the file") != std::string::npos);
	}

	// There's no graphics card here, or at least not always.
	{
		const auto make = [&](VideoFormat::Encoder kind, bool h265, int quality, std::string& name, std::string& error) -> uintmax_t {
			VideoFormat format;
			format.width = 640;
			format.height = 360;
			format.encoder = kind;
			format.h265 = h265;
			format.quality = quality;
			name.clear();
			{
				const auto encoder = other_program(path, format, error);
				if (!encoder)
					return 0;
				name = encoder->Name();
				std::vector<uint8_t> picture(640 * 360 * 3 / 2);
				unsigned random = 1;
				for (int i = 0; i < 60; ++i) {
					for (auto& value : picture)
						value = static_cast<uint8_t>(100 + ((random = random * 1103515245 + 12345) >> 26));
					if (!encoder->Write(picture, 1)) {
						error = encoder->Error();
						return 0;
					}
				}
				if (!encoder->Finish()) {
					error = encoder->Error();
					return 0;
				}
			}
			std::error_code ignored;
			const auto size = std::filesystem::file_size(path, ignored);
			REQUIRE(!std::filesystem::exists(path.parent_path() / "camera-test.test.mp4"));
			return size;
		};
		using Kind = VideoFormat::Encoder;
		std::string name, error;
		for (const bool h265 : { false, true })
			for (const auto kind : { Kind::AUTO, Kind::GPU, Kind::NVENC, Kind::CPU }) {
				const auto size = make(kind, h265, 0, name, error);
				std::cout << "Encoder " << static_cast<int>(kind) << (h265 ? " H.265: " : " H.264: ")
					<< (size ? name + ", " + std::to_string(size) + " bytes" : error) << std::endl;
				REQUIRE(size || !error.empty());
				REQUIRE(size || h265 || (kind != Kind::AUTO && kind != Kind::CPU));
				if (kind == Kind::CPU && size)
					REQUIRE(name == "the processor");
			}
		const auto low = make(Kind::CPU, false, 20, name, error), high = make(Kind::CPU, false, 90, name, error);
		std::cout << "Quality 20: " << low << " bytes, 90: " << high << " bytes" << std::endl;
		REQUIRE(low > 0 && high > 2 * low);
	}

	REQUIRE(CheckVideo(other_program, path) == 0);
	return TestFfmpeg(path);
}
