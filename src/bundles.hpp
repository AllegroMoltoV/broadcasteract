// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "package.hpp"
#include "runtime.hpp"
#include <atomic>
#include <deque>

namespace act
{
class Bundles final : public BundleAccess
{
	Package &pkg;
	// Each decoder discovers the exact size of its output before writing. A
	// separate buffer per file avoids moving earlier images as the set grows.
	struct Staging : BankHeader {
		std::unique_ptr<uint8_t[]> itemsData[maxAssets];
		uint8_t *destination(unsigned size)
		{
			itemsData[count].reset(new uint8_t[size]);
			return itemsData[count].get();
		}
	};
	struct Result {
		std::unique_ptr<Staging> bank;
		std::string data = "null", error;
	};
	struct Request {
		std::string key;
		std::atomic<bool> cancelled{false};
		unsigned refs = 0, first = 0, count = 0;
		std::string state = "loading", data = "null", error;
	};
	using Ref = std::shared_ptr<Request>;
	std::map<unsigned, Ref> leases;
	std::map<std::string, Ref> active;
	std::deque<Ref> queue;
	Ref working;
	std::future<Result> task;
	unsigned serial = 0;
	unsigned resident, permanent;
	Result load(const Ref &r)
	{
		Result out;
		auto &def = pkg.definitions.at(r->key);
		out.error = "changed";
		if (!pkg.fetch(def.file) || r->cancelled)
			return out;
		Archive zip;
		out.error = "invalid";
		if (!zip.open(pkg.wire->script, pkg.wire->archiveSize, def.file != 0))
			return out;
		if (!def.data.empty()) {
			std::string text;
			if (!zip.extract(def.data, text, Package::manifestLimit))
				return out;
			Json obj(json_loadb(text.data(), text.size(), JSON_REJECT_DUPLICATES, nullptr), json_decref);
			if (!json_is_object(obj.get()) || !Package::boundedDepth(obj.get()))
				return out;
			out.data = encode(obj.get());
			if (out.data.empty())
				return out;
		}
		out.bank = std::make_unique<Staging>();
		ImageError error{};
		for (auto &name : def.files) {
			if (r->cancelled || !pkg.decode(zip, name, *out.bank, error)) {
				if (name.size() > 4 && name.substr(name.size()-4) == ".mid")
					out.error = "midi";
				else if (error.step == ImageStep::Bounds && !error.hr)
					out.error = "invalid-or-limit";
				return out;
			}
		}
		out.error.clear();
		return out;
	}
	void remove(const Ref &r)
	{
		auto &b = pkg.wire->bank;
		auto n = r->count, start = r->first;
		if (!n)
			return;
		unsigned off = b.items[start].offset;
		unsigned end = start + n == b.count ? b.used : b.items[start + n].offset;
		memmove(b.data + off, b.data + end, b.used - end);
		b.used -= end - off;
		b.count -= n;
		for (unsigned i = start; i < b.count; i++) {
			b.items[i] = b.items[i + n];
			b.items[i].offset -= end - off;
		}
		pkg.names.erase(pkg.names.begin() + start, pkg.names.begin() + start + n);
		for (auto &it : active)
			if (it.second->first > start)
				it.second->first -= n;
		pkg.wire->reply.mediaChanged = 1;
	}
	void install(Request &r, Result &result)
	{
		auto &b = pkg.wire->bank;
		r.state = "error";
		if (!result.error.empty()) {
			r.error = result.error;
			return;
		}
		auto &source = *result.bank;
		if (source.cost() > mediaBytes - b.cost() || source.count > maxAssets - b.count) {
			r.error = source.cost() > mediaBytes - resident || source.count > maxAssets - permanent
				      ? "limit"
				      : "in-use";
			return;
		}
		r.first = b.count;
		r.count = source.count;
		for (unsigned i = 0; i < source.count; i++) {
			auto a = source.items[i];
			a.offset += b.used;
			memcpy(b.data + a.offset, source.itemsData[i].get(), a.size);
			b.items[b.count++] = a;
			// Dynamic names are resolved against the individual lease below.
			pkg.names.emplace_back();
		}
		b.used += source.used;
		r.data = std::move(result.data);
		r.state = "ready";
		pkg.wire->reply.mediaChanged = 1;
		pkg.wire->reply.decoded += source.count;
	}

      public:
	explicit Bundles(Package &p) : pkg(p), resident(p.wire->bank.cost()), permanent(p.wire->bank.count) {}
	unsigned acquire(const std::string &key)
	{
		if (!pkg.definitions.count(key) || leases.size() >= maxAssets || serial >= INT_MAX)
			return 0;
		auto &r = active[key];
		if (!r) {
			r = std::make_shared<Request>();
			r->key = key;
			queue.push_back(r);
		}
		++r->refs;
		leases[++serial] = r;
		return serial;
	}
	std::string query(unsigned id, bool release)
	{
		auto it = leases.find(id);
		if (it == leases.end())
			return R"({"status":"released"})";
		auto r = it->second;
		if (release) {
			leases.erase(it);
			if (!--r->refs) {
				r->cancelled = true;
				queue.erase(std::remove(queue.begin(), queue.end(), r), queue.end());
				active.erase(r->key);
				if (r->count)
					retired.push_back(r);
			}
			return "{}";
		}
		std::string files = "[";
		if (r->state == "ready") {
			for (auto &f : pkg.definitions.at(r->key).files) {
				Json name(json_string(f.c_str()), json_decref);
				std::unique_ptr<char, decltype(&std::free)> str(json_dumps(name.get(), JSON_ENCODE_ANY),
										std::free);
				if (!str)
					return "{}";
				if (files.size() > 1)
					files += ',';
				files += str.get();
			}
		}
		return "{\"status\":\"" + r->state + "\",\"error\":\"" + r->error + "\",\"data\":" + r->data +
		       ",\"files\":" + files + "]}";
	}
	bool sibling(unsigned lease, const std::string &name, unsigned &slot) override
	{
		auto it = leases.find(lease);
		if (it == leases.end()) return false;
		auto &files = pkg.definitions.at(it->second->key).files;
		auto pos = std::find(files.begin(), files.end(), name);
		return pos != files.end() && resolve(lease, unsigned(pos - files.begin()), slot);
	}
	bool resolve(unsigned lease, unsigned item, unsigned &slot)
	{
		auto it = leases.find(lease);
		if (it == leases.end() || item >= it->second->count)
			return false;
		slot = it->second->first + item;
		return true;
	}
	std::vector<Ref> retired;
	void advance()
	{
		// No command from the previous frame remains in flight. Publish the
		// smaller bank first, so the parent can retire old textures before reuse.
		if (!retired.empty()) {
			for (auto &r : retired) {
				remove(r);
				for (auto &other : retired)
					if (other->first > r->first)
						other->first -= r->count;
			}
			retired.clear();
			if (pkg.wire->reply.mediaChanged)
				return;
		}
		if (working && task.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
			auto result = task.get();
			if (!working->cancelled)
				install(*working, result);
			working.reset();
		}
		if (!working && !queue.empty()) {
			working = queue.front();
			queue.pop_front();
			task = std::async(std::launch::async, [this, r = working] {
				Result result;
				if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
					try {
						result = load(r);
					} catch (...) {
						result.error = "load";
					}
					CoUninitialize();
				} else
					result.error = "load";
				return result;
			});
		}
	}
};
} // namespace act
