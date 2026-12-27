#include "video.hpp"

#ifdef _WIN32

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include <algorithm>
#include <utility>

#include "encoder_pipe.hpp"

namespace camera
{
	namespace
	{
		class Handle
		{
		public:
			Handle() = default;
			Handle(const Handle&) = delete;
			Handle& operator=(const Handle&) = delete;
			~Handle() { Close(); }

			void Close()
			{
				if (handle && handle != INVALID_HANDLE_VALUE)
					CloseHandle(handle);
				handle = nullptr;
			}

			HANDLE* operator&() { return &handle; }
			operator HANDLE() const { return handle; }

		private:
			HANDLE handle = nullptr;
		};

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
				SECURITY_ATTRIBUTES inherit = { sizeof(inherit), nullptr, TRUE };
				Handle child_input, child_output, nothing;
				if (!CreatePipe(&child_input, &input, &inherit, 1024 * 1024) || !CreatePipe(&output, &child_output, &inherit, 0)
					|| !SetHandleInformation(input, HANDLE_FLAG_INHERIT, 0) || !SetHandleInformation(output, HANDLE_FLAG_INHERIT, 0))
					return SystemError("making a pipe");
				*&nothing = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);

				std::wstring command = L"\"" + program.wstring() + L"\" \"" + path.wstring() + L"\"";
				for (const int value : { format.width, format.height, format.fps, format.bitrate, format.sound_rate,
					static_cast<int>(format.encoder), static_cast<int>(format.h265), format.quality })
					command += L" " + std::to_wstring(value);

				// Only these handles, and not what the game has open.
				HANDLE handles[] = { child_input, child_output, nothing };
				SIZE_T size = 0;
				InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
				std::vector<uint8_t> memory(size);
				STARTUPINFOEXW startup = {};
				startup.StartupInfo.cb = sizeof(startup);
				startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
				startup.StartupInfo.hStdInput = child_input;
				startup.StartupInfo.hStdOutput = child_output;
				startup.StartupInfo.hStdError = nothing;
				startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
				if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size))
					return SystemError("preparing video-encoder.exe");
				PROCESS_INFORMATION process = {};
				const bool started = UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
						handles, sizeof(handles), nullptr, nullptr)
					&& CreateProcessW(program.c_str(), &command[0], nullptr, nullptr, TRUE,
						CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &startup.StartupInfo, &process);
				const auto error = started ? std::string() : SystemError("starting video-encoder.exe");
				wrong_windows = !started && (GetLastError() == ERROR_EXE_MACHINE_TYPE_MISMATCH || GetLastError() == ERROR_BAD_EXE_FORMAT);
				DeleteProcThreadAttributeList(startup.lpAttributeList);
				if (!started)
					return error;
				CloseHandle(process.hThread);
				CloseHandle(process.hProcess);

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
			static std::string SystemError(const char* step)
			{
				return "Windows error " + std::to_string(GetLastError()) + " at " + step;
			}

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

			bool SendBytes(const void* data, size_t size)
			{
				auto from = static_cast<const uint8_t*>(data);
				while (size > 0) {
					DWORD written = 0;
					if (!WriteFile(input, from, static_cast<DWORD>(std::min<size_t>(size, 1024 * 1024)), &written, nullptr))
						return false;
					from += written;
					size -= written;
				}
				return true;
			}

			bool Send(MessageType type, int count, const void* data, size_t size)
			{
				const Message message = { type, static_cast<uint32_t>(count), static_cast<uint32_t>(size) };
				if (SendBytes(&message, sizeof(message)) && SendBytes(data, size))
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
