#include "recording.hpp"

#include <chrono>
#include <utility>

namespace camera
{
	Recording::Recording(MakeEncoder make_encoder)
		: make_encoder(std::move(make_encoder))
	{
	}

	void Recording::Start(const std::filesystem::path& new_path, int fps, int bitrate, Mixer* new_mixer)
	{
		Stop();
		path = new_path;
		format = {};
		format.fps = fps;
		format.bitrate = bitrate;
		clock = FrameClock(fps);
		count = width = height = 0;
		sound_samples = 0;
		mixer = new_mixer;
		if (mixer) {
			format.sound_rate = SOUND_RATE;
			mixer->Begin();
		}
		pictures = false;
		error.clear();
		active = true;
	}

	bool Recording::Stop()
	{
		if (!active)
			return false;
		active = false;
		if (mixer)
			mixer->End();
		Send(true);
		if (writer && !writer->Finish() && error.empty())
			error = writer->Error();
		writer.reset();
		capture.Release();
		return pictures && error.empty();
	}

	bool Recording::Failed()
	{
		return active && (!error.empty() || (writer && writer->Failed()));
	}

	std::string Recording::Error()
	{
		return error.empty() && writer ? writer->Error() : error;
	}

	Camera::Game::Picture Recording::Next(double seconds)
	{
		using Picture = Camera::Game::Picture;
		if (!active || Failed())
			return Picture::CORNER;
		count += clock.Advance(seconds);
		return count > 0 ? Picture::VIDEO : Picture::KEEP;
	}

	bool Recording::Begin(const int window[4])
	{
		// The size of a video can't change.
		if (writer && (window[2] != width || window[3] != height)) {
			error = "the size of the game's window changed";
			return false;
		}
		if (!capture.SavePlayer(window)) {
			error = capture.Error();
			return false;
		}
		if (!writer) {
			width = window[2];
			height = window[3];
			format.width = width & ~1;
			format.height = height & ~1;
			writer = std::make_unique<VideoWriter>(make_encoder, path, width, format);
		}
		return true;
	}

	void Recording::End(const CameraView& view)
	{
		Send(false);
		if (mixer && writer) {
			std::vector<int16_t> samples;
			const auto wanted = clock.Frames() * SOUND_RATE / format.fps;
			mixer->Mix(view.origin, view.angles, static_cast<int>(wanted - sound_samples),
				std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), samples);
			sound_samples = wanted;
			writer->AddSound(std::move(samples));
		}
		if (capture.TakePicture(count))
			pictures = true;
		else if (error.empty())
			error = capture.Error();
		count = 0;
	}

	void Recording::Send(bool flush)
	{
		if (!writer)
			return;
		int frames;
		for (auto pixels = writer->Buffer(); capture.Fetch(pixels, frames, flush); pixels = writer->Buffer())
			writer->Add(std::move(pixels), frames);
	}

	void Recording::DrawPicture(const int rectangle[4], int border)
	{
		if (active)
			capture.DrawPicture(rectangle, border);
	}
}
