// Makes the videos with ffmpeg.exe, if the player has put it in the plugin's folder.

#include "ffmpeg.hpp"

#include <algorithm>
#include <cstring>
#include <sstream>

#ifdef _WIN32
#include "process.hpp"

#include <thread>
#endif

namespace camera
{
	namespace
	{
		using Kind = VideoFormat::Encoder;
		constexpr const char* AMD_NAME = "AMD AMF";

		// From 1 to 100, where the best one is about what nobody can tell from the original.
		int QualityLevel(int quality)
		{
			constexpr int WORST = 45, BEST = 12;
			return WORST - (WORST - BEST) * quality / 100;
		}

		void Add(std::vector<std::string>& to, std::initializer_list<std::string> more)
		{
			to.insert(to.end(), more);
		}

		void AddEncoder(std::vector<std::string>& to, const VideoFormat& format, const FfmpegEncoder& encoder)
		{
			const auto level = std::to_string(QualityLevel(format.quality));
			const auto bitrate = std::to_string(format.bitrate);
			const bool amd = encoder.name == AMD_NAME;
			Add(to, { "-c:v", format.h265 ? encoder.h265 : encoder.h264 });
			if (encoder.kind == Kind::CPU)
				Add(to, { "-preset", format.h265 ? "superfast" : "veryfast", "-pix_fmt", "yuv420p" });
			else if (encoder.kind == Kind::NVENC)
				Add(to, { "-preset", "p5", "-tune", "hq", "-rc", "vbr", "-pix_fmt", "nv12" });
			else if (amd)
				Add(to, { "-quality", "quality", "-rc", format.quality ? "cqp" : "vbr_peak", "-pix_fmt", "nv12" });
			else
				Add(to, { "-preset", "medium", "-pix_fmt", "nv12" });

			if (!format.quality)
				Add(to, { "-b:v", bitrate, "-maxrate", std::to_string(format.bitrate * 3ll / 2), "-bufsize", std::to_string(format.bitrate * 2ll) });
			else if (encoder.kind == Kind::CPU)
				Add(to, { "-crf", level });
			else if (encoder.kind == Kind::NVENC)
				Add(to, { "-cq", level, "-b:v", "0" });
			else if (amd)
				Add(to, { "-qp_i", level, "-qp_p", level });
			else
				Add(to, { "-global_quality", level });
			// A place to jump to every two seconds.
			Add(to, { "-g", std::to_string(2 * format.fps) });
			if (format.h265)
				Add(to, { "-tag:v", "hvc1" });
			if (format.h265 && encoder.kind == Kind::CPU)
				Add(to, { "-x265-params", "log-level=error" });
		}

		using Bytes = std::vector<uint8_t>;
		constexpr int TIME_STEP = 1000; // Nanoseconds.

		void AddNumber(Bytes& to, uint64_t number, int size)
		{
			for (int i = size - 1; i >= 0; --i)
				to.push_back(static_cast<uint8_t>(number >> (8 * i)));
		}

		// Every part of a Matroska file has a number that tells what it is, a size and then its content. Here the size always
		// has 8 bytes, which start with a 1.
		void AddHead(Bytes& to, uint32_t id, uint64_t size)
		{
			AddNumber(to, id, id > 0xFFFFFF ? 4 : id > 0xFFFF ? 3 : id > 0xFF ? 2 : 1);
			AddNumber(to, size | (1ull << 56), 8);
		}

		Bytes Part(uint32_t id, const Bytes& content)
		{
			Bytes result;
			AddHead(result, id, content.size());
			result.insert(result.end(), content.begin(), content.end());
			return result;
		}

		Bytes NumberPart(uint32_t id, uint64_t number)
		{
			Bytes content;
			AddNumber(content, number, 8);
			return Part(id, content);
		}

		Bytes TextPart(uint32_t id, const char* text)
		{
			const std::string content = text;
			return Part(id, Bytes(content.begin(), content.end()));
		}

		Bytes Group(uint32_t id, std::initializer_list<Bytes> parts)
		{
			Bytes content;
			for (const auto& part : parts)
				content.insert(content.end(), part.begin(), part.end());
			return Part(id, content);
		}

