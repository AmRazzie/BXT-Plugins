#include "video.hpp"

#ifdef _WIN32

#include <utility>

#include "encoder_pipe.hpp"
#include "process.hpp"

namespace camera
{
	namespace
	{
		class ProcessEncoder : public Encoder
		{
		public:
			~ProcessEncoder() override
			{
				// It finishes the file by itself.
				input.Close();
			}

			// Returns an empty text if it worked.
			std::string Start(const std::filesystem::path& program, const std::filesystem::path& path, const VideoFormat& format)
			{
				Handle child_input, child_output, nothing, process;
				if (!MakePipe(child_input, input, true, 1024 * 1024) || !MakePipe(output, child_output, false, 0) || !OpenNothing(nothing))
					return SystemError("making a pipe");

				std::wstring arguments = L"\"" + path.wstring() + L"\"";
				for (const int value : { format.width, format.height, format.fps, format.bitrate, format.sound_rate,
					static_cast<int>(format.encoder), static_cast<int>(format.h265), format.quality })
					arguments += L" " + std::to_wstring(value);

				if (!StartProgram(program, arguments, child_input, child_output, nothing, process)) {
					wrong_windows = GetLastError() == ERROR_EXE_MACHINE_TYPE_MISMATCH || GetLastError() == ERROR_BAD_EXE_FORMAT;
					return SystemError("starting video-encoder.exe");
				}

				// Otherwise these would stay open when it closes.
				child_input.Close();
				child_output.Close();
				const auto answer = Answer();
				if (answer.compare(0, 3, "ok ") != 0)
					return answer;
				name = answer.substr(3);
				return "";
			}

			bool Write(const std::vector<uint8_t>& picture, int count) override
			{
				return Send(MessageType::PICTURE, count, picture.data(), picture.size());
			}

			bool WriteSound(const std::vector<int16_t>& samples) override
			{
				return Send(MessageType::SOUND, 0, samples.data(), samples.size() * sizeof(int16_t));
			}

			bool Finish() override
			{
				if (!Send(MessageType::FINISH, 0, nullptr, 0))
					return false;
				error = Answer();
				return error == "ok";
			}

			bool WrongWindows() const { return wrong_windows; }
			void AddToName(const std::string& text) { name += text; }
			std::string Name() const override { return name; }
			std::string Error() const override { return error; }

		private:
			// Waits for one line.
			std::string Answer()
			{
				std::string text;
				char letter;
				DWORD count;
				while (ReadFile(output, &letter, 1, &count, nullptr) && count == 1 && letter != '\n')
					if (letter != '\r')
						text += letter;
				return text.empty() ? "video-encoder.exe closed" : text;
			}

			bool Send(MessageType type, int count, const void* data, size_t size)
			{
				const Message message = { type, static_cast<uint32_t>(count), static_cast<uint32_t>(size) };
				if (WriteAll(input, &message, sizeof(message)) && WriteAll(input, data, size))
					return true;
				// It tells why it closed.
				error = Answer();
				return false;
			}

			Handle input, output;
			bool wrong_windows = false;
			std::string name, error;
		};
	}

	std::unique_ptr<Encoder> MakeProcessEncoder(const std::filesystem::path& program, const std::filesystem::path& path,
		const VideoFormat& format, std::string& error)
	{
		// The plugin.dll also works alone, but then big videos can use too much of the game's memory.
		std::error_code ignored;
		if (!std::filesystem::exists(program, ignored))
			return MakeMp4Encoder(path, format, error);
		auto encoder = std::make_unique<ProcessEncoder>();
		error = encoder->Start(program, path, format);
		if (error.empty())
			return encoder;
		// It's a 64-bit program, and the 32-bit versions of Windows can't start it.
		if (encoder->WrongWindows())
			return MakeMp4Encoder(path, format, error);
		if (format.encoder != VideoFormat::Encoder::AUTO)
			return nullptr;

		// The driver of the graphics card can also make the program crash or wait forever.
		auto safe_format = format;
		safe_format.encoder = VideoFormat::Encoder::CPU;
		const auto why = error;
		encoder = std::make_unique<ProcessEncoder>();
		error = encoder->Start(program, path, safe_format);
		if (!error.empty())
			return nullptr;
		encoder->AddToName(", because " + why);
		return encoder;
	}
}

#else

namespace camera
{
	std::unique_ptr<Encoder> MakeProcessEncoder(const std::filesystem::path&, const std::filesystem::path& path,
		const VideoFormat& format, std::string& error)
	{
		return MakeMp4Encoder(path, format, error);
	}
}

#endif
