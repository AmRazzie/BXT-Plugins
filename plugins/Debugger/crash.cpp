#include "crash.hpp"

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define PSAPI_VERSION 2
#include <Windows.h>
#include <psapi.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>

namespace debugger
{
	namespace
	{
		using Place = CrashInfo::Place;

		struct Range
		{
			Place::Owner owner;
			uintptr_t start;
			size_t size;
			char name[64];
		};

		PVOID handler;
		LPTOP_LEVEL_EXCEPTION_FILTER previous_filter;
		std::atomic<bool> busy;
		wchar_t file_path[32768];

		// Prepared while the game runs, because after a crash as little as possible should be needed.
		Range libraries[8];
		std::atomic<size_t> library_count;
		Range unloaded[32];
		std::atomic<size_t> unloaded_count;
		char game[512], about[8192], lines[8192], commands[32] = "bxt_plugins_";
		std::deque<std::string> last_lines;
		std::atomic<bool> starting;

		CrashInfo crash;
		char report[32768], file_text[40000], mapped[1024];

		// Windows tells about every exception, also those that a program expects and handles. When the game goes on for
		// some time after one, it wasn't a crash.
		constexpr DWORD TIME_TO_CRASH = 2000;
		std::atomic<bool> written;
		std::atomic<DWORD> written_at;
		std::atomic<uintptr_t> written_for;
		uintptr_t harmless[16];
		std::atomic<size_t> harmless_count;
		std::atomic<int> times_written;
		constexpr int MOST_WRITTEN = 20;

		void Copy(char* out, size_t size, const char* text, size_t length)
		{
			length = std::min(length, size - 1);
			std::memcpy(out, text, length);
			out[length] = 0;
		}