		std::string Size(const VideoFormat& format)
		{
			return std::to_string(format.width) + "x" + std::to_string(format.height);
		}
	}

	std::vector<FfmpegEncoder> FfmpegEncoders(VideoFormat::Encoder setting)
	{
		static const FfmpegEncoder ALL[] = {
			{ Kind::NVENC, "h264_nvenc", "hevc_nvenc", "NVIDIA NVENC" },
			{ Kind::GPU, "h264_amf", "hevc_amf", AMD_NAME },
			{ Kind::GPU, "h264_qsv", "hevc_qsv", "Intel Quick Sync" },
			{ Kind::CPU, "libx264", "libx265", "the processor" },
		};
		std::vector<FfmpegEncoder> result;
		for (const auto& encoder : ALL)
			if (setting == Kind::AUTO || encoder.kind == setting || (setting == Kind::GPU && encoder.kind != Kind::CPU))
				result.push_back(encoder);
		return result;
	}

	std::vector<std::string> FfmpegArguments(const VideoFormat& format, const FfmpegEncoder& encoder, const std::string& path)
	{
		// With the frame rate before the input, every picture is exactly one frame.
		std::vector<std::string> all = { "-hide_banner", "-nostdin", "-loglevel", "error", "-f", "matroska", "-r", std::to_string(format.fps),
			"-i", "pipe:0" };
		if (format.sound_rate > 0)
			Add(all, { "-c:a", "aac", "-b:a", "192k" });
		// The same colors as in ToNv12().
		Add(all, { "-vf", "setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709" });
		AddEncoder(all, format, encoder);
		Add(all, { "-f", "mp4", "-y", path });
		return all;
	}

	std::vector<std::string> FfmpegTestArguments(const VideoFormat& format, const FfmpegEncoder& encoder)
	{
		std::vector<std::string> all = { "-hide_banner", "-nostdin", "-loglevel", "error", "-f", "lavfi", "-i",
			"color=c=gray:s=" + Size(format) + ":r=" + std::to_string(format.fps), "-frames:v", "10" };
		AddEncoder(all, format, encoder);
		Add(all, { "-f", "null", "-" });
		return all;
	}

	std::vector<uint8_t> VideoStart(const VideoFormat& format)
	{
		// The numbers are from https://www.matroska.org/technical/elements.html.
		auto result = Group(0x1A45DFA3, { NumberPart(0x4286, 1), NumberPart(0x42F7, 1), NumberPart(0x42F2, 4), NumberPart(0x42F3, 8),
			TextPart(0x4282, "matroska"), NumberPart(0x4287, 4), NumberPart(0x4285, 2) });
		// The rest is in one segment, whose size isn't known yet.
		constexpr uint64_t UNKNOWN_SIZE = (1ull << 56) - 1;
		AddHead(result, 0x18538067, UNKNOWN_SIZE);
		const auto information = Group(0x1549A966, { NumberPart(0x2AD7B1, TIME_STEP), TextPart(0x4D80, "bxt_camera"), TextPart(0x5741, "bxt_camera") });

		const auto colors = Group(0x55B0, { NumberPart(0x55B1, 1), NumberPart(0x55B9, 1), NumberPart(0x55BA, 1), NumberPart(0x55BB, 1) });
		const auto pictures = Group(0xAE, { NumberPart(0xD7, 1), NumberPart(0x73C5, 1), NumberPart(0x83, 1), NumberPart(0x9C, 0),
			TextPart(0x86, "V_UNCOMPRESSED"), NumberPart(0x23E383, 1000000000 / format.fps),
			Group(0xE0, { NumberPart(0xB0, format.width), NumberPart(0xBA, format.height), TextPart(0x2EB524, "NV12"), colors }) });
		Bytes sound;
		if (format.sound_rate > 0) {
			const double rate = format.sound_rate;
			uint64_t rate_bits;
			std::memcpy(&rate_bits, &rate, sizeof(rate));
			sound = Group(0xAE, { NumberPart(0xD7, 2), NumberPart(0x73C5, 2), NumberPart(0x83, 2), NumberPart(0x9C, 0), TextPart(0x86, "A_PCM/INT/LIT"),
				Group(0xE1, { NumberPart(0xB5, rate_bits), NumberPart(0x9F, 2), NumberPart(0x6264, 16) }) });
		}
		for (const auto& part : { information, Group(0x1654AE6B, { pictures, sound }) })
			result.insert(result.end(), part.begin(), part.end());
		return result;
	}

