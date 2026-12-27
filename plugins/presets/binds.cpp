#include "binds.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <set>
#include <vector>

#include <hlsdk.hpp>
#include "HLSDK/public/keydefs.h"

namespace presets
{
	namespace
	{
		constexpr int KEYS = 256;
		constexpr size_t CODE_SIZE = 256;

		const struct { int key; const char* name; } NAMES[] = {
			{ K_TAB, "TAB" }, { K_ENTER, "ENTER" }, { K_ESCAPE, "ESCAPE" }, { K_SPACE, "SPACE" },
			{ K_BACKSPACE, "BACKSPACE" }, { K_UPARROW, "UPARROW" }, { K_DOWNARROW, "DOWNARROW" },
			{ K_LEFTARROW, "LEFTARROW" }, { K_RIGHTARROW, "RIGHTARROW" }, { K_ALT, "ALT" }, { K_CTRL, "CTRL" },
			{ K_SHIFT, "SHIFT" }, { K_INS, "INS" }, { K_DEL, "DEL" }, { K_PGDN, "PGDN" }, { K_PGUP, "PGUP" },
			{ K_HOME, "HOME" }, { K_END, "END" }, { K_KP_HOME, "KP_HOME" }, { K_KP_UPARROW, "KP_UPARROW" },
			{ K_KP_PGUP, "KP_PGUP" }, { K_KP_LEFTARROW, "KP_LEFTARROW" }, { K_KP_5, "KP_5" },
			{ K_KP_RIGHTARROW, "KP_RIGHTARROW" }, { K_KP_END, "KP_END" }, { K_KP_DOWNARROW, "KP_DOWNARROW" },
			{ K_KP_PGDN, "KP_PGDN" }, { K_KP_ENTER, "KP_ENTER" }, { K_KP_INS, "KP_INS" }, { K_KP_DEL, "KP_DEL" },
			{ K_KP_SLASH, "KP_SLASH" }, { K_KP_MINUS, "KP_MINUS" }, { K_KP_PLUS, "KP_PLUS" },
			{ K_KP_MUL, "KP_MUL" }, { K_CAPSLOCK, "CAPSLOCK" }, { K_MWHEELDOWN, "MWHEELDOWN" },
			{ K_MWHEELUP, "MWHEELUP" }, { K_PAUSE, "PAUSE" }, { ';', "SEMICOLON" },
		};

		// The names that have a number at the end.
		const struct { int first, count; const char* name; } NUMBERED[] = {
			{ K_F1, 12, "F" }, { K_MOUSE1, 5, "MOUSE" }, { K_JOY1, 4, "JOY" }, { K_AUX1, 32, "AUX" },
		};

		// Copies a string that may not be one.
		bool ReadString(Memory& memory, const char* address, std::string& out)
		{
			out.clear();
			for (char letter; out.size() < 1024 && memory.Read(address + out.size(), &letter, 1);) {
				if (!letter)
					return true;
				if (static_cast<unsigned char>(letter) < ' ')
					return false;
				out += letter;
			}
			return false;
		}

		// The engine leaves out the + of the binds that it compares, but not the one of the command that it looks for.
		std::string WithoutPlus(const std::string& command)
		{
			return command.substr(command[0] == '+');
		}

		bool ReadArray(Memory& memory, uintptr_t address, LookupBinding lookup, Values& binds)
		{
			std::array<const char*, KEYS> pointers;
			if (!memory.Read(reinterpret_cast<const void*>(address), pointers.data(), sizeof(pointers)))
				return false;
			std::array<std::string, KEYS> commands;
			for (int key = 0; key < KEYS; ++key)
				if (pointers[key] && !ReadString(memory, pointers[key], commands[key]))
					return false;

			int confirmed = 0;
			binds.clear();
			for (int key = 0; key < KEYS; ++key) {
				if (commands[key].empty())
					continue;
				// It's the first key with a command that starts like this one, so it can be another key.
				const auto command = WithoutPlus(commands[key]);
				if (command.empty())
					continue;
				const auto answer = lookup(command.c_str());
				if (!answer)
					return false;
				const int number = KeyNumber(answer);
				if (number >= 0) {
					if (!SameName(WithoutPlus(commands[number]).substr(0, command.size()), command))
						return false;
					++confirmed;
				}
				const auto name = KeyName(key);
				if (!name.empty())
					binds[name] = commands[key];
			}
			return confirmed > 0;
		}

		uint32_t Number(const unsigned char* bytes)
		{
			uint32_t number;
			std::memcpy(&number, bytes, sizeof(number));
			return number;
		}
	}

	std::string KeyName(int key)
	{
		for (const auto& name : NAMES)
			if (name.key == key)
				return name.name;
		for (const auto& name : NUMBERED)
			if (key >= name.first && key < name.first + name.count)
				return name.name + std::to_string(key - name.first + 1);
		return key > ' ' && key < K_BACKSPACE && key != '"' ? std::string(1, static_cast<char>(key)) : "";
	}

	int KeyNumber(const std::string& name)
	{
		if (name.size() == 1)
			return static_cast<unsigned char>(name[0]);
		for (int key = 0; key < KEYS; ++key)
			if (SameName(KeyName(key), name) && !name.empty())
				return key;
		return -1;
	}

	bool ReadBinds(Memory& memory, LookupBinding lookup, Values& binds)
	{
		if (!lookup)
			return false;
		std::vector<uintptr_t> functions = { reinterpret_cast<uintptr_t>(lookup) };
		std::set<uintptr_t> tried;
		// The functions that it calls or jumps to come after it.
		for (size_t i = 0; i < functions.size() && i < 32; ++i) {
			unsigned char code[CODE_SIZE];
			size_t size = sizeof(code);
			while (size > 4 && !memory.Read(reinterpret_cast<const void*>(functions[i]), code, size))
				size /= 2;
			if (size <= 4)
				continue;
			for (size_t at = 0; at + 4 <= size; ++at) {
				const uintptr_t number = Number(code + at);
				// The loop can also have the end of the array.
				for (const auto address : { number, number - KEYS * sizeof(char*) })
					if (address % sizeof(char*) == 0 && tried.insert(address).second
						&& ReadArray(memory, address, lookup, binds))
						return true;
				if (i == 0 && at > 0 && (code[at - 1] == 0xE8 || code[at - 1] == 0xE9))
					functions.push_back(functions[i] + at + 4 + number);
			}
		}
		binds.clear();
		return false;
	}
}
