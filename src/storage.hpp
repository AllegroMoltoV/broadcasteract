// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "session.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#pragma comment(lib, "bcrypt.lib")

namespace act {
// The host controls the namespace. A manifest cannot claim another package's
// records just by repeating its public gameId.
class SaveFile {
	using Path = std::filesystem::path;
	using Digest = std::array<unsigned char, 32>;
	Path file;
	std::string expected;
	struct File {
		HANDLE h;
		~File() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
	};
	static bool digest(const std::string &text, Digest &out)
	{
		BCRYPT_ALG_HANDLE alg = nullptr;
		if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
			return false;
		auto result = BCryptHash(alg, nullptr, 0, (PUCHAR)text.data(), ULONG(text.size()), out.data(), ULONG(out.size()));
		BCryptCloseAlgorithmProvider(alg, 0);
		return result >= 0;
	}
	bool read(std::string &out)
	{
		File f{CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
				   OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
		if (f.h == INVALID_HANDLE_VALUE)
			return GetLastError() == ERROR_FILE_NOT_FOUND;
		LARGE_INTEGER size{};
		Digest check{}, actual{};
		DWORD n = 0;
		if (!GetFileSizeEx(f.h, &size) || size.QuadPart <= LONGLONG(check.size()) ||
		    size.QuadPart > LONGLONG(saveBytes + check.size()) ||
		    !ReadFile(f.h, check.data(), DWORD(check.size()), &n, nullptr) || n != check.size())
			return false;
		out.resize(size_t(size.QuadPart) - check.size());
		return ReadFile(f.h, out.data(), DWORD(out.size()), &n, nullptr) && n == out.size() &&
		       digest(out, actual) && actual == check;
	}
public:
	bool open(const Path &root, const Path &package, const std::string &gameId, Snapshot &initial)
	{
		file.clear();
		expected.clear();
		initial = {};
		if (root.empty() || gameId.empty())
			return false;
		Digest key{};
		if (!digest(std::filesystem::canonical(package).u8string() + '\0' + gameId, key))
			return false;
		std::string stem;
		const char *digits = "0123456789abcdef";
		for (auto b : key) {
			stem += digits[b >> 4];
			stem += digits[b & 15];
		}
		std::filesystem::create_directories(root);
		file = root / (stem + ".sav");
		if (!read(expected)) {
			file.clear();
			return false;
		}
		initial.length = uint32_t(expected.size());
		memcpy(initial.bytes, expected.data(), expected.size());
		return true;
	}
	bool write(const Snapshot &next)
	{
		if (file.empty() || !next.length || next.length > saveBytes)
			return false;
		// Exclusive temporary file doubles as a cross-process writer lock.
		// Reject stale copies rather than silently overwriting a newer record.
		auto tmp = file;
		tmp += L".tmp";
		std::string text(next.bytes, next.length), current;
		Digest check{};
		if (!digest(text, check))
			return false;
		File staging{CreateFileW(tmp.c_str(), GENERIC_WRITE, FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
					 FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
		if (staging.h == INVALID_HANDLE_VALUE)
			return false;
		BY_HANDLE_FILE_INFORMATION info{};
		if (!GetFileInformationByHandle(staging.h, &info) || info.nNumberOfLinks != 1 ||
		    (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || !read(current) || current != expected)
			return false;
		DWORD n = 0;
		if (!SetEndOfFile(staging.h) ||
		    !WriteFile(staging.h, check.data(), DWORD(check.size()), &n, nullptr) || n != check.size() ||
		    !WriteFile(staging.h, text.data(), DWORD(text.size()), &n, nullptr) || n != text.size() ||
		    !FlushFileBuffers(staging.h) ||
		    !MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
			return false;
		expected.swap(text);
		return true;
	}
};

// One disk worker per active source. Never hold the queue lock during file I/O.
// A reload waits asynchronously behind the last accepted write, including after
// Stop or a scene change. Coalesce repeated writes to the latest full snapshot.
class Storage {
	std::mutex mutex;
	std::condition_variable changed;
	std::thread worker;
	bool quitting = false, opening = false, pending = false;
	uint64_t generation = 0;
	std::string root, package, id;
	SaveState state = SaveState::Disabled;
	Snapshot initial{}, next{};
	void run()
	{
		SaveFile file;
		std::unique_lock lock(mutex);
		for (;;) {
			changed.wait(lock, [&] { return pending || opening || quitting; });
			if (!pending && !opening)
				return;
			bool writing = pending;
			pending = false;
			if (writing)
				initial = next;
			lock.unlock();
			bool ok = false;
			try {
				ok = writing ? file.write(initial)
					     : file.open(std::filesystem::u8path(root), std::filesystem::u8path(package), id, initial);
			} catch (...) {
				ok = false;
			}
			lock.lock();
			if (!writing)
				opening = false;
			if (!ok) {
				pending = false;
				state = SaveState::Error;
			} else if (!pending) {
				state = writing ? SaveState::Saved : SaveState::Ready;
			}
		}
	}
public:
	bool failed() {
		std::lock_guard guard(mutex);
		return state==SaveState::Error;
	}
	~Storage()
	{
		if (worker.joinable()) {
			{
				std::lock_guard lock(mutex);
				quitting = true;
				changed.notify_one();
			}
			worker.join();
		}
	}
	bool begin(uint64_t session, const char *folder, const std::string &path, const char *gameId,
		   Snapshot &loaded, SaveState &result)
	{
		if (!*gameId) {
			result = SaveState::Disabled;
			return true;
		}
		std::lock_guard lock(mutex);
		if (opening || pending || state == SaveState::Pending)
			return false;
		if (generation != session) {
			generation = session;
			try {
				root = folder ? folder : "";
				package = path;
				id = gameId;
				if (!worker.joinable())
					worker = std::thread(&Storage::run, this);
				opening = true;
				changed.notify_one();
				return false;
			} catch (...) {
				state = SaveState::Error;
			}
		}
		result = state;
		if (state == SaveState::Ready)
			loaded = initial;
		return true;
	}
	SaveState commit(uint64_t session, const Snapshot &save)
	{
		std::lock_guard lock(mutex);
		if (generation != session || opening)
			return SaveState::Disabled;
		if (save.length && state != SaveState::Error) {
			next = save;
			state = SaveState::Pending;
			pending = true;
			changed.notify_one();
		}
		return state;
	}
};
} // namespace act
