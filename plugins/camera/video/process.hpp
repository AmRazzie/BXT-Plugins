// Starting another program with pipes to it, only for Windows.
#pragma once

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include <filesystem>
#include <string>

namespace camera
{
	class Handle
	{
	public:
		Handle() = default;
		Handle(const Handle&) = delete;
		Handle& operator=(const Handle&) = delete;
		~Handle() { Close(); }

		void Close();
		HANDLE* operator&() { return &handle; }
		operator HANDLE() const { return handle; }

	private:
		HANDLE handle = nullptr;
	};

	// The last error of Windows.
	std::string SystemError(const std::string& step);
	// One end is for the other program. Returns false if it's not possible.
	bool MakePipe(Handle& read, Handle& write, bool child_reads, DWORD size);
	bool OpenNothing(Handle& nothing);
	// The program has no window, and only gets these three handles. The arguments come after its name.
	bool StartProgram(const std::filesystem::path& program, const std::wstring& arguments, HANDLE input, HANDLE output, HANDLE errors,
		Handle& process);
	// Returns false if the pipe is closed.
	bool WriteAll(HANDLE pipe, const void* data, size_t size);
}
