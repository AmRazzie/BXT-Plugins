#include "recording.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace camera
{
	Recording::Recording(MakeEncoder make_encoder)
		: make_encoder(std::move(make_encoder))
	{
	}

	void Recording::Start(const std::filesystem::path& new_path, const VideoFormat& new_format, int new_max_height, Mixer* new_mixer)
	{
		Stop();
		path = new_path;
		format = new_format;
		format.sound_rate = 0;
		max_height = new_max_height;
		description.clear();
		clock = FrameClock(format.fps);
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
		Description();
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

	std::string Recording::Description()
	{
		if (description.empty() && writer) {
			const auto name = writer->EncoderName();
			if (!name.empty())
				description = std::to_string(format.width) + "x" + std::to_string(format.height)
					+ (format.h265 ? ", H.265" : ", H.264") + ", made by " + name;
		}
		return description;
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
		if (!writer) {
			size[0] = window[2];
			size[1] = window[3];
			if (max_height > 0 && size[1] > max_height) {
				size[1] = max_height & ~1;
				size[0] = std::max(static_cast<int>(static_cast<double>(window[2]) * size[1] / window[3] / 2 + 0.5) * 2, 2);
			}
		}
		if (!capture.SavePlayer(window, size)) {
			error = capture.Error();
			return false;
		}
		if (!writer) {
			width = window[2];
			height = window[3];
			format.width = size[0] & ~1;
			format.height = size[1] & ~1;
			writer = std::make_unique<VideoWriter>(make_encoder, path, size[0], format);
		}
		return true;
	}

	void Recording::End(const CameraView& view, const std::function<void()>& only_on_screen)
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
		if (capture.TakePicture(count, only_on_screen))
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
