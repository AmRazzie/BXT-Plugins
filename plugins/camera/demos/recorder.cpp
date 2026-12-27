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
			if (Recording()) {
				api->run(plugin, "stop");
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
			Print("Recording the demo " + path + ". Run bxt_camera_demo_record again to stop.");
		}
	}
}
