#include "recording.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace camera
{
	namespace
	{
		std::filesystem::path FileOf(const RecordSettings& settings, bool player, const char* type)
		{
			return settings.folder / std::filesystem::u8path(settings.name + (player ? "_player" : "_camera")
				+ (settings.date.empty() ? "" : "_" + settings.date) + type);
		}
	}

	std::filesystem::path RecordSettings::VideoFile(bool player) const
	{
		return FileOf(*this, player, ".mp4");
	}

	std::filesystem::path RecordSettings::SoundFile(bool player) const
	{
		return FileOf(*this, player, ".wav");
	}

	bool RecordSettings::Hears(bool player) const
	{
		if (!mixer)
			return false;
		return sound == Sound::OWN ? sound_file || HasView(player) : player == (sound == Sound::PLAYER);
	}

	std::vector<std::filesystem::path> RecordSettings::Files() const
	{
		std::vector<std::filesystem::path> files;
		for (const bool player : { false, true })
			if (HasView(player))
				files.push_back(VideoFile(player));
		for (const bool player : { false, true })
			if (sound_file && Hears(player))
				files.push_back(SoundFile(player));
		return files;
	}

	Recording::Recording(MakeEncoder make_encoder)
		: make_encoder(std::move(make_encoder))
	{
	}

	void Recording::Start(const RecordSettings& new_settings)
	{
		Stop();
		settings = new_settings;
		format = settings.format;
		format.sound_rate = settings.mixer && !settings.sound_file ? SOUND_RATE : 0;
		if (settings.view == RecordSettings::View::BOTH)
			format.waiting_bytes /= 2;
		description.clear();
		clock = FrameClock(format.fps);
		count = main_count = 0;
		sound_samples = 0;
		main_sound.clear();
		for (const auto stream : { &camera, &main }) {
			stream->width = stream->height = 0;
			stream->pictures = false;
		}
		error.clear();
		waits_for_hud = false;
		active = true;
		if (!settings.mixer)
			return;
		settings.mixer->Begin();
		for (const bool player : { false, true })
			if (settings.sound_file && settings.Hears(player)
				&& !(player ? player_sound_file : camera_sound_file).Open(settings.SoundFile(player), SOUND_RATE))
				error = "the file for the sound couldn't be written";
	}

	bool Recording::Stop()
	{
		if (!active)
			return false;
		AddHud({});
		if (settings.mixer)
			settings.mixer->End();
		bool complete = true;
		for (const auto stream : { &camera, &main }) {
			if (!Has(*stream))
				continue;
			Send(*stream, true);
			if (stream->writer && !stream->writer->Finish() && error.empty())
				error = stream->writer->Error();
			complete = complete && stream->pictures;
		}
		for (const auto file : { &camera_sound_file, &player_sound_file })
			if (!file->Close() && error.empty())
				error = "the file for the sound couldn't be written";
		Description();
		active = false;
		for (const auto stream : { &camera, &main }) {
			stream->writer.reset();
			stream->capture.Release();
		}
		return complete && error.empty();
	}

	bool Recording::Failed()
	{
		return active && (!error.empty() || (camera.writer && camera.writer->Failed()) || (main.writer && main.writer->Failed()));
	}

	std::string Recording::Error()
	{
		for (const auto stream : { &camera, &main })
			if (error.empty() && stream->writer)
				error = stream->writer->Error();
		return error;
	}

	std::string Recording::Description()
	{
		// Both have the same size and settings.
		const auto& writer = camera.writer ? camera.writer : main.writer;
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
		const int frames = clock.Advance(seconds);
		if (HasMain())
			main_count += frames;
		// The camera's picture is on the screen like without a video.
		if (!HasCamera())
			return Picture::CORNER;
		count += frames;
		return count > 0 ? Picture::VIDEO : Picture::KEEP;
	}

	void Recording::SetSize(Stream& stream, const int window[4]) const
	{
		if (stream.writer)
			return;
		stream.size[0] = window[2];
		stream.size[1] = window[3];
		if (settings.max_height > 0 && window[3] > settings.max_height) {
			stream.size[1] = settings.max_height & ~1;
			stream.size[0] = std::max(static_cast<int>(static_cast<double>(window[2]) * stream.size[1] / window[3] / 2 + 0.5) * 2, 2);
		}
	}

	bool Recording::CheckSize(const Stream& stream, const int window[4])
	{
		// The size of a video can't change.
		if (!stream.writer || (window[2] == stream.width && window[3] == stream.height))
			return true;
		error = "the size of the game's window changed";
		return false;
	}

	void Recording::MakeWriter(Stream& stream, const int window[4])
	{
		if (stream.writer)
			return;
		stream.width = window[2];
		stream.height = window[3];
		format.width = stream.size[0] & ~1;
		format.height = stream.size[1] & ~1;
		stream.writer = std::make_unique<VideoWriter>(make_encoder, settings.VideoFile(&stream == &main),
			stream.size[0], format);
	}

	bool Recording::Begin(const int window[4])
	{
		// There was no HUD for the last picture.
		AddHud({});
		if (!CheckSize(camera, window))
			return false;
		SetSize(camera, window);
		if (!camera.capture.SavePlayer(window, camera.size)) {
			error = camera.capture.Error();
			return false;
		}
		MakeWriter(camera, window);
		return true;
	}

	void Recording::AddSound(const Ears& camera_ears)
	{
		if (!settings.mixer)
			return;
		std::vector<Ears> ears;
		if (settings.Hears(false))
			ears.push_back(camera_ears);
		if (settings.Hears(true))
			ears.push_back(settings.ears(true));

		std::vector<std::vector<int16_t>> samples;
		const auto wanted = clock.Frames() * SOUND_RATE / format.fps;
		settings.mixer->Mix(ears, static_cast<int>(wanted - sound_samples),
			std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), samples);
		sound_samples = wanted;

		if (settings.sound_file) {
			if ((settings.Hears(false) && !camera_sound_file.Write(samples.front())) || (settings.Hears(true) && !player_sound_file.Write(samples.back())))
				error = "the file for the sound couldn't be written";
			return;
		}
		// If there's only one, every video has it.
		if (HasMain())
			main_sound.insert(main_sound.end(), samples.back().begin(), samples.back().end());
		if (camera.writer)
			camera.writer->AddSound(std::move(samples.front()));
	}

	void Recording::End(const CameraView& view, const std::function<void()>& only_on_screen)
	{
		Send(camera, false);
		AddSound({ view.origin, view.angles, false });
		waits_for_hud = HasCameraHud();
		if (camera.capture.TakePicture(count, only_on_screen, waits_for_hud))
			camera.pictures = true;
		else if (error.empty())
			error = camera.capture.Error();
		count = 0;
	}

	void Recording::AddHud(const std::function<void()>& draw_hud)
	{
		if (!waits_for_hud)
			return;
		waits_for_hud = false;
		if (!camera.capture.AddHud(draw_hud) && error.empty())
			error = camera.capture.Error();
	}

	void Recording::TakeMain(const int window[4])
	{
		if (!HasMain() || main_count == 0 || Failed() || !CheckSize(main, window))
			return;
		SetSize(main, window);
		Send(main, false);
		if (!HasCamera())
			AddSound(settings.ears(false));
		if (!main.capture.TakeScreen(window, main.size, main_count)) {
			error = main.capture.Error();
			return;
		}
		MakeWriter(main, window);
		main.writer->AddSound(std::exchange(main_sound, {}));
		main.pictures = true;
		main_count = 0;
	}

	void Recording::Send(Stream& stream, bool flush)
	{
		if (!stream.writer)
			return;
		int frames;
		for (auto pixels = stream.writer->Buffer(); stream.capture.Fetch(pixels, frames, flush); pixels = stream.writer->Buffer())
			stream.writer->Add(std::move(pixels), frames);
	}

	void Recording::DrawPicture(const int rectangle[4], int border)
	{
		if (HasCamera())
			camera.capture.DrawPicture(rectangle, border);
	}
}
