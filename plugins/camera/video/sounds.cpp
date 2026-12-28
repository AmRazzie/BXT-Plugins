// Tells the mixer about all sounds of the game.

#include "record.hpp"

#include <cstring>

#include "demo.hpp"

namespace camera
{
	namespace
	{
		void (__cdecl* next_S_StartDynamicSound)(int, int, void*, float*, float, float, int, int);

		// The voice of the suit is only in the player's ears.
		bool IsForPlayer(const char* name)
		{
			return !std::strncmp(name, "!HEV_", 5) || std::strstr(name, "fvox/");
		}

		void (*original_EmitSound)(edict_t*, int, const char*, float, float, int, int);
		void (*original_EmitAmbientSound)(edict_t*, float*, const char*, float, float, int, int);
		void (*original_PlaySound)(int, float*, int, const char*, float, float, int, int);
		void (*original_StopSound)(int, int, const char*);
		bool tried_server = false, tried_events = false;

		void Send(const SoundStart& sound)
		{
			mixer->ServerSound(sound, Now());
			if (!sound.only_player)
				demo::WriteSound(sound);
		}

		int Index(edict_t* entity)
		{
			const auto edicts = static_cast<edict_t*>(api->get_interface(plugin, "edicts"));
			return entity && edicts && entity >= edicts ? static_cast<int>(entity - edicts) : 0;
		}

		void EmitSound(edict_t* entity, int channel, const char* name, float volume, float attenuation, int flags, int pitch)
		{
			if (entity && name) {
				const auto& v = entity->v;
				float origin[3];
				for (int i = 0; i < 3; ++i)
					origin[i] = v.origin[i] + (v.mins[i] + v.maxs[i]) / 2;
				Send({ Index(entity), channel, name, { origin[0], origin[1], origin[2] }, volume, attenuation, flags, pitch, IsForPlayer(name) });
			}
			original_EmitSound(entity, channel, name, volume, attenuation, flags, pitch);
		}

		// These already go to everyone.
		void EmitAmbientSound(edict_t* entity, float* origin, const char* name, float volume, float attenuation, int flags, int pitch)
		{
			if (origin && name)
				Send({ Index(entity), CHAN_STATIC, name, { origin[0], origin[1], origin[2] }, volume, attenuation, flags, pitch });
			original_EmitAmbientSound(entity, origin, name, volume, attenuation, flags, pitch);
		}

		// The sounds that the player's game starts, for example from their own weapon or from a demo.
		void __cdecl S_StartDynamicSound(int entity, int channel, void* sound, float* origin, float volume, float attenuation,
			int flags, int pitch)
		{
			// All sounds on the way at once would be loud.
			if (demo::Moving() && !(flags & STOP))
				return;
			next_S_StartDynamicSound(entity, channel, sound, origin, volume, attenuation, flags, pitch);

			// The first thing in there is the name. Negative channels are for the sounds of menus.
			char name[65] = {};
			if (channel < 0 || channel >= CHAN_NETWORKVOICE_BASE || !origin
				|| !api->read_memory(plugin, sound, name, 64) || !name[0])
				return;
			mixer->ClientSound({ entity, channel, name, { origin[0], origin[1], origin[2] }, volume, attenuation, flags, pitch, IsForPlayer(name) }, Now());
		}

		// What the weapons do on the player's side.
		void PlaySound(int entity, float* origin, int channel, const char* name, float volume, float attenuation, int flags, int pitch)
		{
			original_PlaySound(entity, origin, channel, name, volume, attenuation, flags, pitch);
			if (origin && name)
				mixer->ClientSound({ entity, channel, name, { origin[0], origin[1], origin[2] }, volume, attenuation, flags, pitch, IsForPlayer(name) }, Now());
		}

		void StopSound(int entity, int channel, const char* name)
		{
			original_StopSound(entity, channel, name);
			if (name)
				mixer->ClientSound({ entity, channel, name, {}, 0, 0, STOP, 100 }, Now());
		}
	}

	void HookServerSounds()
	{
		const auto functions = static_cast<enginefuncs_t*>(api->get_interface(plugin, "enginefuncs"));
		if (tried_server || !functions)
			return;
		tried_server = true;
		const bool sounds = Hook(functions->pfnEmitSound, EmitSound, &original_EmitSound);
		const bool ambient = Hook(functions->pfnEmitAmbientSound, EmitAmbientSound, &original_EmitAmbientSound);
		if (!sounds || !ambient)
			Print("pfnEmitSound or pfnEmitAmbientSound couldn't be hooked in this game, so videos don't have all sounds.");
	}

	void HookEventSounds()
	{
		const auto client = static_cast<cl_enginefunc_t*>(api->get_interface(plugin, "cl_enginefuncs"));
		if (tried_events || !client || !client->pEventAPI)
			return;
		tried_events = true;
		Hook(client->pEventAPI->EV_StopSound, StopSound, &original_StopSound);
		// Otherwise all of these are already in there.
		if (!next_S_StartDynamicSound)
			Hook(client->pEventAPI->EV_PlaySound, PlaySound, &original_PlaySound);
	}

	std::vector<Function> SoundFunctions()
	{
		return {
			FUNCTION("engine", S_StartDynamicSound, "videos of demos only have sounds if bxt_camera_demo_everything was on"),
		};
	}
}
