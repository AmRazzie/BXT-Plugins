// Stops the sounds from the level before when a demo loads the next one.

#include "demo.hpp"

#include <cstdint>
#include <cstdio>

namespace camera
{
	namespace demo
	{
		namespace
		{
			// The function of the command stopsound. The engine gives it to the console with its name:
			// push <function>, push <name>, call.
			void (__cdecl* FindFunction())()
			{
				constexpr char NAME[] = "00 73 74 6F 70 73 6F 75 6E 64 00"; // "stopsound"
				const auto name = reinterpret_cast<uintptr_t>(api->find_pattern(plugin, "engine", NAME));
				if (!name)
					return nullptr;
				const auto text = static_cast<uint32_t>(name + 1);
				char pattern[64];
				std::snprintf(pattern, sizeof(pattern), "68 ?? ?? ?? ?? 68 %02X %02X %02X %02X E8",
					text & 0xFF, text >> 8 & 0xFF, text >> 16 & 0xFF, text >> 24);
				const auto code = static_cast<const uint8_t*>(api->find_pattern(plugin, "engine", pattern));
				uint32_t function;
				if (!code || !api->read_memory(plugin, code + 1, &function, sizeof(function)))
					return nullptr;
				size_t size = 0;
				const auto engine = reinterpret_cast<uintptr_t>(api->module(plugin, "engine", &size));
				return function >= engine && function < engine + size ? reinterpret_cast<void (__cdecl*)()>(static_cast<uintptr_t>(function)) : nullptr;
			}
		}

		void StopSounds()
		{
			static const auto stop = FindFunction();
			// The command only runs in the next frame, when sounds of the new level may have started.
			if (stop)
				stop();
			else
				api->run(plugin, "stopsound");
		}
	}
}
