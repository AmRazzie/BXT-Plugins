#pragma once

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

		// The mixer is for the sound, and can be nullptr.
		void Start(const std::filesystem::path& path, int fps, int bitrate, Mixer* mixer);
		// Waits until the video is ready. Returns false if something went wrong, or if there are no pictures.
		bool Stop();

		bool Active() const { return active; }
		bool Failed();
		std::string Error();
		double Seconds() const { return pictures ? clock.Seconds() : 0; }
		const std::filesystem::path& Path() const { return path; }

		// See Camera::Game.
		Camera::Game::Picture Next(double seconds);
		bool Begin(const int window[4]);
		void End(const CameraView& view);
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
		int width = 0, height = 0;
		bool pictures = false;
		Capture capture;
		std::unique_ptr<VideoWriter> writer;
	};
}
