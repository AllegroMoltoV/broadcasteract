// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include "client.hpp"
#include "storage.hpp"
#include <fstream>
#include <cstdio>
using namespace act;
using Path = std::filesystem::path;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "storage-test.cpp:%d\n", __LINE__); return 1; } } while (0)
static bool complete(Client &client)
{
	Poll p;
	do {
		Sleep(1);
		p = client.poll(3000);
	} while (p == Poll::Pending);
	return p == Poll::Applied;
}
static bool start(Storage &storage, uint64_t gen, const Path &root, const Path &game, Client &c)
{
	for (int i = 0; i < 3000; ++i) {
		if (storage.begin(gen, root.u8string().c_str(), game.u8string(), c.result.gameId, c.initial, c.saveState))
			return true;
		Sleep(1);
	}
	return false;
}
static int play(Storage &storage, const wchar_t *worker, const Path &root, const Path &game, uint64_t gen, bool loaded)
{
	std::ifstream in(game, std::ios::binary);
	std::string bytes(std::istreambuf_iterator<char>(in), {});
	Client c;
	CHECK(c.start(worker));
	CHECK(c.submit(Action::Load, gen, 1, nullptr, {}, bytes) && complete(c));
	CHECK(start(storage, gen, root, game, c));
	CHECK(c.saveState == SaveState::Ready && bool(c.initial.length) == loaded);
	CHECK(c.submit(Action::Run, gen, 2) && complete(c));
	Mask mask{};
	CHECK(c.submit(Action::Update, gen, 3, &mask) && complete(c));
	CHECK(c.result.save.length == saveBytes);
	CHECK(storage.commit(gen, c.result.save) == SaveState::Pending);
	CHECK(c.submit(Action::Stop, gen, 4) && complete(c));
	return 0;
}
int wmain(int argc, wchar_t **argv)
{
	CHECK(argc == 4);
	const Path root = argv[2], game = argv[3];
	{
		Storage storage;
		CHECK(!play(storage, argv[1], root, game, 1, false));
		CHECK(!play(storage, argv[1], root, game, 2, true));
	}
	Storage storage;
	CHECK(!play(storage, argv[1], root, game, 1, true));
	Client c;
	strcpy_s(c.result.gameId, "separate-game");
	CHECK(start(storage, 2, root, game, c) && !c.initial.length && c.saveState == SaveState::Ready);
	strcpy_s(c.result.gameId, "example");
	CHECK(start(storage, 3, root, Path(argv[1]), c) && !c.initial.length && c.saveState == SaveState::Ready);
	CHECK(start(storage, 4, root, game, c) && c.initial.length == saveBytes && c.saveState == SaveState::Ready);
	SaveFile other;
	Snapshot value{};
	CHECK(other.open(root, game, "example", value) && value.length == saveBytes);
	value.length = 1;
	value.bytes[0] = 'x';
	CHECK(other.write(value));
	CHECK(storage.commit(4, c.initial) == SaveState::Pending);
	CHECK(start(storage, 5, root, game, c) && c.initial.length == 1 && c.initial.bytes[0] == 'x');
	// Simulate an interrupted staging write, then hold a reader that denies replacement.
	for(const auto &entry:std::filesystem::directory_iterator(root)) {
		if(entry.path().extension()!=".sav") continue;
		auto tmp=entry.path();
		tmp+=L".tmp";
		std::ofstream(tmp,std::ios::binary)<<"unfinished";
		SaveFile retry;
		Snapshot intact{};
		CHECK(retry.open(root,game,"example",intact) && intact.length==1);
		Handle reader;
		reader.h=CreateFileW(entry.path().c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
		CHECK(reader.h!=INVALID_HANDLE_VALUE);
		value.bytes[0]='y';
		CHECK(!retry.write(value));
		CHECK(retry.open(root,game,"example",intact) && intact.length==1 && intact.bytes[0]=='x');
	}
	const auto path = std::filesystem::directory_iterator(root);
	for (const auto &entry : path)
		if (entry.path().extension() == ".sav")
			std::ofstream(entry.path(), std::ios::binary) << "partial";
	CHECK(start(storage, 6, root, game, c) && c.saveState == SaveState::Error);
	CHECK(storage.commit(6, value) == SaveState::Error);
	return 0;
}
