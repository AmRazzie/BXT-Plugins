// Recording demos, also with what the game wouldn't put there.

#include "demo.hpp"

#include "record.hpp"
#include "saved.hpp"

namespace camera
{
	namespace demo
	{
		void (__cdecl* original_ReadBuffer)(int, unsigned char*);

		namespace
		{
			void (*original_MessageBegin)(int, int, const float*, edict_t*);
			bool tried_messages = false;
			bool started = false; // Whether the sounds go into the demo.

			// The demo that the player started here. Loading a save ends it for the engine, so it goes on in another file.
			struct Kept
			{
				std::string path; // Without a number, or empty if there's none.
				bool runs = false; // The engine started to record it.
				bool loads = false; // A map was loaded after that.
				double since = 0; // When it was started, or when the map was loaded.
				int missing = 0; // For how many frames the engine doesn't record.
				int ready = 0; // For how many frames the player has been in the new level.
				int tries = 0;
				double tried = 0;
			} kept;

			// "demos/run" goes on in "demos/run_2".
			std::string NextPart(const std::string& path)
			{
				std::error_code error;
				for (int part = 2;; ++part) {
					const auto next = path + "_" + std::to_string(part);
					if (!std::filesystem::exists(GameFolder() / (next + ".dem"), error))
						return next;
				}
			}

			void KeepRecording()
			{
				constexpr double START_SECONDS = 2, LOAD_SECONDS = 60, TRY_SECONDS = 1;
				constexpr int LOAD_FRAMES = 3, READY_FRAMES = 3, MOST_TRIES = 5;
				if (kept.path.empty())
					return;
				if (Recording()) {
					// It also comes here after a level change, which doesn't end a demo.
					kept.runs = true;
					kept.loads = false;
					kept.missing = 0;
					return;
				}
				// Without a map that loads, the player stopped it in another way.
				const bool over = game->PlayingDemo() || (kept.loads ? Now() - kept.since > LOAD_SECONDS
					: kept.runs ? ++kept.missing > LOAD_FRAMES : Now() - kept.since > START_SECONDS);
				if (over) {
					kept = {};
					return;
				}
				if (!kept.loads)
					return;
				// The engine only records when the player is in the level.
				const auto client = game->Client();
				const auto player = game->LocalPlayer();
				kept.ready = client && player && player->curstate.messagenum > 0 && client->GetClientTime() > 0 ? kept.ready + 1 : 0;
				if (kept.ready < READY_FRAMES || (kept.tries > 0 && Now() - kept.tried < TRY_SECONDS))
					return;
				if (kept.tries++ >= MOST_TRIES) {
					Print("The demo couldn't go on after loading. Run bxt_camera_demo_record to record a new one.");
					kept = {};
					return;
				}
				kept.tried = Now();
				const auto path = NextPart(kept.path);
				api->run(plugin, ("record \"" + path + "\"").c_str());
				if (kept.tries == 1)
					Print("The recording goes on in the demo " + path + ".");
			}

			// The game only puts the sounds near the player there, so these are extra data for the client library, which ignores what
			// it doesn't know. That way they also play without this plugin.
			void WriteData(std::vector<unsigned char> data)
			{
				if (const auto client = game->Client())
					client->pDemoAPI->WriteBuffer(static_cast<int>(data.size()), data.data());
			}

			// The server only sends explosions and other effects to players nearby. This sends all of them.
			void MessageBegin(int destination, int type, const float* origin, edict_t* entity)
			{
				if (destination >= MSG_PVS && destination <= MSG_PAS_R && view->SendsEverything())
					destination = destination == MSG_PVS || destination == MSG_PAS ? MSG_BROADCAST : MSG_ALL;
				original_MessageBegin(destination, type, origin, entity);
			}

			void HookMessages()
			{
				const auto functions = static_cast<enginefuncs_t*>(api->get_interface(plugin, "enginefuncs"));
				if (tried_messages || !functions)
					return;
				tried_messages = true;
				if (!Hook(functions->pfnMessageBegin, MessageBegin, &original_MessageBegin))
					Print("pfnMessageBegin couldn't be hooked in this game, so demos don't have all far effects.");
			}
		}

		void WriteSound(const SoundStart& sound)
		{
			if (started && view->SendsEverything())
				WriteData(PackSound(&sound));
		}

		void UpdateRecording()
		{
			KeepRecording();
			const bool everything = Enabled(cvars.demo_everything);
			view->SetDemoEverything(everything);
			if (everything) {
				HookMessages();
				HookServerSounds();
			}
			const bool record = view->SendsEverything();
			// At the start it needs the sounds that are already playing in the background.
			if (record && !started) {
				WriteData(PackSound(nullptr));
				for (const auto& sound : mixer->Remembered())
					WriteData(PackSound(&sound));
			}
			started = record;
		}

		void __cdecl Demo_ReadBuffer(int size, unsigned char* buffer)
		{
			SoundStart sound;
			switch (UnpackSound(buffer, size, sound)) {
			case PackedSound::OTHER:
				original_ReadBuffer(size, buffer);
				break;
			case PackedSound::START:
				mixer->Reset();
				break;
			case PackedSound::SOUND:
				mixer->ServerSound(sound, Now());
				break;
			}
		}

		void NewMap()
		{
			started = false;
			if (kept.path.empty() || !kept.runs)
				return;
			kept.loads = true;
			kept.since = Now();
			kept.ready = kept.tries = 0;
		}

		std::filesystem::path GameFolder()
		{
			const auto client = game->Client();
			const auto name = client ? client->pfnGetGameDirectory() : nullptr;
			return std::filesystem::path(name && *name ? name : "valve");
		}

		bool Recording()
		{
			const auto client = game->Client();
			return client && client->pDemoAPI->IsRecording();
		}

		void BXT_CALL RecordCommand(bxt_plugin*, int argc, const char* const* argv, void*)
		{
			if (Recording() || kept.loads) {
				if (Recording())
					api->run(plugin, "stop");
				kept = {};
				Print("The demo is recorded.");
				return;
			}
			if (LoadedMap().empty())
				return;
			if (game->PlayingDemo()) {
				Print("A demo is playing now.");
				return;
			}
			auto name = JoinName(argc, argv);
			if (name.empty()) {
				name = Map() + "_" + DateText();
				std::replace(name.begin(), name.end(), '.', '_');
			}
			if (!SavedCameras::ValidName(name) || name.find_first_of("/:*?<>|;.") != std::string::npos) {
				Print("Usage: bxt_camera_demo_record [name], where the name can be used for a file");
				return;
			}
			std::error_code error;
			const auto demos = GameFolder() / FOLDER;
			std::filesystem::create_directories(demos, error);
			if (!std::filesystem::is_directory(demos, error)) {
				Print("This folder couldn't be made: " + demos.u8string());
				return;
			}
			if (std::filesystem::exists(demos / (name + ".dem"), error)) {
				Print("There's already a demo with this name.");
				return;
			}
			const auto path = std::string(FOLDER) + "/" + name;
			api->run(plugin, ("record \"" + path + "\"").c_str());
			kept = {};
			kept.path = path;
			kept.since = Now();
			Print("Recording the demo " + path + ". Run bxt_camera_demo_record again to stop.");
		}
	}
}
