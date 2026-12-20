// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>
#include <userenv.h>
#include <string>
#include <vector>
#include <memory>
#include <aclapi.h>
#include <sddl.h>
#include <cstdint>
namespace act {
inline int64_t stamp()
{
	LARGE_INTEGER v;
	QueryPerformanceCounter(&v);
	return v.QuadPart;
}
inline int64_t clockHz()
{
	static const int64_t hz = [] {
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		return f.QuadPart;
	}();
	return hz;
}
inline double ms(int64_t ticks)
{
	return ticks * 1000.0 / clockHz();
}
struct Handle {
	HANDLE h = nullptr;
	~Handle()
	{
		if (h)
			CloseHandle(h);
	}
};
inline constexpr wchar_t profileName[] = L"Broadcasteract.MaskProbe";
// Bound startup contention separately from the worker's 3 s response watchdog.
inline constexpr DWORD profileWaitMs = 3000;

inline DWORD openProfileMutex(Handle &mutex)
{
	Handle token;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token.h))
		return GetLastError();
	alignas(TOKEN_USER) BYTE buffer[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]{};
	DWORD size;
	if (!GetTokenInformation(token.h, TokenUser, buffer, sizeof buffer, &size))
		return GetLastError();
	auto user = reinterpret_cast<TOKEN_USER *>(buffer)->User.Sid;
	LPWSTR text = nullptr;
	if (!ConvertSidToStringSidW(user, &text))
		return GetLastError();
	using Local = std::unique_ptr<void, decltype(&LocalFree)>;
	Local freeText(text, LocalFree);
	std::wstring name = std::wstring(L"Global\\") + profileName + L".Profile." + text;
	std::wstring acl = std::wstring(L"O:") + text + L"D:P(A;;GA;;;" + text + L")";
	SECURITY_ATTRIBUTES sec{sizeof(sec), nullptr, FALSE};
	if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(acl.c_str(), SDDL_REVISION_1,
								 &sec.lpSecurityDescriptor, nullptr))
		return GetLastError();
	Local freeDescriptor(sec.lpSecurityDescriptor, LocalFree);
	mutex.h = CreateMutexExW(&sec, name.c_str(), 0, SYNCHRONIZE | MUTEX_MODIFY_STATE | READ_CONTROL);
	if (!mutex.h)
		return GetLastError();

	// Windows ignores the supplied security descriptor when the name already exists.
	PSID owner = nullptr;
	PSECURITY_DESCRIPTOR actual = nullptr;
	auto error = GetSecurityInfo(mutex.h, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr,
				     nullptr, nullptr, &actual);
	if (error != ERROR_SUCCESS)
		return error;
	Local freeActual(actual, LocalFree);
	return owner && EqualSid(owner, user) ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
}

