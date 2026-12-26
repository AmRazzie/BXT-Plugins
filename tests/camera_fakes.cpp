// Versions of the parts that need a graphics card or Windows.

#include "camera_fakes.hpp"
#include "capture.hpp"
#include "video.hpp"

FakeVideo fake_video;

namespace camera
{
	Capture::~Capture() {}

	bool Capture::SavePlayer(const int window[4])
	{
		if (!fake_video.can_capture) {
			error = "the test says so";
			return false;
		}
		width = window[2];
		height = window[3];
		fake_video.steps.push_back("save");
		return true;
	}

	bool Capture::TakePicture(int count)
	{
		fake_video.steps.push_back("take");
		counts[next] = count;
		next = (next + 1) % BUFFERS;
		++waiting;
		has_picture = true;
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
		pixels.assign(static_cast<size_t>(width) * height * 4, 255);
		return true;
	}

	void Capture::Release()
	{
		waiting = next = 0;
		has_picture = false;
	}

	namespace
	{
		class FakeEncoder : public Encoder
		{
		public:
			bool Write(const std::vector<uint8_t>& picture, int count) override
			{
				fake_video.frames += count;
				return fake_video.can_write && picture.size() == static_cast<size_t>(fake_video.width) * fake_video.height * 3 / 2;
			}

			bool Finish() override
			{
				fake_video.finished = true;
				return true;
			}
		};
	}

	std::unique_ptr<Encoder> MakeMp4Encoder(const std::filesystem::path&, const VideoFormat& format, std::string& error)
	{
		if (!fake_video.can_encode) {
			error = "there is no encoder";
			return nullptr;
		}
		fake_video.width = format.width;
		fake_video.height = format.height;
		fake_video.fps = format.fps;
		return std::make_unique<FakeEncoder>();
	}
}
