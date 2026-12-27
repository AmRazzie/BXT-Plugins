#ifdef _WIN32

#include "process.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace camera
{
	void Handle::Close()
	{
		if (handle && handle != INVALID_HANDLE_VALUE)
			CloseHandle(handle);
		handle = nullptr;
	}

	std::string SystemError(const std::string& step)
	{
		return "Windows error " + std::to_string(GetLastError()) + " at " + step;
	}

	bool MakePipe(Handle& read, Handle& write, bool child_reads, DWORD size)
	{
		SECURITY_ATTRIBUTES inherit = { sizeof(inherit), nullptr, TRUE };
		return CreatePipe(&read, &write, &inherit, size) && SetHandleInformation(child_reads ? write : read, HANDLE_FLAG_INHERIT, 0);
	}

	bool OpenNothing(Handle& nothing)
	{
		SECURITY_ATTRIBUTES inherit = { sizeof(inherit), nullptr, TRUE };
		*&nothing = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
		return nothing != INVALID_HANDLE_VALUE;
	}

	bool StartProgram(const std::filesystem::path& program, const std::wstring& arguments, HANDLE input, HANDLE output, HANDLE errors,
		Handle& process)
	{
		auto command = L"\"" + program.wstring() + L"\" " + arguments;
		// Only these handles, and not what the game has open. The same one can't be in the list twice.
		std::vector<HANDLE> handles;
		for (const auto handle : { input, output, errors })
			if (std::find(handles.begin(), handles.end(), handle) == handles.end())
				handles.push_back(handle);
		SIZE_T size = 0;
		InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
		std::vector<uint8_t> memory(size);
		STARTUPINFOEXW startup = {};
		startup.StartupInfo.cb = sizeof(startup);
		startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
		startup.StartupInfo.hStdInput = input;
		startup.StartupInfo.hStdOutput = output;
		startup.StartupInfo.hStdError = errors;
		startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
		if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size))
			return false;
		PROCESS_INFORMATION information = {};
		const bool started = UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
				handles.data(), handles.size() * sizeof(HANDLE), nullptr, nullptr)
			&& CreateProcessW(program.c_str(), &command[0], nullptr, nullptr, TRUE,
				CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &startup.StartupInfo, &information);
		const auto error = GetLastError();
		DeleteProcThreadAttributeList(startup.lpAttributeList);
		if (started) {
			CloseHandle(information.hThread);
			process.Close();
			*&process = information.hProcess;
		}
		SetLastError(error);
		return started;
	}

	bool WriteAll(HANDLE pipe, const void* data, size_t size)
	{
		auto from = static_cast<const uint8_t*>(data);
		while (size > 0) {
			DWORD written = 0;
			if (!WriteFile(pipe, from, static_cast<DWORD>(std::min<size_t>(size, 1024 * 1024)), &written, nullptr))
				return false;
			from += written;
			size -= written;
		}
		return true;
	}
}

#endif
