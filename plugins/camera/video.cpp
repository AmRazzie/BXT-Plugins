#include "video.hpp"

#include <algorithm>
#include <utility>

namespace camera
{
	namespace
	{
		// The game is a 32-bit program, so there isn't much room.
		constexpr size_t MAX_WAITING_BYTES = 48 * 1024 * 1024;

		uint8_t Limit(int value)
		{
			return static_cast<uint8_t>(std::min(std::max(value, 0), 255));
		}
	}

	void ToNv12(const std::vector<uint8_t>& from, int from_width, const VideoFormat& format, std::vector<uint8_t>& to)
	{
		const int width = format.width, height = format.height;
		to.resize(static_cast<size_t>(width) * height * 3 / 2);
		const int from_height = static_cast<int>(from.size() / 4 / from_width);
		const auto row = [&](int y) { return from.data() + static_cast<size_t>(from_height - 1 - y) * from_width * 4; };

		// BT.709 colors with the limited range, like in most videos.
		for (int y = 0; y < height; ++y) {
			const uint8_t* in = row(y);
			uint8_t* out = to.data() + static_cast<size_t>(y) * width;
			for (int x = 0; x < width; ++x, in += 4)
				out[x] = static_cast<uint8_t>(16 + ((16 * in[0] + 157 * in[1] + 47 * in[2] + 128) >> 8));
		}
		for (int y = 0; y < height; y += 2) {
			const uint8_t* a = row(y);
			const uint8_t* b = row(y + 1);
			uint8_t* out = to.data() + static_cast<size_t>(width) * height + static_cast<size_t>(y / 2) * width;
			for (int x = 0; x < width; x += 2, a += 8, b += 8) {
				const int blue = a[0] + a[4] + b[0] + b[4];
				const int green = a[1] + a[5] + b[1] + b[5];
				const int red = a[2] + a[6] + b[2] + b[6];
				out[x] = Limit(128 + ((112 * blue - 86 * green - 26 * red + 512) >> 10));
				out[x + 1] = Limit(128 + ((-10 * blue - 102 * green + 112 * red + 512) >> 10));
			}
		}
	}

	int FrameClock::Advance(double seconds)
	{
		if (frames > 0)
			elapsed += std::min(std::max(seconds, 0.0), 1.0);
		// host_framerate usually isn't exact, so a little too early is fine.
		const auto wanted = static_cast<long long>(elapsed * fps + 0.01) + 1;
		const auto count = static_cast<int>(wanted - frames);
		frames = wanted;
		return count;
	}

	VideoWriter::VideoWriter(MakeEncoder make_encoder, std::filesystem::path path, int source_width, VideoFormat format)
		: make_encoder(std::move(make_encoder))
		, path(std::move(path))
		, source_width(source_width)
		, format(format)
		, thread([this] { Run(); })
	{
	}

	VideoWriter::~VideoWriter()
	{
		Finish();
	}

	std::vector<uint8_t> VideoWriter::Buffer()
	{
		const std::lock_guard<std::mutex> lock(mutex);
		if (old_buffers.empty())
			return {};
		auto buffer = std::move(old_buffers.back());
		old_buffers.pop_back();
		return buffer;
	}

	void VideoWriter::Add(std::vector<uint8_t> pixels, int count)
	{
		std::unique_lock<std::mutex> lock(mutex);
		const size_t most = std::max<size_t>(MAX_WAITING_BYTES / std::max<size_t>(pixels.size(), 1), 2);
		changed.wait(lock, [&] { return failed || pictures.size() < 2 * most; });
		if (failed)
			return;
		pictures.push_back({ std::move(pixels), count, {} });
		changed.notify_all();
	}

	void VideoWriter::AddSound(std::vector<int16_t> samples)
	{
		const std::lock_guard<std::mutex> lock(mutex);
		if (failed || samples.empty())
			return;
		pictures.push_back({ {}, 0, std::move(samples) });
		changed.notify_all();
	}

	bool VideoWriter::Finish()
	{
		{
			const std::lock_guard<std::mutex> lock(mutex);
			finishing = true;
			changed.notify_all();
		}
		if (thread.joinable())
			thread.join();
		return !failed;
	}

	bool VideoWriter::Failed()
	{
		const std::lock_guard<std::mutex> lock(mutex);
		return failed;
	}

	std::string VideoWriter::Error()
	{
		const std::lock_guard<std::mutex> lock(mutex);
		return error;
	}

	std::string VideoWriter::EncoderName()
	{
		const std::lock_guard<std::mutex> lock(mutex);
		return encoder_name;
	}

	void VideoWriter::Run()
	{
		const auto fail = [&](const std::string& text) {
			const std::lock_guard<std::mutex> lock(mutex);
			failed = true;
			error = text;
			pictures.clear();
			changed.notify_all();
		};

		std::string text;
		const auto encoder = make_encoder(path, format, text);
		if (!encoder) {
			fail(text);
			return;
		}
		{
			const std::lock_guard<std::mutex> lock(mutex);
			encoder_name = encoder->Name();
		}

		std::vector<uint8_t> converted;
		for (;;) {
			Picture picture;
			{
				std::unique_lock<std::mutex> lock(mutex);
				changed.wait(lock, [&] { return finishing || !pictures.empty(); });
				if (pictures.empty())
					break;
				picture = std::move(pictures.front());
				pictures.pop_front();
				changed.notify_all();
			}
			if (!picture.sound.empty()) {
				if (encoder->WriteSound(picture.sound))
					continue;
				fail(encoder->Error());
				return;
			}
			ToNv12(picture.pixels, source_width, format, converted);
			if (!encoder->Write(converted, picture.count)) {
				fail(encoder->Error());
				return;
			}
			const std::lock_guard<std::mutex> lock(mutex);
			if (old_buffers.size() < 4)
				old_buffers.push_back(std::move(picture.pixels));
		}
		if (!encoder->Finish())
			fail(encoder->Error());
	}
}