	std::vector<uint8_t> VideoPart(VideoTrack track, double time, size_t size)
	{
		// A cluster with only its time and one block, which starts with its track, the time after the cluster and flags.
		const Bytes block_start = { static_cast<uint8_t>(0x80 | static_cast<int>(track)), 0, 0, 0x80 };
		auto content = NumberPart(0xE7, static_cast<uint64_t>(time * 1e9 / TIME_STEP + 0.5));
		AddHead(content, 0xA3, block_start.size() + size);
		content.insert(content.end(), block_start.begin(), block_start.end());
		Bytes result;
		AddHead(result, 0x1F43B675, content.size() + size);
		result.insert(result.end(), content.begin(), content.end());
		return result;
	}

	std::string FfmpegError(const std::string& printed)
	{
		constexpr size_t MOST_LINES = 2;
		std::vector<std::string> lines;
		std::istringstream stream(printed);
		for (std::string line; lines.size() < MOST_LINES && std::getline(stream, line);) {
			// Such as [h264_nvenc @ 000001f2a4c0].
			while (!line.empty() && line[0] == '[' && line.find("] ") != std::string::npos)
				line.erase(0, line.find("] ") + 2);
			while (!line.empty() && (line.back() == '\r' || line.back() == '.' || line.back() == ' '))
				line.pop_back();
			if (!line.empty() && std::find(lines.begin(), lines.end(), line) == lines.end())
				lines.push_back(line);
		}
		std::string text;
		for (const auto& line : lines)
			text += (text.empty() ? "" : ", ") + line;
		return text;
	}
}

#ifdef _WIN32

namespace camera
{
	namespace
	{
		constexpr DWORD PIPE_SIZE = 1024 * 1024;
		constexpr DWORD ANSWER_TIME = 10000;

		std::wstring ToArguments(const std::vector<std::string>& all)
		{
			std::wstring text;
			for (const auto& one : all)
				// Paths of files can't have quotes, and the other ones never do.
				text += (text.empty() ? L"\"" : L" \"") + std::filesystem::u8path(one).wstring() + L"\"";
			return text;
		}

		// What the program prints, which has to be read so that it doesn't wait.
		class Printed
		{
		public:
			~Printed() { Text(); }

			void Start(HANDLE pipe)
			{
				thread = std::thread([this, pipe] {
					constexpr size_t MOST = 4000;
					char part[256];
					DWORD count;
					while (ReadFile(pipe, part, sizeof(part), &count, nullptr) && count > 0)
						if (text.size() < MOST)
							text.append(part, count);
				});
			}

			// Waits until the program closes.
			const std::string& Text()
			{
				if (thread.joinable())
					thread.join();
				return text;
			}

		private:
			std::thread thread;
			std::string text;
		};

		// Empty if the encoder works.
		std::string TestEncoder(const std::filesystem::path& program, const VideoFormat& format, const FfmpegEncoder& encoder)
		{
			Handle nothing, errors, child_errors, process;
			if (!OpenNothing(nothing) || !MakePipe(errors, child_errors, false, 0))
				return SystemError("making a pipe");
			if (!StartProgram(program, ToArguments(FfmpegTestArguments(format, encoder)), nothing, nothing, child_errors, process))
				return SystemError("starting ffmpeg.exe");
			child_errors.Close();
			Printed printed;
			printed.Start(errors);
			if (WaitForSingleObject(process, ANSWER_TIME) != WAIT_OBJECT_0) {
				TerminateProcess(process, 1);
				return "it doesn't answer";
			}
			DWORD code = 1;
			GetExitCodeProcess(process, &code);
			const auto text = FfmpegError(printed.Text());
			return code == 0 ? "" : text.empty() ? "it closed with the number " + std::to_string(code) : text;
		}

