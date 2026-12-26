#include "video.hpp"

#ifdef _WIN32

#define NOMINMAX
#include <Windows.h>

#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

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
				if (FAILED(result = writer->BeginWriting()))
					return "BeginWriting";
				return nullptr;
			}

			bool Write(const std::vector<uint8_t>& picture, int count) override
			{
				Com<IMFMediaBuffer> buffer;
				BYTE* data;
				const auto size = static_cast<DWORD>(picture.size());
				if (FAILED(MFCreateMemoryBuffer(size, &buffer)) || FAILED(buffer->Lock(&data, nullptr, nullptr)))
					return false;
				std::memcpy(data, picture.data(), size);
				if (FAILED(buffer->Unlock()) || FAILED(buffer->SetCurrentLength(size)))
					return false;

				for (int i = 0; i < count; ++i, ++frame) {
					Com<IMFSample> sample;
					const LONGLONG start = frame * SECOND / format.fps;
					if (FAILED(MFCreateSample(&sample))
						|| FAILED(sample->AddBuffer(buffer.Get()))
						|| FAILED(sample->SetSampleTime(start))
						|| FAILED(sample->SetSampleDuration((frame + 1) * SECOND / format.fps - start))
						|| FAILED(writer->WriteSample(stream, sample.Get())))
						return false;
				}
				return true;
			}

			bool Finish() override
			{
				return SUCCEEDED(writer->Finalize());
			}

		private:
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
			DWORD stream = 0;
			LONGLONG frame = 0;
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
			char text[128];
			std::snprintf(text, sizeof(text), "Windows couldn't start the video, error 0x%08lX at %s",
				static_cast<unsigned long>(result), step);
			error = text;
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
