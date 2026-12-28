#pragma once

#include <functional>
#include <memory>
#include <string>

#include "camera.hpp"
#include "capture.hpp"
#include "sound.hpp"
#include "video.hpp"
#include "wave_file.hpp"

namespace camera
{
	struct RecordSettings
	{
		enum class View { CAMERA,
			MAIN, // What's on the screen, with the camera's picture in the corner.
			BOTH }; // The camera, and the player's view without that picture in a second video.
		enum class Sound { CAMERA, PLAYER,
			OWN }; // The video of each view has what is heard there.

		// The folder and the name, without the end that tells what kind of file it is.
		std::filesystem::path path;
		// The width, height and sound rate aren't used. The video has the size of the window, but it's made smaller if it's
		// higher than max_height, unless that's 0.
		VideoFormat format;
		int max_height = 0;
		View view = View::CAMERA;
		bool hud = false; // In the main view.
		Sound sound = Sound::CAMERA;
		bool sound_file = false; // Instead of having it in the video.
		Mixer* mixer = nullptr; // For the sound, or nullptr for none.
		std::function<Ears(bool player)> ears; // Where the player or the camera is now.

		// All files that this makes.
		std::vector<std::filesystem::path> Files() const;
	};

	// Records the camera's view, the main view or both to videos.
	class Recording
	{
	public:
		explicit Recording(MakeEncoder make_encoder);

		void Start(const RecordSettings& settings);
		// Waits until the videos are ready. Returns false if something went wrong, or if there are no pictures.
		bool Stop();

		bool Active() const { return active; }
		bool Failed();
		std::string Error();
		// The size of the video and what makes it. Empty until the encoder is ready.
		std::string Description();
		double Seconds() const { return camera.pictures || main.pictures ? clock.Seconds() : 0; }
		const RecordSettings& Settings() const { return settings; }
		// Then nothing should be on the screen that isn't for the video, until TakeMain().
		bool HasMain() const { return active && settings.view != RecordSettings::View::CAMERA; }
		bool HasCamera() const { return active && settings.view != RecordSettings::View::MAIN; }
		bool HasHud() const { return HasMain() && settings.hud; }

		// See Camera::Game.
		Camera::Game::Picture Next(double seconds);
		bool Begin(const int window[4]);
		// See Capture::TakePicture().
		void End(const CameraView& view, const std::function<void()>& only_on_screen = {});
		void DrawPicture(const int rectangle[4], int border);
		// Everything for the main view is on the screen now. Does nothing if the video doesn't need a picture.
		void TakeMain(const int window[4]);

	private:
		struct Stream
		{
			Capture capture;
			std::unique_ptr<VideoWriter> writer;
			WaveFile sound_file;
			int width = 0, height = 0; // Of the window.
			int size[2] = {}; // Of the pictures.
			bool pictures = false;
		};

		bool Has(const Stream& stream) const { return &stream == &main ? HasMain() : HasCamera(); }
		// The size of the pictures, for the first one.
		void SetSize(Stream& stream, const int window[4]) const;
		// Returns false if the size changed.
		bool CheckSize(const Stream& stream, const int window[4]);
		void MakeWriter(Stream& stream, const int window[4]);
		void Send(Stream& stream, bool flush);
		void AddSound(const Ears& camera_ears);

		const MakeEncoder make_encoder;
		RecordSettings settings;
		VideoFormat format; // With the size.
		bool active = false;
		std::string error;
		FrameClock clock{ 60 };
		int count = 0; // For the next picture of the camera.
		int main_count = 0; // For the next one of the main view.
		long long sound_samples = 0;
		std::vector<int16_t> main_sound; // For its next picture.
		std::string description;
		Stream camera, main;
	};
}
