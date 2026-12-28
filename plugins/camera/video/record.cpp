#include "record.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "demo.hpp"
#include "game_menu.hpp"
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
			Print((recording->Settings().view == RecordSettings::View::BOTH ? "The videos are " : "The video is ") + description + ".");
		}

		// The demo or the folder of demos that plays, or the map.
		std::string StartOfName()
		{
			if (!game->PlayingDemo())
				return Map();
			const auto folder = demo::PlayingFolder();
			auto name = folder.count > 0 && !folder.folder.empty() ? folder.folder : demo::name;
			std::replace(name.begin(), name.end(), '\\', '/');
			while (!name.empty() && name.back() == '/')
				name.pop_back();
			name = name.substr(name.rfind('/') + 1);
			return name.empty() ? Map() : name;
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

	bool HasFfmpeg()
	{
		std::error_code error;
		return std::filesystem::exists(plugin_folder / "ffmpeg.exe", error);
	}

	void StopRecording()
	{
		if (!recording->Active())
			return;
		const auto settings = recording->Settings();
		const auto all = settings.Files();
		std::string files;
		for (const auto& file : all)
			files += (files.empty() ? "" : ", ") + (all.size() > 1 ? file.filename() : file).u8string();
		if (all.size() > 1)
			files = settings.folder.u8string() + ", with " + files;
		const bool saved_video = recording->Stop();
		TellDescription();
		if (saved_video) {
			Print((all.size() > 1 ? "Saved the folder, " : "Saved the video, ") + TimeText(recording->Seconds()) + ": " + files);
			return;
		}
		// This only removes it if nothing is in there.
		std::error_code ignored;
		if (all.size() > 1)
			std::filesystem::remove(settings.folder, ignored);
		const auto error = recording->Error();
		Print("The recording stopped because " + (error.empty() ? "the camera's view was never drawn" : error) + ".");
		if (!error.empty() && recording->Seconds() > 0)
			Print("What was recorded before that may be in " + files);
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
		const auto date = name.empty() ? DateText() : "";
		if (!date.empty())
			name = StartOfName();
		else if (!SavedCameras::ValidName(name) || name.find_first_of("/:*?<>|") != std::string::npos) {
			Print("Usage: bxt_camera_record [name], where the name can be used for a file");
			return;
		}

		std::error_code error;
		const auto videos = plugin_folder / "videos";
		RecordSettings settings;
		settings.folder = videos;
		settings.name = name;
		settings.date = date;
		using View = RecordSettings::View;
		settings.view = static_cast<View>(static_cast<int>(Number(cvars.record_view, 0, 2)));
		settings.hud = Enabled(cvars.record_hud);
		settings.sound = static_cast<RecordSettings::Sound>(static_cast<int>(Number(cvars.record_sound_from, 0, 2)));
		settings.sound_file = Enabled(cvars.record_sound_file);
		settings.mixer = Enabled(cvars.record_sound) ? mixer.get() : nullptr;
		settings.ears = [](bool player) {
			const auto& place = player || !shown ? player_view : shown->place;
			return Ears{ place.origin, place.angles, player };
		};
		// More than one file goes into a folder.
		if (settings.Files().size() > 1)
			settings.folder /= std::filesystem::u8path(name + (date.empty() ? "" : "_" + date));
		for (const auto& file : settings.Files())
			if (std::filesystem::exists(file, error)) {
				Print("There's already a file with this name: " + file.u8string());
				return;
			}
		auto& format = settings.format;
		if (!ReadVideoSettings(format))
			return;
		if (format.ffmpeg && !HasFfmpeg()) {
			Print("There's no ffmpeg.exe in the plugin's folder, so the encoder of Windows makes the video. It can fail for big videos.\n"
				"You can get ffmpeg here: " + std::string(FFMPEG_PAGE) + "\nbxt_camera_ffmpeg opens that page.");
			AskForFfmpeg();
		}
		std::filesystem::create_directories(settings.folder, error);
		if (!std::filesystem::is_directory(settings.folder, error)) {
			Print("The folder for the files couldn't be made: " + settings.folder.u8string());
			return;
		}
		told_description = false;
		settings.max_height = static_cast<int>(Number(cvars.record_height, 0, 16384));
		recording->Start(settings);
		const char* const what[] = { "the camera's view", "the main view with the camera's picture", "the camera's view and the main view" };
		Print(std::string("Recording ") + what[static_cast<int>(settings.view)] + ". Run bxt_camera_record again to stop.");
	}

	void UpdateRecording()
	{
		TellDescription();
		if (recording->Failed())
			StopRecording();
	}
}