template<class Packet, bool testGate = false> struct Process {
	Process() = default;
	Process(const Process &) = delete;
	Process &operator=(const Process &) = delete;
	template<class Reply> bool matches(const Reply &copy) const
	{
		return pending && copy.replyFrame == pending && copy.replyGeneration == run;
	}
	bool exited() const { return WaitForSingleObject(process.h, 0) == WAIT_OBJECT_0; }
	void dispose()
	{
		if (job.h) {
			CloseHandle(job.h);
			job.h = nullptr;
		}
	}

	DWORD failure = 0;
	const char *failureAt = "none";
	bool fail(const char *operation, DWORD code = GetLastError())
	{
		failureAt = operation;
		failure = code;
		return false;
	}
	Handle map, request, response, gate, job, process;
	Packet *packet = nullptr;
	int64_t sent = 0;
	uint64_t pending = 0, run = 0;
	~Process()
	{
		if (packet)
			UnmapViewOfFile(packet);
	}
	bool start(const std::wstring &path)
	{
		SECURITY_ATTRIBUTES sec{sizeof(sec), nullptr, TRUE};
		map.h = CreateFileMappingW(INVALID_HANDLE_VALUE, &sec, PAGE_READWRITE, 0, sizeof(Packet), nullptr);
		if (!map.h)
			return fail("create-map");
		request.h = CreateEventW(&sec, FALSE, FALSE, nullptr);
		if (!request.h)
			return fail("create-request");
		response.h = CreateEventW(&sec, FALSE, FALSE, nullptr);
		if (!response.h)
			return fail("create-response");
		if constexpr (testGate) {
			gate.h = CreateEventW(&sec, FALSE, FALSE, nullptr);
			if (!gate.h)
				return fail("create-gate");
		}
		std::vector<HANDLE> list{map.h, request.h, response.h};
		if constexpr (testGate)
			list.push_back(gate.h);
		packet = static_cast<Packet *>(MapViewOfFile(map.h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Packet)));
		if (!packet)
			return fail("map");
		PSID sid = nullptr;
		{
			Handle mutex;
			auto error = openProfileMutex(mutex);
			if (error != ERROR_SUCCESS)
				return fail("profile-lock", error);
			auto wait = WaitForSingleObject(mutex.h, profileWaitMs);
			if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
				return fail("profile-lock", wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError());

			// Even after abandonment, let Windows establish the profile before deriving its SID.
			auto hr = CreateAppContainerProfile(profileName, profileName, profileName, nullptr, 0, &sid);
			if (hr == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS))
				hr = DeriveAppContainerSidFromAppContainerName(profileName, &sid);
			if (!ReleaseMutex(mutex.h)) {
				auto code = GetLastError();
				if (SUCCEEDED(hr))
					FreeSid(sid);
				return fail("profile-lock", code);
			}
			if (FAILED(hr))
				return fail("appcontainer", hr);
		}
		std::unique_ptr<void, decltype(&FreeSid)> release(sid, FreeSid);
		SECURITY_CAPABILITIES caps{};
		caps.AppContainerSid = sid;
		SIZE_T bytes = 0;
		InitializeProcThreadAttributeList(nullptr, 2, 0, &bytes);
		std::vector<BYTE> buf(bytes);
		auto attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buf.data());
		if (!InitializeProcThreadAttributeList(attrs, 2, 0, &bytes))
			return fail("attributes");
		std::unique_ptr<std::remove_pointer_t<decltype(attrs)>, decltype(&DeleteProcThreadAttributeList)>
			cleanup(attrs, DeleteProcThreadAttributeList);
		if (!UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, list.data(),
					       list.size() * sizeof(HANDLE), nullptr, nullptr) ||
		    !UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES, &caps,
					       sizeof caps, nullptr, nullptr))
			return fail("handles-or-capabilities");
		job.h = CreateJobObjectW(nullptr, nullptr);
		if (!job.h)
			return fail("create-job");
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
		limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE |
							  JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
		limits.BasicLimitInformation.ActiveProcessLimit = 1;
		if (!SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &limits, sizeof limits))
			return fail("job-limits");
		STARTUPINFOEXW si{};
		si.StartupInfo.cb = sizeof si;
		si.lpAttributeList = attrs;
		PROCESS_INFORMATION pi{};
		std::wstring cmd = L"broadcasteract-worker";
		for (auto h : list)
			cmd += L" " + std::to_wstring(reinterpret_cast<uintptr_t>(h));
		wchar_t system[MAX_PATH]{};
		auto length = GetWindowsDirectoryW(system, MAX_PATH);
		if (!length || length >= MAX_PATH)
			return fail("windows-directory", length ? ERROR_INSUFFICIENT_BUFFER : GetLastError());
		wchar_t local[32768]{};
		auto n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, 32768);
		if (!n || n >= 32768)
			return fail("localappdata", n ? ERROR_INSUFFICIENT_BUFFER : GetLastError());
		std::wstring env = L"LOCALAPPDATA=";
		env += local;
		env.push_back(0);
#ifdef ACT_ASAN_DIR
		// The AppContainer can read the installed runtime, but not necessarily a build-local copy.
		env += L"PATH=" ACT_ASAN_DIR;
		env.push_back(0);
#endif
		env += L"SystemRoot=";
		env += system;
		env.push_back(0);
		if (!CreateProcessW(path.c_str(), cmd.data(), nullptr, nullptr, TRUE,
				    EXTENDED_STARTUPINFO_PRESENT | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT |
					    CREATE_NO_WINDOW,
				    env.data(), system, &si.StartupInfo, &pi)) {
			return fail("create-process");
		}
		process.h = pi.hProcess;
		Handle thread{pi.hThread};
		bool assigned = AssignProcessToJobObject(job.h, process.h) != 0;
		if (!assigned || ResumeThread(thread.h) == DWORD(-1)) {
			fail(assigned ? "resume" : "assign-job");
			TerminateProcess(process.h, 1);
			return false;
		}
		return true;
	}
};
} // namespace act
