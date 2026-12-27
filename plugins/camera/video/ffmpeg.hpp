#pragma once

#include <string>
#include <vector>

#include "video.hpp"

// What ffmpeg.exe needs to know. This is separate from starting it, so that it can be tested everywhere.
namespace camera
{
	struct FfmpegEncoder
	{
		VideoFormat::Encoder kind;
		const char* h264;
		const char* h265;
		const char* name;
	};
	// The ones to try for this setting, the best one first.
	std::vector<FfmpegEncoder> FfmpegEncoders(VideoFormat::Encoder setting);

	std::vector<std::string> FfmpegArguments(const VideoFormat& format, const FfmpegEncoder& encoder, const std::string& path);
	// Makes some grey pictures and no file, to see if the encoder works.
	std::vector<std::string> FfmpegTestArguments(const VideoFormat& format, const FfmpegEncoder& encoder);

	// The pictures and the sound go to its standard input as a Matroska video without compression. With two pipes, ffmpeg
	// can wait for more sound while the plugin waits until ffmpeg takes the next picture.
	std::vector<uint8_t> VideoStart(const VideoFormat& format);
	enum class VideoTrack { PICTURES = 1, SOUND = 2 };
	// Comes before the bytes of a picture or of sound. The time is in seconds.
	std::vector<uint8_t> VideoPart(VideoTrack track, double time, size_t size);

	// The first lines that it printed, without the addresses of its parts.
	std::string FfmpegError(const std::string& printed);
}
