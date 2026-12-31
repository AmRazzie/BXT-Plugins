// Versions of the parts that need a graphics card or Windows.

#include <algorithm>
#include <cstdlib>
#include <mutex>
#include <utility>

#include "camera_fakes.hpp"
#include "capture.hpp"
#include "menu.hpp"
#include "video.hpp"

FakeVideo fake_video;
FakeDrawing fake_drawing;

namespace camera
{
	void FillRectangle(const Area& area, const Color&)
	{
		++fake_drawing.rectangles;
		fake_drawing.last_width = area.width;
	}
	void FillBox(const Line& corners, const Color&) { fake_drawing.boxes.push_back(corners); }
	void DrawLines(const std::vector<Line>& lines, float width, const Color&) { fake_drawing.lines.push_back({ width, lines }); }

	LevelView GetLevelView() { return {}; }
	void DrawInLevel(const std::vector<LevelLines>& lines, const LevelView&)
	{
		fake_video.steps.push_back("lines");
		fake_drawing.level = lines;
	}

	Capture::~Capture() {}

	bool Capture::SavePlayer(const int window[4], const int new_size[2])
	{
		if (!fake_video.can_capture) {
			error = "the test says so";
			return false;
		}
		width = window[2];
		height = window[3];
		std::copy(new_size, new_size + 2, size);
		fake_video.steps.push_back("save");
		return true;
	}

	bool Capture::TakePicture(int count, const std::function<void()>& only_on_screen, bool wait_for_hud)
	{
		fake_video.steps.push_back("take");
		if (only_on_screen)
			only_on_screen();
		has_picture = true;
		if (wait_for_hud) {
			waiting_count = count;
			return true;
		}
		return Finish(count);
	}

	bool Capture::AddHud(const std::function<void()>& draw_hud)
	{
		if (draw_hud) {
			fake_video.steps.push_back("hud");
			draw_hud();
		}
		return Finish(waiting_count);
	}

	bool Capture::Finish(int count)
	{
		counts[next] = count;
		next = (next + 1) % BUFFERS;
		++waiting;
		return true;
	}

	bool Capture::TakeScreen(const int window[4], const int new_size[2], int count)
	{
		if (!fake_video.can_capture) {
			error = "the test says so";
			return false;
		}
		width = window[2];
		height = window[3];
		std::copy(new_size, new_size + 2, size);
		fake_video.steps.push_back("screen");
		counts[next] = count;
		next = (next + 1) % BUFFERS;
		++waiting;
		return true;
	}

	void Capture::DrawPicture(const int rectangle[4], int)
	{
		if (has_picture)
			fake_video.steps.push_back("draw " + std::to_string(rectangle[0]) + " " + std::to_string(rectangle[1]) + " "
				+ std::to_string(rectangle[2]) + " " + std::to_string(rectangle[3]));
	}

	bool Capture::Fetch(std::vector<uint8_t>& pixels, int& count, bool flush)
	{
		if (waiting == 0 || (!flush && waiting < BUFFERS))
			return false;
		count = counts[(next - waiting + BUFFERS) % BUFFERS];
		--waiting;
		pixels.assign(static_cast<size_t>(size[0]) * size[1] * 4, 255);
		return true;
	}

	void Capture::Release()
	{
		waiting = next = 0;
		has_picture = false;
	}

	namespace
	{
		std::mutex mutex;

		class FakeEncoder : public Encoder
		{
		public:
			explicit FakeEncoder(std::string name) : name(std::move(name)) {}

			bool Write(const std::vector<uint8_t>& picture, int count) override
			{
				const std::lock_guard<std::mutex> lock(mutex);
				fake_video.files[name].frames += count;
				fake_video.frames += count;
				// The sound of a picture has to come before it.
				if (fake_video.sound_rate && fake_video.sound < static_cast<size_t>(fake_video.frames) * fake_video.sound_rate / fake_video.fps * 2)
					fake_video.sound_late = true;
				return fake_video.can_write && picture.size() == static_cast<size_t>(fake_video.width) * fake_video.height * 3 / 2;
			}

			bool WriteSound(const std::vector<int16_t>& samples) override
			{
				const std::lock_guard<std::mutex> lock(mutex);
				auto& file = fake_video.files[name];
				file.sound += samples.size();
				for (const int sample : samples)
					file.loudest = std::max(file.loudest, std::abs(sample));
				fake_video.sound += samples.size();
				for (const int sample : samples)
					fake_video.loudest = std::max(fake_video.loudest, std::abs(sample));
				return true;
			}

			std::string Name() const override { return "a test"; }

			bool Finish() override
			{
				const std::lock_guard<std::mutex> lock(mutex);
				fake_video.finished = true;
				return true;
			}

		private:
			const std::string name;
		};
	}

	std::unique_ptr<Encoder> MakeMp4Encoder(const std::filesystem::path& path, const VideoFormat& format, std::string& error)
	{
		const std::lock_guard<std::mutex> lock(mutex);
		if (!fake_video.can_encode) {
			error = "there is no encoder";
			return nullptr;
		}
		fake_video.width = format.width;
		fake_video.height = format.height;
		fake_video.fps = format.fps;
		fake_video.bitrate = format.bitrate;
		fake_video.quality = format.quality;
		fake_video.encoder = static_cast<int>(format.encoder);
		fake_video.h265 = format.h265;
		fake_video.ffmpeg = format.ffmpeg;
		fake_video.sound_rate = format.sound_rate;
		fake_video.frames = fake_video.loudest = 0;
		fake_video.sound = 0;
		fake_video.sound_late = false;
		return std::make_unique<FakeEncoder>(path.filename().u8string());
	}
}
