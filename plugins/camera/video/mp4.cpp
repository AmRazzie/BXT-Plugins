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
#include <string>
#include <vector>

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

		std::wstring Text(IMFAttributes* attributes, const GUID& key)
		{
			UINT32 length = 0;
			if (FAILED(attributes->GetStringLength(key, &length)))
				return L"";
			std::wstring text(length + 1, 0);
			if (FAILED(attributes->GetString(key, &text[0], length + 1, nullptr)))
				return L"";
			text.resize(length);
			return text;
		}

		struct HardwareEncoder
		{
			std::wstring name, vendor;
			GUID id = {};
			bool IsNvidia() const { return vendor.find(L"10DE") != std::wstring::npos || name.find(L"NVIDIA") != std::wstring::npos; }
		};

		// The encoders of the graphics cards, with NVIDIA first.
		std::vector<HardwareEncoder> HardwareEncoders(bool h265)
		{
			std::vector<HardwareEncoder> all;
			const MFT_REGISTER_TYPE_INFO output = { MFMediaType_Video, h265 ? MFVideoFormat_HEVC : MFVideoFormat_H264 };
			IMFActivate** found = nullptr;
			UINT32 count = 0;
			if (FAILED(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, nullptr, &output, &found, &count)))
				return all;
			for (UINT32 i = 0; i < count; ++i) {
				HardwareEncoder encoder;
				encoder.name = Text(found[i], MFT_FRIENDLY_NAME_Attribute);
				encoder.vendor = Text(found[i], MFT_ENUM_HARDWARE_VENDOR_ID_Attribute);
				found[i]->GetGUID(MFT_TRANSFORM_CLSID_Attribute, &encoder.id);
				all.push_back(encoder);
				found[i]->Release();
			}
			CoTaskMemFree(found);
			std::stable_partition(all.begin(), all.end(), [](const HardwareEncoder& encoder) { return encoder.IsNvidia(); });
			return all;
		}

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

			// Returns the step that failed, or nullptr. Usually the encoder of the graphics card is only used with any_hardware.
			const char* Start(const std::filesystem::path& path, const VideoFormat& new_format, bool any_hardware, HRESULT& result)
			{
				format = new_format;
				com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
				if (FAILED(result = MFStartup(MF_VERSION, MFSTARTUP_LITE)))
					return "MFStartup";
				started = true;
				Com<IMFAttributes> settings;
				if (FAILED(result = MFCreateAttributes(&settings, 1))
					|| FAILED(result = settings->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, any_hardware)))
					return "the settings";
				if (FAILED(result = MFCreateSinkWriterFromURL(path.c_str(), nullptr, settings.Get(), &writer)))
					return "making the file";

				Com<IMFMediaType> output, input;
				Com<IMFAttributes> parameters;
				if (FAILED(result = SetType(output, format.h265 ? MFVideoFormat_HEVC : MFVideoFormat_H264))
					|| FAILED(result = output->SetUINT32(MF_MT_AVG_BITRATE, format.bitrate))
					|| FAILED(result = output->SetUINT32(MF_MT_MPEG2_PROFILE,
						format.h265 ? static_cast<UINT32>(eAVEncH265VProfile_Main_420_8) : static_cast<UINT32>(eAVEncH264VProfile_High)))
					|| FAILED(result = writer->AddStream(output.Get(), &stream)))
					return "the output format";
				if (format.quality > 0 && (FAILED(result = MFCreateAttributes(&parameters, 2))
					|| FAILED(result = parameters->SetUINT32(CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_Quality))
					|| FAILED(result = parameters->SetUINT32(CODECAPI_AVEncCommonQuality, format.quality))))
					return "the quality";
				if (FAILED(result = SetType(input, MFVideoFormat_NV12))
					|| FAILED(result = input->SetUINT32(MF_MT_DEFAULT_STRIDE, format.width))
					|| FAILED(result = writer->SetInputMediaType(stream, input.Get(), parameters.Get())))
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

			// The vendor of the graphics card that makes the video, or an empty text for the processor.
			std::wstring Vendor()
			{
				Com<IMFSinkWriterEx> all;
				if (FAILED(writer->QueryInterface(IID_PPV_ARGS(&all))))
					return L"";
				for (DWORD i = 0; ; ++i) {
					Com<IMFTransform> transform;
					GUID category;
					if (FAILED(all->GetTransformForStream(stream, i, &category, &transform)))
						return L"";
					Com<IMFAttributes> attributes;
					if (category != MFT_CATEGORY_VIDEO_ENCODER || FAILED(transform->GetAttributes(&attributes)))
						continue;
					const auto vendor = Text(attributes.Get(), MFT_ENUM_HARDWARE_VENDOR_ID_Attribute);
					// Only the ones of graphics cards work like this.
					if (vendor.empty() && MFGetAttributeUINT32(attributes.Get(), MF_TRANSFORM_ASYNC, FALSE))
						return L"unknown";
					return vendor;
				}
			}

			std::string name;
			std::string Name() const override { return name; }

			std::string Error() const override
			{
				if (failed_result == E_OUTOFMEMORY || failed_result == MF_E_INSUFFICIENT_BUFFER)
					return "there isn't enough memory for a video of this size without ffmpeg.exe";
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

		std::string Utf8(const std::wstring& text)
		{
			return std::filesystem::path(text).u8string();
		}

		// Makes a short video, because some problems of a graphics card only happen later. Returns an empty text if it
		// worked, and then chosen is the encoder that Windows uses.
		std::string TryHardware(const std::filesystem::path& path, VideoFormat format, bool any_hardware,
			const std::vector<HardwareEncoder>& all, HardwareEncoder& chosen)
		{
			auto test = path;
			test.replace_extension(".test.mp4");
			format.sound_rate = 0;
			const auto check = [&]() -> std::string {
				Mp4Encoder encoder;
				HRESULT result = S_OK;
				if (const auto step = encoder.Start(test, format, any_hardware, result))
					return ErrorText(result, step);
				const auto vendor = encoder.Vendor();
				if (vendor.empty())
					return "Windows chose the processor";
				const auto found = std::find_if(all.begin(), all.end(), [&](const HardwareEncoder& other) { return other.vendor == vendor; });
				chosen = found == all.end() ? all.front() : *found;
				if (format.encoder == VideoFormat::Encoder::NVENC && !chosen.IsNvidia())
					return "Windows chose " + Utf8(chosen.name);
				const std::vector<uint8_t> grey(static_cast<size_t>(format.width) * format.height * 3 / 2, 128);
				return encoder.Write(grey, 10) && encoder.Finish() ? "" : encoder.Error();
			};
			const auto error = check();
			std::error_code ignored;
			std::filesystem::remove(test, ignored);
			return error;
		}

		std::unique_ptr<Encoder> MakeHardwareEncoder(const std::filesystem::path& path, const VideoFormat& format, std::string& error)
		{
			// Media Foundation stays on as long as this exists.
			struct Startup
			{
				const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
				const bool started = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
				~Startup()
				{
					if (started)
						MFShutdown();
					if (com)
						CoUninitialize();
				}
			} startup;

			const auto all = HardwareEncoders(format.h265);
			const std::string codec = format.h265 ? "H.265" : "H.264";
			if (all.empty()) {
				error = "Windows has no " + codec + " encoder for the graphics card";
				return nullptr;
			}
			const auto& best = all.front();
			if (format.encoder == VideoFormat::Encoder::NVENC && !best.IsNvidia()) {
				error = "Windows has no " + codec + " encoder for an NVIDIA graphics card, only " + Utf8(best.name);
				return nullptr;
			}

			// Windows prefers an encoder that this program registers for itself. If that doesn't work, it can choose one.
			const MFT_REGISTER_TYPE_INFO input = { MFMediaType_Video, MFVideoFormat_NV12 };
			const MFT_REGISTER_TYPE_INFO output = { MFMediaType_Video, format.h265 ? MFVideoFormat_HEVC : MFVideoFormat_H264 };
			const HRESULT registered = MFTRegisterLocalByCLSID(best.id, MFT_CATEGORY_VIDEO_ENCODER, best.name.c_str(),
				MFT_ENUM_FLAG_HARDWARE, 1, &input, 1, &output);
			for (const bool any_hardware : { false, true }) {
				HardwareEncoder chosen;
				const auto problem = !any_hardware && FAILED(registered) ? ErrorText(registered, "choosing it")
					: TryHardware(path, format, any_hardware, all, chosen);
				if (!problem.empty()) {
					error += (error.empty() ? Utf8(best.name) + " doesn't work: " : ", ") + problem;
					continue;
				}
				auto encoder = std::make_unique<Mp4Encoder>();
				HRESULT result = S_OK;
				if (const auto step = encoder->Start(path, format, any_hardware, result)) {
					error = Utf8(best.name) + " doesn't work: " + ErrorText(result, step);
					continue;
				}
				encoder->name = Utf8(chosen.name);
				// The encoder that's already in use stays.
				MFTUnregisterLocalByCLSID(best.id);
				return encoder;
			}
			MFTUnregisterLocalByCLSID(best.id);
			return nullptr;
		}
	}

	std::unique_ptr<Encoder> MakeMp4Encoder(const std::filesystem::path& path, const VideoFormat& format, std::string& error)
	{
		// The plugin is linked in a way that it also loads without these.
		if (!LoadLibraryW(L"mfplat.dll") || !LoadLibraryW(L"mfreadwrite.dll")) {
			error = "Windows doesn't have Media Foundation, which you can add with the Media Feature Pack";
			return nullptr;
		}

		std::string why; // The graphics card isn't used.
		if (format.encoder != VideoFormat::Encoder::CPU) {
			auto encoder = MakeHardwareEncoder(path, format, why);
			if (encoder)
				return encoder;
			if (format.encoder != VideoFormat::Encoder::AUTO) {
				error = why;
				return nullptr;
			}
		}

		auto encoder = std::make_unique<Mp4Encoder>();
		HRESULT result = S_OK;
		if (const auto step = encoder->Start(path, format, false, result)) {
			error = "Windows couldn't start the video, " + ErrorText(result, step);
			if (format.h265)
				error += ", so maybe it has no H.265 encoder" + (why.empty() ? "" : " (" + why + ")");
			return nullptr;
		}
		encoder->name = "the processor" + (why.empty() ? "" : ", because " + why);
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
