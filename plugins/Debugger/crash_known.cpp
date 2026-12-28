#include "crash.hpp"

#include <cstring>

namespace debugger
{
	namespace
	{
		using Code = unsigned char;

		// Finds this in the compiled code of the game, where the first line reads the weapon in the player's hands:
		//   if (m_pActiveItem)
		//       m_pActiveItem->ItemPostFrame();
		// It's the same in version 3248, 4554, 6153, Opposing Force and Blue Shift, except for the registers and the offsets.
		struct WeaponCall
		{
			size_t size = 0; // 0 if it isn't there.
			size_t use = 0; // Where the weapon is used for the first time.
			bool jumps = false; // The weapon's function returns straight to the function before this one.
		};

		WeaponCall FindWeaponCall(const Code* code, size_t size)
		{
			const auto number = [&](size_t at) {
				uint32_t value;
				std::memcpy(&value, code + at, sizeof(value));
				return value;
			};
			constexpr size_t SHORTEST = 18, USE = 10;
			if (size < SHORTEST)
				return {};
			// mov ecx, [esi + m_pActiveItem]; test ecx, ecx; je
			if (code[0] != 0x8B || (code[1] & 0xC0) != 0x80 || number(2) < 0x300 || number(2) >= 0x900)
				return {};
			if (code[6] != 0x85 || (code[7] & 0xC0) != 0xC0 || code[8] != 0x74)
				return {};
			// mov eax, [ecx]
			if (code[USE] != 0x8B || (code[USE + 1] & 0xC0) != 0)
				return {};
			size_t at = USE + 2;
			if (code[at] == 0x8B && (code[at + 1] & 0xC0) == 0xC0) // mov ecx, eax
				at += 2;
			if ((code[at] & 0xF8) == 0x58) // pop esi
				++at;
			// call [eax + function], or jmp
			if (at + 6 > size || code[at] != 0xFF)
				return {};
			const auto kind = code[at + 1] & 0xF8;
			if ((kind != 0x90 && kind != 0xA0) || number(at + 2) < 0xE0 || number(at + 2) > 0x140)
				return {};
			return { at + 6, USE, kind == 0xA0 };
		}

		// Whether the instruction at this address uses the weapon.
		bool IsAtWeaponCall(uintptr_t address, ReadMemory read)
		{
			constexpr size_t BEFORE = 16;
			Code code[BEFORE + 8];
			if (address < BEFORE || !read(address - BEFORE, code, sizeof(code)))
				return false;
			for (size_t i = 0; i < BEFORE; ++i) {
				const auto call = FindWeaponCall(code + i, sizeof(code) - i);
				if (call.size && i + call.use <= BEFORE && BEFORE < i + call.size)
					return true;
			}
			return false;
		}

		// Whether a function of the weapon returns to this address.
		bool IsAfterWeaponCall(uintptr_t address, ReadMemory read)
		{
			constexpr size_t BEFORE = 24;
			Code code[BEFORE];
			if (address < BEFORE || !read(address - BEFORE, code, sizeof(code)))
				return false;
			for (size_t i = 0; i < BEFORE; ++i) {
				const auto call = FindWeaponCall(code + i, BEFORE - i);
				if (call.size && !call.jumps && i + call.size == BEFORE)
					return true;
			}

			// A short function of the player can jump to the weapon's function, and then it isn't in the calls itself.
			if (code[BEFORE - 5] != 0xE8)
				return false;
			int32_t distance;
			std::memcpy(&distance, code + BEFORE - 4, sizeof(distance));
			Code function[0x90];
			if (!read(address + distance, function, sizeof(function)))
				return false;
			for (size_t i = 0; i < sizeof(function); ++i)
				if (FindWeaponCall(function + i, sizeof(function) - i).jumps)
					return true;
			return false;
		}
	}

	bool IsDeletedWeapon(const CrashInfo& crash, ReadMemory read)
	{
		using Place = CrashInfo::Place;
		if (!crash.count || (crash.kind != CrashInfo::READ && crash.kind != CrashInfo::WRITE && crash.kind != CrashInfo::EXECUTE))
			return false;
		// What used to be the weapon can be anything now. It either has no functions to call, or its function finds no owner.
		const auto& first = crash.places[0];
		if (first.owner == Place::SERVER && IsAtWeaponCall(first.address, read))
			return true;
		if (first.owner != Place::SERVER && crash.kind != CrashInfo::EXECUTE)
			return false;
		return crash.count > 1 && crash.places[1].owner == Place::SERVER && IsAfterWeaponCall(crash.places[1].address, read);
	}
}
