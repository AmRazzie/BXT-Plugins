#include "wave_file.hpp"

namespace camera
{
	namespace
	{
		constexpr int SIDES = 2, SAMPLE_BYTES = 2, START_BYTES = 44;

		void Add(std::vector<char>& data, uint32_t number, int bytes)
		{
			for (int i = 0; i < bytes; ++i)
				data.push_back(static_cast<char>(number >> (8 * i) & 0xFF));
		}

		void Add(std::vector<char>& data, const char (&name)[5])
		{
			data.insert(data.end(), name, name + 4);
		}
	}

	void WaveFile::WriteStart()
	{
		std::vector<char> start;
		Add(start, "RIFF");
		Add(start, bytes + START_BYTES - 8, 4);
		Add(start, "WAVE");
		Add(start, "fmt ");
		Add(start, 16, 4);
		Add(start, 1, 2); // Not compressed.
		Add(start, SIDES, 2);
		Add(start, static_cast<uint32_t>(rate), 4);
		Add(start, static_cast<uint32_t>(rate) * SIDES * SAMPLE_BYTES, 4);
		Add(start, SIDES * SAMPLE_BYTES, 2);
		Add(start, SAMPLE_BYTES * 8, 2);
		Add(start, "data");
		Add(start, bytes, 4);
		file.write(start.data(), static_cast<std::streamsize>(start.size()));
	}

	bool WaveFile::Open(const std::filesystem::path& path, int new_rate)
	{
		rate = new_rate;
		bytes = 0;
		file.close();
		file.clear();
		file.open(path, std::ios::binary | std::ios::trunc);
		if (!file)
			return false;
		WriteStart();
		return file.good();
	}

	bool WaveFile::Write(const std::vector<int16_t>& samples)
	{
		// The format can't have more than 4 GB, which is more than six hours.
		const uint64_t size = samples.size() * sizeof(int16_t);
		if (bytes + size + START_BYTES > UINT32_MAX)
			return false;
		file.write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(size));
		bytes += static_cast<uint32_t>(size);
		return file.good();
	}

	bool WaveFile::Close()
	{
		if (!file.is_open())
			return true;
		file.seekp(0);
		WriteStart();
		file.close();
		return !file.fail();
	}
}