		bool Read(uintptr_t address, void* out, size_t size)
		{
			SIZE_T read = 0;
			return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), out, size, &read) && read == size;
		}

		bool Find(const Range* ranges, size_t count, uintptr_t address, Place& place)
		{
			// The newest one first, because a library can be loaded where another one was before.
			for (size_t i = count; i-- > 0;) {
				const auto& range = ranges[i];
				if (address < range.start || address - range.start >= range.size)
					continue;
				place.owner = range.owner;
				std::memcpy(place.name, range.name, sizeof(place.name));
				place.offset = static_cast<uint32_t>(address - range.start);
				return true;
			}
			return false;
		}

		// Doesn't use the functions for modules, which wait for each other if a library was being loaded.
		Place FindPlace(uintptr_t address, bool& executable)
		{
			Place place;
			place.address = address;
			MEMORY_BASIC_INFORMATION info = {};
			const bool there = VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) && info.State == MEM_COMMIT;
			executable = there && (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));

			if (Find(libraries, library_count, address, place)) {
				executable = there;
				return place;
			}
			if (!there || info.Type != MEM_IMAGE) {
				Find(unloaded, unloaded_count, address, place);
				return place;
			}

			place.offset = static_cast<uint32_t>(address - reinterpret_cast<uintptr_t>(info.AllocationBase));
			const auto length = GetMappedFileNameA(GetCurrentProcess(), info.AllocationBase, mapped, sizeof(mapped));
			if (!length)
				return place;
			mapped[std::min<size_t>(length, sizeof(mapped) - 1)] = 0;

			place.owner = Place::OTHER_FILE;
			const char* name = std::strrchr(mapped, '\\');
			name = name ? name + 1 : mapped;
			size_t name_length = std::strlen(name);
			constexpr char FOLDER[] = "\\bxt_plugins\\";
			constexpr size_t FOLDER_LENGTH = sizeof(FOLDER) - 1;
			for (const char* at = mapped; *at; ++at) {
				if (_strnicmp(at, FOLDER, FOLDER_LENGTH))
					continue;
				const char* const plugin = at + FOLDER_LENGTH;
				if (const char* const end = std::strchr(plugin, '\\')) {
					place.owner = Place::PLUGIN;
					name = plugin;
					name_length = end - plugin;
				}
			}
			Copy(place.name, sizeof(place.name), name, name_length);
			return place;
		}

		// Whether the instruction before this address is a call, which makes it the place where a function returns to.
		bool IsAfterCall(uintptr_t address)
		{
			unsigned char code[7];
			if (address < sizeof(code) || !Read(address - sizeof(code), code, sizeof(code)))
				return false;
			if (code[2] == 0xE8)
				return true;
			for (const size_t length : { 2, 3, 4, 6, 7 })
				if (code[7 - length] == 0xFF && ((code[7 - length + 1] >> 3) & 7) == 2)
					return true;
			return false;
		}

		void FindPlaces(const CONTEXT& context)
		{
			bool executable;
			crash.count = 0;
			crash.places[crash.count++] = FindPlace(context.Eip, executable);

			// The game's code doesn't keep a chain of its calls, so this looks at everything on the stack.
			const auto end = reinterpret_cast<uintptr_t>(reinterpret_cast<const NT_TIB*>(NtCurrentTeb())->StackBase);
			constexpr uintptr_t MOST = 0x8000;
			for (uintptr_t at = context.Esp & ~uintptr_t(3); at < end && at - context.Esp < MOST; at += 4) {
				uintptr_t value;
				if (!Read(at, &value, sizeof(value)))
					break;
				if (value < 0x10000 || value == crash.places[crash.count - 1].address || !IsAfterCall(value))
					continue;
				const auto place = FindPlace(value, executable);
				if (!executable || place.owner == Place::UNKNOWN)
					continue;
				crash.places[crash.count++] = place;
				if (crash.count == CrashInfo::MOST_PLACES)
					break;
			}
		}

		bool ReadKind(const EXCEPTION_RECORD& record)
		{
			crash.code = record.ExceptionCode;
			crash.address = 0;
			switch (record.ExceptionCode) {
			case EXCEPTION_ACCESS_VIOLATION:
			case EXCEPTION_IN_PAGE_ERROR:
				crash.address = record.NumberParameters > 1 ? record.ExceptionInformation[1] : 0;
				crash.kind = record.NumberParameters && record.ExceptionInformation[0] == 1 ? CrashInfo::WRITE : CrashInfo::READ;
				if (crash.address == reinterpret_cast<uintptr_t>(record.ExceptionAddress))
					crash.kind = CrashInfo::EXECUTE;
				return true;
			case EXCEPTION_STACK_OVERFLOW:
				crash.kind = CrashInfo::STACK_OVERFLOW;
				return true;
			case EXCEPTION_INT_DIVIDE_BY_ZERO:
				crash.kind = CrashInfo::DIVISION;
				return true;
			case EXCEPTION_ILLEGAL_INSTRUCTION:
			case EXCEPTION_PRIV_INSTRUCTION:
				crash.kind = CrashInfo::BAD_INSTRUCTION;
				return true;
			case 0xE06D7363: // Visual C++.
			case 0x20474343: // GCC.
				crash.kind = CrashInfo::CPP_EXCEPTION;
				return false;
			default:
				crash.kind = CrashInfo::OTHER;
				return false;
			}
		}

		void WriteReport(const EXCEPTION_POINTERS& pointers, bool certain)
		{
			if (busy.exchange(true))
				return;
			const auto& record = *pointers.ExceptionRecord;
			const auto address = reinterpret_cast<uintptr_t>(record.ExceptionAddress);
			const bool likely = ReadKind(record);
			bool skip = !certain && (!likely || times_written >= MOST_WRITTEN);
			for (size_t i = 0; i < harmless_count && !certain; ++i)
				skip = skip || harmless[i] == address;

			if (!skip) {
				FindPlaces(*pointers.ContextRecord);
				// Windows has functions for checking memory which work by trying to use it.
				const auto& first = crash.places[0];
				skip = !certain && first.owner == Place::OTHER_FILE
					&& (!_stricmp(first.name, "kernel32.dll") || !_stricmp(first.name, "kernelbase.dll"));
			}
			if (skip) {
				busy = false;
				return;
			}

			SYSTEMTIME time;
			GetLocalTime(&time);
			snprintf(crash.time, sizeof(crash.time), "%04d-%02d-%02d %02d:%02d:%02d", time.wYear, time.wMonth, time.wDay,
				time.wHour, time.wMinute, time.wSecond);
			crash.deleted_weapon = IsDeletedWeapon(crash, Read);
			crash.starting = starting;
			crash.game = game;
			crash.about = about;
			crash.lines = lines;
			crash.commands = commands;
			const auto length = WriteCrash(crash, report, sizeof(report));

			// Older versions of Notepad need both characters at the end of a line.
			size_t text_length = 0;
			for (size_t i = 0; i < length && text_length + 2 < sizeof(file_text); ++i) {
				if (report[i] == '\n')
					file_text[text_length++] = '\r';
				file_text[text_length++] = report[i];
			}
			const auto file = CreateFileW(file_path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
			if (file != INVALID_HANDLE_VALUE) {
				DWORD done;
				WriteFile(file, file_text, static_cast<DWORD>(text_length), &done, NULL);
				CloseHandle(file);
				++times_written;
				written_for = address;
				written_at = GetTickCount();
				written = !certain;
			}
			busy = false;
		}

		LONG CALLBACK OnException(EXCEPTION_POINTERS* pointers)
		{
			WriteReport(*pointers, false);
			return EXCEPTION_CONTINUE_SEARCH;
		}

		LONG WINAPI OnUnhandled(EXCEPTION_POINTERS* pointers)
		{
			WriteReport(*pointers, true);
			return previous_filter ? previous_filter(pointers) : EXCEPTION_CONTINUE_SEARCH;
		}
	}

	void StartWatching(const std::filesystem::path& file)
	{
		const auto path = file.wstring();
		if (path.size() >= sizeof(file_path) / sizeof(file_path[0]))
			return;
		std::memcpy(file_path, path.c_str(), (path.size() + 1) * sizeof(wchar_t));
		starting = true;

		// Leaves some room for writing the report when the stack is full.
		ULONG room = 0x10000;
		SetThreadStackGuarantee(&room);
		handler = AddVectoredExceptionHandler(1, OnException);
		previous_filter = SetUnhandledExceptionFilter(OnUnhandled);
	}

	void StopWatching()
	{
		if (!handler)
			return;
		RemoveVectoredExceptionHandler(handler);
		handler = nullptr;
		// If another program has changed the filter since then, its own has to stay.
		const auto current = SetUnhandledExceptionFilter(previous_filter);
		if (current != OnUnhandled)
			SetUnhandledExceptionFilter(current);
	}

	void Alive()
	{
		starting = false;
		if (!written || GetTickCount() - written_at < TIME_TO_CRASH || busy.exchange(true))
			return;
		written = false;
		DeleteFileW(file_path);
		harmless[harmless_count % (sizeof(harmless) / sizeof(harmless[0]))] = written_for;
		if (harmless_count < sizeof(harmless) / sizeof(harmless[0]))
			++harmless_count;
		busy = false;
	}

	void SetLibrary(Place::Owner owner, const void* start, size_t size)
	{
		size_t i = 0;
		while (i < library_count && libraries[i].owner != owner)
			++i;
		if (i == sizeof(libraries) / sizeof(libraries[0]))
			return;
		libraries[i] = { owner, reinterpret_cast<uintptr_t>(start), size, "" };
		if (i == library_count)
			++library_count;
	}

	void PluginUnloads(const std::filesystem::path& library, const std::string& name)
	{
		const auto module = GetModuleHandleW(library.wstring().c_str());
		MODULEINFO info;
		if (!module || !GetModuleInformation(GetCurrentProcess(), module, &info, sizeof(info)))
			return;
		constexpr size_t MOST = sizeof(unloaded) / sizeof(unloaded[0]);
		if (unloaded_count == MOST) {
			std::memmove(unloaded, unloaded + 1, sizeof(unloaded) - sizeof(unloaded[0]));
			--unloaded_count;
		}
		Range range{ Place::UNLOADED_PLUGIN, reinterpret_cast<uintptr_t>(module), info.SizeOfImage, "" };
		Copy(range.name, sizeof(range.name), name.c_str(), name.size());
		unloaded[unloaded_count] = range;
		++unloaded_count;
	}

	void SetGame(const std::string& text)
	{
		Copy(game, sizeof(game), text.c_str(), text.size());
	}

	void SetAbout(const std::string& text)
	{
		Copy(about, sizeof(about), text.c_str(), text.size());
	}

	void SetCommands(const std::string& start)
	{
		Copy(commands, sizeof(commands), start.c_str(), start.size());
	}

	void AddConsoleLine(const std::string& line)
	{
		constexpr size_t MOST = 30, LONGEST = 250;
		last_lines.push_back(line.substr(0, LONGEST));
		if (last_lines.size() > MOST)
			last_lines.pop_front();
		size_t length = 0;
		for (const auto& text : last_lines) {
			std::memcpy(lines + length, text.c_str(), text.size());
			length += text.size();
			lines[length++] = '\n';
		}
		lines[length] = 0;
	}
}

#else

namespace debugger
{
	void StartWatching(const std::filesystem::path&) {}
	void StopWatching() {}
	void Alive() {}
	void SetLibrary(CrashInfo::Place::Owner, const void*, size_t) {}
	void PluginUnloads(const std::filesystem::path&, const std::string&) {}
	void SetGame(const std::string&) {}
	void SetAbout(const std::string&) {}
	void SetCommands(const std::string&) {}
	void AddConsoleLine(const std::string&) {}
}

#endif
