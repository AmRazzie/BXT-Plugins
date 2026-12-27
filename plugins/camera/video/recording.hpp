#pragma once

#include <functional>
#include <memory>
#include <string>

#include "camera.hpp"
#include "capture.hpp"
#include "sound.hpp"
#include "video.hpp"

namespace camera
{
	// Records the camera's view to a video.
	class Recording
	{
	public:
		explicit Recording(MakeEncoder make_encoder);

		// The width, height and sound rate of the format aren't used. The video has the size of the window, but it's made
		// smaller if it's higher than max_height, unless that's 0. The mixer is for the sound, and can be nullptr.
		void Start(const std::filesystem::path& path, const VideoFormat& format, int max_height, Mixer* mixer);
		// Waits until the video is ready. Returns false if something went wrong, or if there are no pictures.
		bool Stop();

		bool Active() const { return active; }
		bool Failed();
		std::string Error();
		// The size of the video and what makes it. Empty until the encoder is ready.
		std::string Description();
		double Seconds() const { return pictures ? clock.Seconds() : 0; }
		const std::filesystem::path& Path() const { return path; }

		// See Camera::Game.
		Camera::Game::Picture Next(double seconds);
		bool Begin(const int window[4]);
		// See Capture::TakePicture().
		void End(const CameraView& view, const std::function<void()>& only_on_screen = {});
		void DrawPicture(const int rectangle[4], int border);

	private:
		void Send(bool flush);

		const MakeEncoder make_encoder;
		std::filesystem::path path;
		VideoFormat format;
		bool active = false;
		std::string error;
		FrameClock clock{ 60 };
		int count = 0;
		Mixer* mixer = nullptr;
		long long sound_samples = 0;
		int width = 0, height = 0; // Of the window.
		int size[2] = {}; // Of the pictures.
		int max_height = 0;
		std::string description;
		bool pictures = false;
		Capture capture;
		std::unique_ptr<VideoWriter> writer;
	};
}