		class FfmpegProcess : public Encoder
		{
		public:
			~FfmpegProcess() override
			{
				// Then it finishes the file by itself.
				if (process)
					Finish();
			}

			// Returns an empty text if it worked.
			std::string Start(const std::filesystem::path& program, const std::filesystem::path& path, const VideoFormat& format,
				const FfmpegEncoder& encoder)
			{
				Handle child_input, child_errors, nothing;
				if (!MakePipe(child_input, input, true, PIPE_SIZE) || !MakePipe(errors, child_errors, false, 0) || !OpenNothing(nothing))
					return SystemError("making a pipe");
				if (!StartProgram(program, ToArguments(FfmpegArguments(format, encoder, path.u8string())), child_input, nothing, child_errors,
						process))
					return SystemError("starting ffmpeg.exe");
				child_input.Close();
				child_errors.Close();
				printed.Start(errors);
				name = std::string("ffmpeg with ") + encoder.name;
				fps = format.fps;
				sound_rate = format.sound_rate;
				const auto start = VideoStart(format);
				if (!WriteAll(input, start.data(), start.size()))
					return Fail(), error;
				return "";
			}

			bool Write(const std::vector<uint8_t>& picture, int count) override
			{
				for (int i = 0; i < count; ++i, ++pictures)
					if (!Send(VideoTrack::PICTURES, static_cast<double>(pictures) / fps, picture.data(), picture.size()))
						return Fail();
				return true;
			}

			bool WriteSound(const std::vector<int16_t>& all) override
			{
				if (!Send(VideoTrack::SOUND, static_cast<double>(samples) / sound_rate, all.data(), all.size() * sizeof(int16_t)))
					return Fail();
				samples += all.size() / 2;
				return true;
			}

			bool Finish() override
			{
				if (!process)
					return error.empty();
				input.Close();
				WaitForSingleObject(process, INFINITE);
				DWORD code = 1;
				GetExitCodeProcess(process, &code);
				process.Close();
				if (code == 0)
					return true;
				error = FfmpegError(printed.Text());
				if (error.empty())
					error = "ffmpeg.exe closed with the number " + std::to_string(code);
				return false;
			}

			void AddToName(const std::string& text) { name += text; }
			std::string Name() const override { return name; }
			std::string Error() const override { return error; }

		private:
			bool Send(VideoTrack track, double time, const void* data, size_t size)
			{
				const auto start = VideoPart(track, time, size);
				return WriteAll(input, start.data(), start.size()) && WriteAll(input, data, size);
			}

			// It closed before the end, and tells why.
			bool Fail()
			{
				if (Finish())
					error = "ffmpeg.exe closed";
				return false;
			}

			Handle input, errors, process;
			Printed printed;
			int fps = 60, sound_rate = 0;
			long long pictures = 0, samples = 0;
			std::string name, error;
		};
	}

	std::unique_ptr<Encoder> MakeFfmpegEncoder(const std::filesystem::path& program, const std::filesystem::path& path,
		const VideoFormat& format, std::string& error)
	{
		std::string why;
		for (const auto& encoder : FfmpegEncoders(format.encoder)) {
			// The processor always works, and its errors come from the video itself.
			const auto problem = encoder.kind == VideoFormat::Encoder::CPU ? "" : TestEncoder(program, format, encoder);
			if (!problem.empty()) {
				why += (why.empty() ? "" : "; ") + std::string(encoder.name) + " doesn't work: " + problem;
				continue;
			}
			auto process = std::make_unique<FfmpegProcess>();
			error = process->Start(program, path, format, encoder);
			if (!error.empty())
				return nullptr;
			if (encoder.kind == VideoFormat::Encoder::CPU && !why.empty())
				process->AddToName(", because " + why);
			return process;
		}
		error = why;
		return nullptr;
	}
}

#else

namespace camera
{
	std::unique_ptr<Encoder> MakeFfmpegEncoder(const std::filesystem::path&, const std::filesystem::path&, const VideoFormat&, std::string& error)
	{
		error = "ffmpeg.exe is a program for Windows";
		return nullptr;
	}
}

#endif
