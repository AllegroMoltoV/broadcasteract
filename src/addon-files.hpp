// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "session.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <filesystem>
#include <array>
#include <atomic>
#include <thread>
#include <vector>
#include <algorithm>
#pragma comment(lib, "bcrypt.lib")
namespace act
{
// One immutable file index per worker. Only the host knows filesystem paths.
class Archives
{
	using Path = std::filesystem::path;
	using Hash = std::array<unsigned char, 32>;
	struct Entry {
		Path path;
		Hash hash{};
		bool seen = false;
	};
	std::vector<Entry> files;
	std::atomic<bool> quit{false};
	std::thread reader;
	static bool hash(const std::string &s, Hash &out)
	{
		BCRYPT_ALG_HANDLE alg{};
		if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
			return false;
		auto rc = BCryptHash(alg, nullptr, 0, (PUCHAR)s.data(), ULONG(s.size()), out.data(), ULONG(out.size()));
		BCryptCloseAlgorithmProvider(alg, 0);
		return rc >= 0;
	}
	bool read(unsigned i, std::string &s)
	{
		if (i >= files.size())
			return false;
		auto &entry = files[i];
		struct File {
			HANDLE h;
			~File()
			{
				if (h != INVALID_HANDLE_VALUE)
					CloseHandle(h);
			}
		} file{CreateFileW(entry.path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
				   FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
		BY_HANDLE_FILE_INFORMATION info{};
		DWORD n = 0;
		if (file.h == INVALID_HANDLE_VALUE || GetFileType(file.h) != FILE_TYPE_DISK ||
		    !GetFileInformationByHandle(file.h, &info) ||
		    (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
		    info.nFileSizeHigh || !info.nFileSizeLow || info.nFileSizeLow >= packageCapacity)
			return false;
		s.resize(info.nFileSizeLow);
		Hash digest{};
		if (!ReadFile(file.h, s.data(), DWORD(s.size()), &n, nullptr) || n != s.size() || !hash(s, digest) ||
		    (entry.seen && digest != entry.hash))
			return false;
		bytes += n;
		entry.hash = digest;
		entry.seen = true;
		return true;
	}

      public:
	std::atomic<uint64_t> bytes{0};
	bool overflow = false;
	~Archives()
	{
		quit = true;
		if (reader.joinable())
			reader.join();
	}
	bool open(Path game, std::string &base)
	{
		files.push_back({game});
		if (!read(0, base))
			return false;
		auto folder = game.parent_path();
		if (folder.empty())
			folder = L".";
		std::error_code ec;
		for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
			auto path = it->path();
			if (_wcsicmp(path.extension().c_str(), L".bactaddon"))
				continue;
			auto pos = std::lower_bound(files.begin() + 1, files.end(), path,
						    [](const Entry &a, const Path &b) { return a.path < b; });
			files.insert(pos, Entry{path});
			if (files.size() > maxAddons + 1) {
				overflow = true;
				files.pop_back();
			}
		}
		overflow |= bool(ec);
		return true;
	}
	std::string filename(unsigned index) const
	{
		return index < files.size() ? files[index].path.filename().u8string() : "";
	}
	void serve(Message *p)
	{
		if (files.empty())
			return;
		p->archiveCount = unsigned(files.size());
		reader = std::thread([this, p] {
			while (!quit) {
				if (InterlockedCompareExchange(&p->transfer, 0, 0) != 1) {
					Sleep(2);
					continue;
				}
				std::string s;
				try {
					if (!read(p->archiveIndex, s))
						s.clear();
				} catch (...) {
					s.clear();
				}
				p->archiveSize = unsigned(s.size());
				if (!s.empty())
					memcpy(p->script, s.data(), s.size());
				InterlockedExchange(&p->transfer, 2);
			}
		});
	}
};
} // namespace act
