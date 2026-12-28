#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "camera.hpp"

namespace camera
{
	constexpr int SOUND_RATE = 44100;

	// A sound file of the game, always with one channel.
	struct Wave
	{
		int rate = 0;
		std::vector<int16_t> samples;
		int loop = -1; // Where it continues after the end, or -1.
	};
	bool ParseWave(const std::vector<uint8_t>& file, Wave& wave);

	// Speech is made of words, which are files. The game calls it by the name or the number of the line in sentences.txt.
	class Sentences
	{
	public:
		struct Word
		{
			std::string file;
			// In percent.
			int volume = 100, pitch = 100, start = 0, end = 100;
		};

		void Load(const std::string& text);
		std::vector<Word> Find(const std::string& name) const;

	private:
		std::vector<std::pair<std::string, std::string>> lines;
	};

	// The same values as in the functions of the engine.
	struct SoundStart
	{
		int entity = 0, channel = 0;
		std::string name;
		Vec3 origin;
		float volume = 1, attenuation = 0;
		int flags = 0, pitch = 100;
		bool only_player = false; // Nobody else hears it. Demos don't have this.
	};

	// Where something is heard from.
	struct Ears
	{
		Vec3 origin, angles;
		bool player = false;
	};

	// A sound as data in a demo, or without a sound, the start of all of them.
	std::vector<unsigned char> PackSound(const SoundStart* sound);
	enum class PackedSound { OTHER, START, SOUND };
	PackedSound UnpackSound(const unsigned char* data, int size, SoundStart& sound);

	// Plays the game's sounds again, but as they would be heard from the camera. The player's own sound doesn't change.
	class Mixer
	{
	public:
		class Game
		{
		public:
			virtual ~Game() = default;
			virtual bool LoadFile(const std::string& path, std::vector<uint8_t>& file) = 0;
			// Returns false if it isn't known where the entity is now.
			virtual bool EntityOrigin(int entity, Vec3& origin) = 0;
		};

		explicit Mixer(Game& game);

		// Every sound from the server, also far from the player.
		void ServerSound(const SoundStart& sound, double now);
		// Every sound that the player's game starts, which has most of the server's ones again.
		void ClientSound(const SoundStart& sound, double now);
		// The game loads something, so what was playing is over.
		void Restart();

		// Between these it plays the sounds. It always remembers the ones that repeat, like machines in the background.
		void Begin();
		void End();
		// The sounds of the last map are over.
		void Reset();

		// The ones that repeat, see above.
		const std::vector<SoundStart>& Remembered() const { return remembered; }

		// Samples for the left and the right side, for each one. The number of ears can't change after Begin().
		void Mix(const std::vector<Ears>& ears, int count, double now, std::vector<std::vector<int16_t>>& out);

	private:
		struct Part
		{
			std::shared_ptr<const Wave> wave;
			double position, end;
			float volume, pitch;
		};

		struct Voice
		{
			SoundStart sound;
			std::deque<Part> parts;
			double time; // When the game started it.
			bool started = false;
			std::vector<std::pair<float, float>> strengths; // Left and right, for every one of the ears.
		};

		void Start(const SoundStart& sound, double now, bool only_loops);
		void Remember(const SoundStart& sound);
		std::shared_ptr<const Wave> Load(const std::string& name);

		Game& game;
		bool playing = false;
		std::vector<SoundStart> remembered;
		std::vector<Voice> voices;
		std::map<std::string, std::shared_ptr<const Wave>> waves;
		std::unique_ptr<Sentences> sentences;

		struct FromServer
		{
			int entity, channel;
			std::string name;
			double time;
		};
		std::deque<FromServer> from_server;
	};
}
