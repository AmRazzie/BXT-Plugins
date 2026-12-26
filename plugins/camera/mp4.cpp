#include "video.hpp"

#ifdef _WIN32

#define NOMINMAX
#include <Windows.h>

#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace camera
{
	namespace
	{
		constexpr LONGLONG SECOND = 10000000;

		template<typename T>
		class Com
		{
		public:
			Com() = default;
			Com(const Com&) = delete;
			Com& operator=(const Com&) = delete;
			~Com() { Reset(); }

			void Reset()
			{
				if (pointer)
					pointer->Release();
				pointer = nullptr;
			}

			T** operator&() { return &pointer; }
			T* operator->() const { return pointer; }
			T* Get() const { return pointer; }

		private:
			T* pointer = nullptr;
		};

		std::string ErrorText(HRESULT result, const char* step)
		{
			char text[128];
			std::snprintf(text, sizeof(text), "error 0x%08lX at %s", static_cast<unsigned long>(result), step);
			return text;
		}

		class Mp4Encoder : public Encoder
		{
		public:
			~Mp4Encoder() override
			{
				writer.Reset();
				if (started)
					MFShutdown();
				if (com)
					CoUninitialize();
			}

			// Returns the step that failed, or nullptr.
			const char* Start(const std::filesystem::path& path, const VideoFormat& new_format, HRESULT& result)
			{
				format = new_format;
				com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
				if (FAILED(result = MFStartup(MF_VERSION, MFSTARTUP_LITE)))
					return "MFStartup";
				started = true;
				if (FAILED(result = MFCreateSinkWriterFromURL(path.c_str(), nullptr, nullptr, &writer)))
					return "making the file";

				Com<IMFMediaType> output, input;
				if (FAILED(result = SetType(output, MFVideoFormat_H264))
					|| FAILED(result = output->SetUINT32(MF_MT_AVG_BITRATE, format.bitrate))
					|| FAILED(result = output->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High))
					|| FAILED(result = writer->AddStream(output.Get(), &stream)))
					return "the output format";
				if (FAILED(result = SetType(input, MFVideoFormat_NV12))
					|| FAILED(result = input->SetUINT32(MF_MT_DEFAULT_STRIDE, format.width))
					|| FAILED(result = writer->SetInputMediaType(stream, input.Get(), nullptr)))
					return "the input format";
				if (format.sound_rate) {
					Com<IMFMediaType> sound_output, sound_input;
					if (FAILED(result = SetSoundType(sound_output, MFAudioFormat_AAC))
						|| FAILED(result = sound_output->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000))
						|| FAILED(result = writer->AddStream(sound_output.Get(), &sound_stream)))
						return "the output format of the sound";
					if (FAILED(result = SetSoundType(sound_input, MFAudioFormat_PCM))
						|| FAILED(result = sound_input->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4))
						|| FAILED(result = sound_input->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, format.sound_rate * 4))
						|| FAILED(result = writer->SetInputMediaType(sound_stream, sound_input.Get(), nullptr)))
						return "the input format of the sound";
				}
				if (FAILED(result = writer->BeginWriting()))
					return "BeginWriting";
				return nullptr;
			}

			bool Write(const std::vector<uint8_t>& picture, int count) override
			{
				Com<IMFMediaBuffer> buffer;
				if (!MakeBuffer(picture.data(), picture.size(), buffer))
					return false;

				for (int i = 0; i < count; ++i, ++frame) {
					// The encoder waits when one of them is far ahead of the other, so they take turns.
					if (!SendSound((frame + 1) * format.sound_rate / format.fps))
						return false;
					if (!WriteSample(stream, buffer, frame * SECOND / format.fps, (frame + 1) * SECOND / format.fps))
						return false;
				}
				return true;
			}

			bool WriteSound(const std::vector<int16_t>& samples) override
			{
				if (format.sound_rate)
					sound.insert(sound.end(), samples.begin(), samples.end());
				return true;
			}

			bool Finish() override
			{
				return SendSound(sound_samples + static_cast<LONGLONG>(sound.size() / 2)) && Check(writer->Finalize(), "Finalize");
			}

			std::string Error() const override
			{
				if (failed_result == E_OUTOFMEMORY || failed_result == MF_E_INSUFFICIENT_BUFFER)
					return "there isn't enough memory for a video of this size";
				if (failed_result == HRESULT_FROM_WIN32(ERROR_DISK_FULL))
					return "the disk is full";
				return "the video couldn't be written, " + ErrorText(failed_result, failed_step);
			}

		private:
			bool SendSound(LONGLONG end)
			{
				const auto count = static_cast<size_t>(std::min(std::max(end - sound_samples, 0LL), static_cast<LONGLONG>(sound.size() / 2)));
				if (count == 0)
					return true;
				Com<IMFMediaBuffer> buffer;
				const LONGLONG start = sound_samples;
				sound_samples += count;
				if (!MakeBuffer(sound.data(), count * 2 * sizeof(int16_t), buffer))
					return false;
				sound.erase(sound.begin(), sound.begin() + count * 2);
				return WriteSample(sound_stream, buffer, start * SECOND / format.sound_rate, sound_samples * SECOND / format.sound_rate);
			}

			bool Check(HRESULT result, const char* step)
			{
				if (SUCCEEDED(result))
					return true;
				failed_result = result;
				failed_step = step;
				return false;
			}

			bool MakeBuffer(const void* from, size_t bytes, Com<IMFMediaBuffer>& buffer)
			{
				BYTE* data;
				const auto size = static_cast<DWORD>(bytes);
				if (!Check(MFCreateMemoryBuffer(size, &buffer), "making a buffer") || !Check(buffer->Lock(&data, nullptr, nullptr), "Lock"))
					return false;
				std::memcpy(data, from, size);
				return Check(buffer->Unlock(), "Unlock") && Check(buffer->SetCurrentLength(size), "SetCurrentLength");
			}

			bool WriteSample(DWORD to, Com<IMFMediaBuffer>& buffer, LONGLONG start, LONGLONG end)
			{
				Com<IMFSample> sample;
				return Check(MFCreateSample(&sample), "making a sample")
					&& Check(sample->AddBuffer(buffer.Get()), "AddBuffer")
					&& Check(sample->SetSampleTime(start), "SetSampleTime")
					&& Check(sample->SetSampleDuration(end - start), "SetSampleDuration")
					&& Check(writer->WriteSample(to, sample.Get()), to == stream ? "WriteSample" : "WriteSample for sound");
			}

			HRESULT SetSoundType(Com<IMFMediaType>& type, const GUID& subtype)
			{
				HRESULT result;
				if (FAILED(result = MFCreateMediaType(&type))
					|| FAILED(result = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio))
					|| FAILED(result = type->SetGUID(MF_MT_SUBTYPE, subtype))
					|| FAILED(result = type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16))
					|| FAILED(result = type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, format.sound_rate)))
					return result;
				return type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
			}

			HRESULT SetType(Com<IMFMediaType>& type, const GUID& subtype)
			{
				HRESULT result;
				if (FAILED(result = MFCreateMediaType(&type))
					|| FAILED(result = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video))
					|| FAILED(result = type->SetGUID(MF_MT_SUBTYPE, subtype))
					|| FAILED(result = type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive))
					|| FAILED(result = type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709))
					|| FAILED(result = type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709))
					|| FAILED(result = type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709))
					|| FAILED(result = type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235))
					|| FAILED(result = MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, format.width, format.height))
					|| FAILED(result = MFSetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, format.fps, 1)))
					return result;
				return MFSetAttributeRatio(type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
			}

			VideoFormat format;
			bool com = false, started = false;
			Com<IMFSinkWriter> writer;
			DWORD stream = 0, sound_stream = 0;
			LONGLONG frame = 0, sound_samples = 0;
			std::vector<int16_t> sound; // Waits for its picture.
			HRESULT failed_result = S_OK;
			const char* failed_step = "";
		};
	}

	std::unique_ptr<Encoder> MakeMp4Encoder(const std::filesystem::path& path, const VideoFormat& format, std::string& error)
	{
		// The plugin is linked in a way that it also loads without these.
		if (!LoadLibraryW(L"mfplat.dll") || !LoadLibraryW(L"mfreadwrite.dll")) {
			error = "Windows doesn't have Media Foundation, which you can add with the Media Feature Pack";
			return nullptr;
		}

		auto encoder = std::make_unique<Mp4Encoder>();
		HRESULT result = S_OK;
		if (const auto step = encoder->Start(path, format, result)) {
			error = "Windows couldn't start the video, " + ErrorText(result, step);
			return nullptr;
		}
		return encoder;
	}
}

#else

namespace camera
{
	std::unique_ptr<Encoder> MakeMp4Encoder(const std::filesystem::path&, const VideoFormat&, std::string& error)
	{
		error = "recording only works on Windows for now";
		return nullptr;
	}
}

#endif
