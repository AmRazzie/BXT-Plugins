#include "sound.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <sstream>

namespace camera
{
	namespace
	{
		constexpr int CHANNEL_AUTO = 0, CHANNEL_STATIC = 6;
		constexpr int FLAG_STOP = 1 << 5, FLAG_VOLUME = 1 << 6, FLAG_PITCH = 1 << 7;
		constexpr size_t MAX_VOICES = 256;
		// The client gets a sound of the server in the next packet.
		constexpr double SAME_SOUND_TIME = 0.5;
		constexpr double LATE = 1;
		// Room for many sounds at the same time.
		constexpr float LOUDNESS = 0.7f;

		uint32_t Read(const uint8_t* data, int size)
		{
			uint32_t value = 0;
			for (int i = 0; i < size; ++i)
				value |= static_cast<uint32_t>(data[i]) << (8 * i);
			return value;
		}

		std::string Lower(std::string text)
		{
			for (auto& c : text)
				c = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			return text;
		}

		bool IsSentence(const std::string& name)
		{
			return !name.empty() && name[0] == '!';
		}

		// The names without the marks for the engine, such as "*" for streaming.
		std::string FileName(const std::string& name)
		{
			const auto start = name.find_first_not_of("*#@><^)}");
			return start == std::string::npos ? "" : Lower(name.substr(start));
		}

		bool SameChannel(const SoundStart& a, const SoundStart& b)
		{
			if (a.entity != b.entity || a.channel != b.channel)
				return false;
			// Many of these can play at once.
			return a.channel != CHANNEL_STATIC || FileName(a.name) == FileName(b.name);
		}
	}

	bool ParseWave(const std::vector<uint8_t>& file, Wave& wave)
	{
		if (file.size() < 12 || std::memcmp(file.data(), "RIFF", 4) || std::memcmp(file.data() + 8, "WAVE", 4))
			return false;

		int channels = 0, bits = 0;
		const uint8_t* data = nullptr;
		size_t data_size = 0;
		wave = {};
		for (size_t at = 12; at + 8 <= file.size();) {
			const auto chunk = file.data() + at;
			const size_t size = std::min<size_t>(Read(chunk + 4, 4), file.size() - at - 8);
			const auto body = chunk + 8;
			if (!std::memcmp(chunk, "fmt ", 4) && size >= 16) {
				if (Read(body, 2) != 1)
					return false;
				channels = Read(body + 2, 2);
				wave.rate = Read(body + 4, 4);
				bits = Read(body + 14, 2);
			} else if (!std::memcmp(chunk, "data", 4)) {
				data = body;
				data_size = size;
			} else if (!std::memcmp(chunk, "cue ", 4) && size >= 28 && Read(body, 4) > 0) {
				wave.loop = static_cast<int>(Read(body + 24, 4));
			}
			at += 8 + size + (size & 1);
		}
		if (!data || (channels != 1 && channels != 2) || (bits != 8 && bits != 16) || wave.rate < 1000 || wave.rate > 200000)
			return false;

		const size_t step = channels * bits / 8;
		wave.samples.resize(data_size / step);
		for (size_t i = 0; i < wave.samples.size(); ++i) {
			int sum = 0;
			for (int channel = 0; channel < channels; ++channel) {
				const auto sample = data + i * step + channel * bits / 8;
				sum += bits == 8 ? (sample[0] - 128) * 256 : static_cast<int16_t>(Read(sample, 2));
			}
			wave.samples[i] = static_cast<int16_t>(sum / channels);
		}
		if (wave.loop >= static_cast<int>(wave.samples.size()))
			wave.loop = -1;
		return !wave.samples.empty();
	}

	void Sentences::Load(const std::string& text)
	{
		lines.clear();
		std::istringstream stream(text);
		for (std::string line; std::getline(stream, line);) {
			line = line.substr(0, line.find('\r'));
			const auto start = line.find_first_not_of(" \t");
			if (start == std::string::npos || line.compare(start, 1, "/") == 0)
				continue;
			const auto end = line.find_first_of(" \t", start);
			if (end == std::string::npos)
				continue;
			lines.emplace_back(Lower(line.substr(start, end - start)), Lower(line.substr(end)));
		}
	}

