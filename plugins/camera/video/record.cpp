#include "record.hpp"

#include <cstdio>
#include <ctime>

#include "scene.hpp"
#include "times.hpp"

namespace camera
{
	namespace
	{
		// The console shows it once for each video.
		bool told_description = false;

		void TellDescription()
		{
			const auto description = told_description ? "" : recording->Description();
			if (description.empty())
				return;
			told_description = true;
			Print("The video is " + description + ".");
		}

		// Prints what's wrong and returns false if a setting isn't possible.
		bool ReadVideoSettings(VideoFormat& format)
		{
			format.fps = static_cast<int>(Number(cvars.record_fps, 10, 240));
			format.bitrate = static_cast<int>(Number(cvars.record_bitrate, 1, 200) * 1000000);
			format.quality = static_cast<int>(Number(cvars.record_quality, 0, 100));

			format.ffmpeg = Enabled(cvars.record_ffmpeg);

			const auto encoder = LowerText(cvars.record_encoder);
			if (encoder == "auto")
				format.encoder = VideoFormat::Encoder::AUTO;
			else if (encoder == "gpu")
				format.encoder = VideoFormat::Encoder::GPU;
			else if (encoder == "nvenc")
				format.encoder = VideoFormat::Encoder::NVENC;
			else if (encoder == "cpu")
				format.encoder = VideoFormat::Encoder::CPU;
			else {
				Print("bxt_camera_record_encoder can be auto, gpu, nvenc or cpu.");
				return false;
			}

			const auto codec = LowerText(cvars.record_codec);
			format.h265 = codec == "h265";
			if (!format.h265 && codec != "h264") {
				Print("bxt_camera_record_codec can be h264 or h265.");
				return false;
			}
			return true;
		}
	}

	void StopRecording()
	{
		if (!recording->Active())
			return;
		const auto path = recording->Path().u8string();
		const bool saved_video = recording->Stop();
		TellDescription();
		if (saved_video) {
			Print("Saved the video, " + TimeText(recording->Seconds()) + ": " + path);
			return;
		}
		const auto error = recording->Error();
		Print("The recording stopped because " + (error.empty() ? "the camera's view was never drawn" : error) + ".");
		if (!error.empty() && recording->Seconds() > 0)
			Print("What was recorded before that may be in " + path);
	}

	void BXT_CALL RecordCommand(bxt_plugin*, int argc, const char* const* argv, void*)
	{
		if (recording->Active()) {
			StopRecording();
			return;
		}
		if (!freecam::camera && !FindCamera())
			return;

		auto name = JoinName(argc, argv);
		if (name.empty()) {
			name = Map() + "_" + DateText();
		}
		if (!SavedCameras::ValidName(name) || name.find_first_of("/:*?<>|") != std::string::npos) {
			Print("Usage: bxt_camera_record [name], where the name can be used for a file");
			return;
		}

		std::error_code error;
		const auto videos = plugin_folder / "videos";
		std::filesystem::create_directories(videos, error);
		const auto path = videos / std::filesystem::u8path(name + ".mp4");
		if (std::filesystem::exists(path, error)) {
			Print("There's already a video with this name: " + path.u8string());
			return;
		}
		VideoFormat format;
		if (!ReadVideoSettings(format))
			return;
		if (format.ffmpeg && !std::filesystem::exists(plugin_folder / "ffmpeg.exe", error))
			Print("There's no ffmpeg.exe in the plugin's folder, so the encoder of Windows makes the video. It can fail for big videos. ENCODER.md tells how to get ffmpeg.");
		told_description = false;
		recording->Start(path, format, static_cast<int>(Number(cvars.record_height, 0, 16384)),
			Enabled(cvars.record_sound) ? mixer.get() : nullptr);
		Print("Recording the camera's view. Run bxt_camera_record again to stop.");
	}

	void UpdateRecording()
	{
		TellDescription();
		if (recording->Failed())
			StopRecording();
	}
}
