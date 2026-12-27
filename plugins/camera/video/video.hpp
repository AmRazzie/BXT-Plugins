#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace camera
{
	struct VideoFormat
	{
		int width = 0, height = 0; // Even numbers.
		int fps = 60;
		int bitrate = 20000000; // Bits in a second.
		int sound_rate = 0; // 0 for a video without sound.
		// AUTO uses the graphics card if it can, with an NVIDIA card first, and otherwise the processor.
		enum class Encoder { AUTO, GPU, NVENC, CPU } encoder = Encoder::AUTO;
		bool h265 = false; // Otherwise H.264.
		bool ffmpeg = true; // With ffmpeg.exe if the player has it.
		int quality = 0; // From 1 to 100 for the same quality all the time, or 0 for using the bitrate.
	};

	// Writes a video file. Everything is called on the same thread.
	class Encoder
	{
	public:
		virtual ~Encoder() = default;
		// The picture is NV12, and stays for count frames.
		virtual bool Write(const std::vector<uint8_t>& picture, int count) = 0;
		// For the left and the right side. Comes before the pictures that belong to it.
		virtual bool WriteSound(const std::vector<int16_t>& samples) = 0;
		// Without this, the file can't be played.
		virtual bool Finish() = 0;
		// What makes the video, for the player.
		virtual std::string Name() const { return ""; }
		// What went wrong, after one of these returned false.
		virtual std::string Error() const { return "the video couldn't be written"; }
	};

	using MakeEncoder = std::function<std::unique_ptr<Encoder>(const std::filesystem::path&, const VideoFormat&, std::string& error)>;

	// Makes MP4 files with the encoder of Windows. Returns nullptr if it's not possible.
	std::unique_ptr<Encoder> MakeMp4Encoder(const std::filesystem::path& path, const VideoFormat& format, std::string& error);
	// The same, but in another program, video-encoder.exe. If the game closes, it still finishes the file.
	std::unique_ptr<Encoder> MakeProcessEncoder(const std::filesystem::path& program, const std::filesystem::path& path,
		const VideoFormat& format, std::string& error);
	// The same with ffmpeg.exe, which the player can download.
	std::unique_ptr<Encoder> MakeFfmpegEncoder(const std::filesystem::path& program, const std::filesystem::path& path,
		const VideoFormat& format, std::string& error);

	// From BGRA with the bottom row first, to the format that encoders use. The source can be a pixel bigger.
	void ToNv12(const std::vector<uint8_t>& from, int from_width, const VideoFormat& format, std::vector<uint8_t>& to);

	// Tells when the video needs a new picture. It follows the time in the game, so the video isn't too fast or slow when
	// the game doesn't keep up, for example with host_framerate.
	class FrameClock
	{
	public:
		explicit FrameClock(int fps) : fps(fps) {}

		// How many frames of the video the next picture is for.
		int Advance(double seconds);
		long long Frames() const { return frames; }
		double Seconds() const { return static_cast<double>(frames) / fps; }

	private:
		int fps;
		double elapsed = 0;
		long long frames = 0;
	};

	// Encodes on another thread, so the game doesn't wait for it.
	class VideoWriter
	{
	public:
		VideoWriter(MakeEncoder make_encoder, std::filesystem::path path, int source_width, VideoFormat format);
		~VideoWriter();

		// An old buffer, to not make a new one for each picture.
		std::vector<uint8_t> Buffer();
		// Waits if the encoder is too far behind.
		void Add(std::vector<uint8_t> pixels, int count);
		void AddSound(std::vector<int16_t> samples);
		// Waits until the file is ready. Returns false if something went wrong at any time.
		bool Finish();
		bool Failed();
		std::string Error();
		// Empty until the encoder is ready.
		std::string EncoderName();

	private:
		struct Picture
		{
			std::vector<uint8_t> pixels;
			int count;
			std::vector<int16_t> sound; // Instead of a picture.
		};

		void Run();

		const MakeEncoder make_encoder;
		const std::filesystem::path path;
		const int source_width;
		const VideoFormat format;

		std::mutex mutex;
		std::condition_variable changed;
		std::deque<Picture> pictures;
		std::vector<std::vector<uint8_t>> old_buffers;
		bool finishing = false;
		bool failed = false;
		std::string error, encoder_name;
		std::thread thread;
	};
}