	std::vector<Sentences::Word> Sentences::Find(const std::string& full_name) const
	{
		const auto name = Lower(full_name.substr(IsSentence(full_name) ? 1 : 0));
		const std::string* text = nullptr;
		if (!name.empty() && std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isdigit(c); })) {
			const auto index = std::strtoul(name.c_str(), nullptr, 10);
			if (index < lines.size())
				text = &lines[index].second;
		} else {
			for (const auto& line : lines)
				if (line.first == name) {
					text = &line.second;
					break;
				}
		}
		if (!text)
			return {};

		// All words are in the folder of the first one.
		std::string folder = "vox/";
		const auto slash = text->rfind('/');
		if (slash != std::string::npos) {
			const auto begin = text->find_last_of(" \t)", slash);
			const auto first = begin == std::string::npos ? 0 : begin + 1;
			folder = text->substr(first, slash + 1 - first);
		}

		std::vector<Word> words;
		Word defaults;
		const auto add = [&](std::string word, const Word& settings) {
			word = word.substr(word.rfind('/') + 1);
			if (word.empty())
				return;
			words.push_back(settings);
			words.back().file = folder + word + ".wav";
		};
		for (size_t i = 0; i < text->size();) {
			const char c = (*text)[i];
			if (c == ' ' || c == '\t') {
				++i;
				continue;
			}
			if (c == ',' || c == '.') {
				add(c == ',' ? "_comma" : "_period", defaults);
				++i;
				continue;
			}
			const auto end = std::min(text->find_first_of(" \t,.(", i), text->size());
			const auto word = text->substr(i, end - i);
			i = end;
			Word settings = defaults;
			if (i < text->size() && (*text)[i] == '(') {
				const auto close = std::min(text->find(')', i), text->size());
				std::istringstream values(text->substr(i + 1, close - i - 1));
				for (std::string value; values >> value;) {
					const int number = std::atoi(value.c_str() + 1);
					switch (value[0]) {
					case 'v': settings.volume = number; break;
					case 'p': settings.pitch = number; break;
					case 's': settings.start = number; break;
					case 'e': settings.end = number; break;
					}
				}
				i = std::min(close + 1, text->size());
				// Without a word, they are for all the next ones.
				if (word.empty())
					defaults = settings;
			}
			add(word, settings);
		}
		return words;
	}

	namespace
	{
		// "BXCS", and then 1 for this version of the format. The client library sees it as an unknown type of data.
		constexpr unsigned char SOUND_MARK[] = { 'B', 'X', 'C', 'S', 1 };

		// Calls the function with every number in it, in the same order for both ways.
		template<typename Sound, typename Function>
		void ForEachNumber(Sound& sound, Function function)
		{
			function(sound.entity);
			function(sound.channel);
			function(sound.origin.x);
			function(sound.origin.y);
			function(sound.origin.z);
			function(sound.volume);
			function(sound.attenuation);
			function(sound.flags);
			function(sound.pitch);
		}
		constexpr size_t NUMBERS = 9 * 4;
	}

	std::vector<unsigned char> PackSound(const SoundStart* sound)
	{
		std::vector<unsigned char> data(std::begin(SOUND_MARK), std::end(SOUND_MARK));
		if (!sound)
			return data;
		ForEachNumber(*sound, [&](const auto& number) {
			static_assert(sizeof(number) == 4, "all of them have the same size");
			const auto bytes = reinterpret_cast<const unsigned char*>(&number);
			data.insert(data.end(), bytes, bytes + 4);
		});
		data.insert(data.end(), sound->name.begin(), sound->name.begin() + std::min<size_t>(sound->name.size(), 255));
		return data;
	}

	PackedSound UnpackSound(const unsigned char* data, int size, SoundStart& sound)
	{
		constexpr size_t mark = sizeof(SOUND_MARK);
		const auto length = static_cast<size_t>(std::max(size, 0));
		if (!data || length < mark || std::memcmp(data, SOUND_MARK, mark))
			return PackedSound::OTHER;
		if (length < mark + NUMBERS + 1)
			return PackedSound::START;
		size_t at = mark;
		ForEachNumber(sound, [&](auto& number) {
			std::memcpy(&number, data + at, 4);
			at += 4;
		});
		sound.name.assign(data + at, data + length);
		return PackedSound::SOUND;
	}

	Mixer::Mixer(Game& game)
		: game(game)
	{
	}

	std::shared_ptr<const Wave> Mixer::Load(const std::string& name)
	{
		const auto it = waves.find(name);
		if (it != waves.end())
			return it->second;

		auto wave = std::make_shared<Wave>();
		std::vector<uint8_t> file;
		if (!game.LoadFile("sound/" + name, file) || !ParseWave(file, *wave))
			wave.reset();
		return waves[name] = wave;
	}

	void Mixer::Remember(const SoundStart& sound)
	{
		if (sound.channel != CHANNEL_STATIC || sound.only_player || IsSentence(sound.name))
			return;
		const auto it = std::find_if(remembered.begin(), remembered.end(), [&](const SoundStart& other) {
			return SameChannel(sound, other);
		});
		if (sound.flags & FLAG_STOP) {
			if (it != remembered.end())
				remembered.erase(it);
		} else if (it != remembered.end()) {
			*it = sound;
		} else if (remembered.size() < 1024) {
			remembered.push_back(sound);
		}
	}

	void Mixer::Start(const SoundStart& sound, double now, bool only_loops)
	{
		const auto it = std::find_if(voices.begin(), voices.end(), [&](const Voice& voice) {
			return sound.channel != CHANNEL_AUTO && SameChannel(sound, voice.sound);
		});
		if (sound.flags & FLAG_STOP) {
			voices.erase(std::remove_if(voices.begin(), voices.end(), [&](const Voice& voice) {
				return SameChannel(sound, voice.sound)
					&& (sound.channel != CHANNEL_AUTO || FileName(sound.name) == FileName(voice.sound.name));
			}), voices.end());
			return;
		}
		if ((sound.flags & (FLAG_VOLUME | FLAG_PITCH)) && it != voices.end()) {
			if (sound.flags & FLAG_VOLUME)
				it->sound.volume = sound.volume;
			if (sound.flags & FLAG_PITCH)
				it->sound.pitch = sound.pitch;
			return;
		}

		Voice voice;
		voice.sound = sound;
		voice.time = now;
		if (IsSentence(sound.name)) {
			if (!sentences) {
				sentences = std::make_unique<Sentences>();
				std::vector<uint8_t> file;
				if (game.LoadFile("sound/sentences.txt", file))
					sentences->Load(std::string(file.begin(), file.end()));
			}
			for (const auto& word : sentences->Find(sound.name))
				if (const auto wave = Load(word.file)) {
					const double size = static_cast<double>(wave->samples.size());
					voice.parts.push_back({ wave, size * std::min(std::max(word.start, 0), 100) / 100,
						size * std::min(std::max(word.end, 0), 100) / 100, word.volume / 100.0f, word.pitch / 100.0f });
				}
		} else if (const auto wave = Load(FileName(sound.name))) {
			if (!only_loops || wave->loop >= 0)
				voice.parts.push_back({ wave, 0, static_cast<double>(wave->samples.size()), 1, 1 });
		}

		// A new sound replaces the old one on the same channel.
		if (it != voices.end())
			voices.erase(it);
		if (!voice.parts.empty() && voices.size() < MAX_VOICES)
			voices.push_back(std::move(voice));
	}

	void Mixer::ServerSound(const SoundStart& sound, double now)
	{
		Remember(sound);
		if (!playing)
			return;
		while (!from_server.empty() && now - from_server.front().time > SAME_SOUND_TIME)
			from_server.pop_front();
		from_server.push_back({ sound.entity, sound.channel, IsSentence(sound.name) ? "!" : FileName(sound.name), now });
		Start(sound, now, false);
	}

	void Mixer::ClientSound(const SoundStart& sound, double now)
	{
		const auto name = IsSentence(sound.name) ? "!" : FileName(sound.name);
		const auto it = std::find_if(from_server.begin(), from_server.end(), [&](const FromServer& other) {
			return other.entity == sound.entity && other.channel == sound.channel && other.name == name
				&& now - other.time <= SAME_SOUND_TIME;
		});
		if (it != from_server.end()) {
			from_server.erase(it);
			return;
		}
		Remember(sound);
		if (playing)
			Start(sound, now, false);
	}

	void Mixer::Begin()
	{
		End();
		playing = true;
		Restart();
	}

	void Mixer::End()
	{
		playing = false;
		voices.clear();
		from_server.clear();
		waves.clear();
		sentences.reset();
	}

	void Mixer::Restart()
	{
		voices.clear();
		if (playing)
			for (const auto& sound : remembered)
				Start(sound, 0, true);
	}

	void Mixer::Reset()
	{
		remembered.clear();
		voices.clear();
		from_server.clear();
	}

	void Mixer::Mix(const std::vector<Ears>& ears, int count, double now, std::vector<std::vector<int16_t>>& out)
	{
		out.assign(ears.size(), {});
		if (count <= 0)
			return;
		std::vector<Vec3> sides;
		for (const auto& one : ears) {
			const float angles[] = { one.angles.x, one.angles.y, one.angles.z };
			float forward[3], side[3], up[3];
			AngleVectors(angles, forward, side, up);
			sides.push_back({ side[0], side[1], side[2] });
		}

		// If the video waited, for example because there was no camera, the short sounds from then are over.
		voices.erase(std::remove_if(voices.begin(), voices.end(), [&](const Voice& voice) {
			return !voice.started && now - voice.time > LATE && (voice.parts.size() > 1 || voice.parts.front().wave->loop < 0);
		}), voices.end());

		std::vector<std::vector<float>> sums(ears.size(), std::vector<float>(static_cast<size_t>(count) * 2));
		std::vector<std::pair<float, float>> wanted(ears.size()), steps(ears.size());
		for (auto& voice : voices) {
			auto& sound = voice.sound;
			if (sound.entity > 0)
				game.EntityOrigin(sound.entity, sound.origin);

			for (size_t i = 0; i < ears.size(); ++i) {
				// Like in the engine: the sound gets quieter in a straight line, and the sides depend on the direction.
				const auto& from = ears[i].origin;
				const auto& side = sides[i];
				const float x = sound.origin.x - from.x, y = sound.origin.y - from.y, z = sound.origin.z - from.z;
				const float distance = std::sqrt(x * x + y * y + z * z);
				const float direction = distance > 0 ? (x * side.x + y * side.y + z * side.z) / distance : 0;
				const float strength = sound.only_player && !ears[i].player ? 0 : sound.volume * (1 - distance * sound.attenuation / 1000);
				wanted[i] = { std::min(std::max(strength * (1 - direction), 0.0f), 1.0f), std::min(std::max(strength * (1 + direction), 0.0f), 1.0f) };
			}
			if (!voice.started || voice.strengths.size() != ears.size()) {
				voice.strengths = wanted;
				voice.started = true;
			}
			// Without steps, which would be heard as clicks.
			for (size_t i = 0; i < ears.size(); ++i)
				steps[i] = { (wanted[i].first - voice.strengths[i].first) / count, (wanted[i].second - voice.strengths[i].second) / count };

			for (int i = 0; i < count && !voice.parts.empty(); ++i) {
				auto& part = voice.parts.front();
				const auto& samples = part.wave->samples;
				const auto index = static_cast<size_t>(part.position);
				if (index < samples.size()) {
					const float fraction = static_cast<float>(part.position - index);
					const size_t after = index + 1 < samples.size() ? index + 1 : part.wave->loop >= 0 ? part.wave->loop : index;
					const float sample = (samples[index] * (1 - fraction) + samples[after] * fraction) * part.volume;
					for (size_t j = 0; j < ears.size(); ++j) {
						auto& strength = voice.strengths[j];
						strength.first += steps[j].first;
						strength.second += steps[j].second;
						sums[j][2 * i] += sample * strength.first;
						sums[j][2 * i + 1] += sample * strength.second;
					}
				}
				part.position += static_cast<double>(part.wave->rate) / SOUND_RATE * std::max(part.pitch * sound.pitch / 100, 0.01f);
				if (part.position >= part.end) {
					if (part.wave->loop >= 0 && !IsSentence(sound.name))
						part.position = part.wave->loop + std::fmod(part.position - part.end, part.end - part.wave->loop);
					else
						voice.parts.pop_front();
				}
			}
			voice.strengths = wanted;
		}
		voices.erase(std::remove_if(voices.begin(), voices.end(), [](const Voice& voice) { return voice.parts.empty(); }),
			voices.end());

		for (size_t i = 0; i < ears.size(); ++i)
			for (const auto value : sums[i])
				out[i].push_back(static_cast<int16_t>(std::min(std::max(value * LOUDNESS, -32768.0f), 32767.0f)));
	}
}
