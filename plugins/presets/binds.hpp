#pragma once

#include <cstddef>
#include <string>

#include "presets.hpp"

namespace presets
{
	// The name of a key in the console, or an empty string if it can't be bound.
	std::string KeyName(int key);
	// Returns -1 if there's no such key.
	int KeyNumber(const std::string& name);

	struct Memory
	{
		virtual ~Memory() = default;
		// Returns false if the memory can't be read.
		virtual bool Read(const void* address, void* out, size_t size) = 0;
	};

	// The engine only tells which key a command is on, and not all commands. The function for that uses the array with
	// the binds of all keys, so the array is found through its code, and checked with its answers.
	using LookupBinding = const char* (*)(const char* command);
	bool ReadBinds(Memory& memory, LookupBinding lookup, Values& binds);
}
