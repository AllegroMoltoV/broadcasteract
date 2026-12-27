// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <miniz.h>
#include <jansson.h>
#include "decode.hpp"
#include <vector>
#include <map>
#include <set>
#include <future>
#include <algorithm>
#include <memory>
#include <string>
namespace act
{
using Json = std::unique_ptr<json_t, decltype(&json_decref)>;
inline std::string encode(json_t *value)
{
	std::unique_ptr<char, decltype(&std::free)> text(json_dumps(value, JSON_COMPACT), std::free);
	return text ? text.get() : "";
}
struct Archive {
	mz_zip_archive z{};
	std::map<std::string, unsigned> index;
	~Archive() { mz_zip_reader_end(&z); }
	static void *allocate(void *, size_t n, size_t size)
	{
		return size && n <= packageCapacity / size ? std::malloc(n * size) : nullptr;
	}
	static void *resize(void *, void *ptr, size_t n, size_t size)
	{
		return size && n <= packageCapacity / size ? std::realloc(ptr, n * size) : nullptr;
	}
	static void destroy(void *, void *ptr) { std::free(ptr); }
	bool open(const char *data, size_t length, bool addon)
	{
		z.m_pAlloc = allocate;
		z.m_pRealloc = resize;
		z.m_pFree = destroy;
		if (!mz_zip_reader_init_mem(&z, data, length, 0))
			return false;
		auto count = mz_zip_reader_get_num_files(&z);
		if (count > maxAssets * 2 + 5)
			return false;
		unsigned expanded = 0;
		std::set<std::string> seen;
		for (unsigned i = 0; i < count; i++) {
			mz_zip_archive_file_stat st{};
			if (!mz_zip_reader_file_stat(&z, i, &st) || !st.m_is_supported || st.m_is_encrypted ||
			    st.m_uncomp_size > entryCapacity)
				return false;
			std::string path = st.m_filename;
			unsigned mode = (st.m_external_attr >> 16) & 0170000;
			if (path.size() + 1 != mz_zip_reader_get_filename(&z, i, nullptr, 0))
				return false;
			if ((path == "images/" || path == "audio/" || path == "data/") && st.m_is_directory &&
			    (!mode || mode == 0040000) && !st.m_uncomp_size)
				continue;
			if (!st.m_uncomp_size || (mode && mode != 0100000) ||
			    st.m_uncomp_size > expandedCapacity - expanded)
				return false;
			expanded += unsigned(st.m_uncomp_size);
			auto key = path;
			if (path != "manifest.json" && (addon || path != "main.js")) {
				bool image = path.rfind("images/", 0) == 0, sound = path.rfind("audio/", 0) == 0;
				if (!image && !sound && path.rfind("data/", 0) != 0)
					return false;
				auto name = path.substr(image ? 7 : sound ? 6 : 5);
				std::string ext = image ? ".png" : sound ? ".wav" : ".json";
				if (name.size() <= ext.size() || name.size() >= 128 ||
				    name.find_first_of("/\\:") != std::string::npos ||
				    name.substr(name.size() - ext.size()) != ext)
					return false;
				if (image || sound)
					key = name;
			}
			auto folded = key;
			for (auto &ch : folded)
				if (ch >= 'A' && ch <= 'Z')
					ch += 32;
			if (!seen.insert(folded).second)
				return false;
			index[key] = i;
		}
		return true;
	}
	bool extract(const std::string &key, std::string &dst, unsigned cap = entryCapacity)
	{
		auto it = index.find(key);
		mz_zip_archive_file_stat st{};
		if (it == index.end() || !mz_zip_reader_file_stat(&z, it->second, &st) || st.m_uncomp_size > cap)
			return false;
		dst.resize(size_t(st.m_uncomp_size));
		return mz_zip_reader_extract_to_mem(&z, it->second, dst.data(), dst.size(), 0) != 0;
	}
};
struct Bundle {
	unsigned file = 0;
	std::string data;
	std::vector<std::string> files;
};
struct Package {
	static constexpr unsigned catalogLimit = 256 * 1024, manifestLimit = 64 * 1024;
	bool unsupported = false, acceptAddons = false, manual = false;
	Failure failure = Failure::Zip;
	std::string code, id, audioId, gameId, catalog;
	std::vector<std::string> names;
	unsigned w = 0, h = 0, skipped = 0;
	ImageError imageError{};
	std::map<std::string, Bundle> definitions;
	std::map<std::string, std::string> records;
	Message *wire = nullptr;
	// The worker requests only an index. A single producer owns the transfer
	// slot until the validated archive has been consumed.
	bool fetch(unsigned file)
	{
		wire->archiveIndex = file;
		InterlockedExchange(&wire->transfer, 1);
		while (InterlockedCompareExchange(&wire->transfer, 0, 2) != 2)
			Sleep(1);
		return wire->archiveSize && wire->archiveSize < packageCapacity;
	}
	bool load(Message &m)
	{
		wire = &m;
		m.bank.count = m.bank.used = 0;
		if (inspect(0, m.length) != Issue::None)
			return false;
		if (acceptAddons) {
			for (unsigned i = 1; i < m.archiveCount && i <= maxAddons; i++) {
				auto problem = fetch(i) ? inspect(i, m.archiveSize) : Issue::Changed;
				m.reply.issues[i] = problem;
				if (problem != Issue::None)
					++skipped;
			}
		}
		catalog = "[" + records.at("base");
		for (auto &item : records)
			if (item.first != "base")
				catalog += "," + item.second;
		catalog += "]";
		m.reply.catalogBytes = unsigned(catalog.size());
		m.reply.decoded = m.bank.count;
		failure = Failure::None;
		return true;
	}
	template<class Storage>
	static bool decode(Archive &zip, const std::string &key, Storage &b, ImageError &error)
	{
		std::string bytes;
		if (b.count >= maxAssets || !zip.extract(key, bytes))
			return false;
		auto &a = b.items[b.count];
		a.offset = b.used;
		if (!(key.back() == 'g' ? png(bytes, a, b, error) : wav(bytes, a, b)))
			return false;
		++b.count;
		b.used += a.size;
		return b.valid();
	}
	static bool identifier(const char *text)
	{
		if (!text || !*text || strlen(text) >= 64)
			return false;
		for (auto p = text; *p; ++p)
			if (!(*p >= 'a' && *p <= 'z') && !(*p >= '0' && *p <= '9') &&
			    !(p != text && (*p == '-' || *p == '_' || *p == '.')))
				return false;
		return true;
	}

	static bool boundedDepth(json_t *v, unsigned depth = 0)
	{
		if (depth > 32)
			return false;
		for (auto i = json_object_iter(v); i; i = json_object_iter_next(v, i))
			if (!boundedDepth(json_object_iter_value(i), depth + 1))
				return false;
		for (size_t i = 0; i < json_array_size(v); ++i)
			if (!boundedDepth(json_array_get(v, i), depth + 1))
				return false;
		return true;
	}

	unsigned catalogCost = 0;
	Issue inspect(unsigned file, unsigned size)
	{
		Archive zip;
		std::string manifest;
		if (!zip.open(wire->script, size, file != 0) || !zip.extract("manifest.json", manifest, manifestLimit))
			return Issue::Invalid;
		if (!file) {
			if (!zip.extract("main.js", code) || code.find('\0') != std::string::npos)
				return Issue::Invalid;
			failure = Failure::Manifest;
		}
		Json root(json_loadb(manifest.data(), manifest.size(), JSON_REJECT_DUPLICATES, nullptr), json_decref);
		if (!root || !boundedDepth(root.get()))
			return Issue::Invalid;
		auto get = [&](const char *n) { return json_object_get(root.get(), n); };
		auto target = json_string_value(get("gameId"));
		if (get("gameId") && !identifier(target))
			return Issue::Invalid;
		std::string package = "base";
		if (file) {
			if (!target || gameId != target)
				return Issue::Target;
			if (json_integer_value(get("addonVersion")) != 2)
				return Issue::Version;
			auto key = json_string_value(get("id"));
			if (!identifier(key) || !json_string_length(get("name")) ||
			    !json_string_length(get("version")) || get("data") || get("assets") ||
			    !json_array_size(get("bundles")))
				return Issue::Invalid;
			package = key;
			if (records.count(package))
				return Issue::Duplicate;
		} else if (!base(root.get(), target))
			return Issue::Invalid;
		auto list = get("bundles");
		if (list && !json_is_array(list))
			return Issue::Invalid;
		std::set<std::string> assigned;
		std::map<std::string, Bundle> added;
		for (size_t i = 0; i < json_array_size(list); ++i) {
			auto item = json_array_get(list, i);
			auto key = json_string_value(json_object_get(item, "id"));
			auto meta = json_object_get(item, "metadata");
			auto assets = json_object_get(item, "assets");
			auto data = json_object_get(item, "data");
			if (!identifier(key) || (meta && !json_is_object(meta)) || !json_is_array(assets))
				return Issue::Invalid;
			Bundle def;
			def.file = file;
			if (data) {
				if (!json_is_string(data))
					return Issue::Invalid;
				def.data = json_string_value(data);
				if (def.data.rfind("data/", 0) != 0 || !zip.index.count(def.data) ||
				    !assigned.insert(def.data).second)
					return Issue::Invalid;
			}
			for (size_t j = 0; j < json_array_size(assets); j++) {
				auto name = json_string_value(json_array_get(assets, j));
				if (!name || strchr(name, '/') || !strcmp(name, "main.js") ||
				    !strcmp(name, "manifest.json") || !zip.index.count(name) ||
				    !assigned.insert(name).second)
					return Issue::Invalid;
				def.files.emplace_back(name);
			}
			if (!added.emplace(package + ":" + key, std::move(def)).second)
				return Issue::Duplicate;
			json_array_set_new(list, i, json_pack("{s:s,s:O?}", "id", key, "metadata", meta));
		}
		Json summary(json_pack("{s:s,s:O,s:O,s:O?,s:O?,s:O?}", "id", package.c_str(), "name", get("name"),
				       "version", get("version"), "gameId", get("gameId"), "addonVersion",
				       get("addonVersion"), "bundles", list),
			     json_decref);
		if (!summary)
			return Issue::Invalid;
		if (!list)
			json_object_set_new(summary.get(), "bundles", json_array());
		auto record = encode(summary.get());
		if (record.empty() || manifest.size() > catalogLimit - catalogCost)
			return Issue::Limit;
		for (auto &item : zip.index) {
			auto &name = item.first;
			if (name == "manifest.json" || name == "main.js" || assigned.count(name))
				continue;
			if (file || name.find('/') != std::string::npos)
				return Issue::Invalid;
			failure = name.back() == 'g' ? Failure::Png : Failure::Wav;
			if (!decode(zip, name, wire->bank, imageError))
				return Issue::Invalid;
			names.push_back(name);
		}
		catalogCost += unsigned(manifest.size());
		definitions.merge(added);
		records.emplace(package, std::move(record));
		return Issue::None;
	}
	bool base(json_t *root, const char *target)
	{
		auto get = [&](const char *name) { return json_object_get(root, name); };
		if (target)
			gameId = target;
		acceptAddons = get("addonVersion") != nullptr;
		if (acceptAddons && (!target || json_integer_value(get("addonVersion")) != 2))
			return false;
		if (!json_is_integer(get("apiVersion")))
			return false;
		unsupported = json_integer_value(get("apiVersion")) != 3;
		if (unsupported)
			return false;
		for (auto name : {"name", "version", "author"})
			if (!json_is_string(get(name)) || !json_string_length(get(name)))
				return false;
		auto x = json_integer_value(get("width")), y = json_integer_value(get("height"));
		if (x <= 0 || y <= 0 || x > maxDimension || y > maxDimension)
			return false;
		w = unsigned(x);
		h = unsigned(y);
		auto inputs = get("inputs");
		if (!inputs)
			return true;
		if (!json_is_object(inputs) || json_object_size(inputs) > 2u)
			return false;
		for (auto it = json_object_iter(inputs); it; it = json_object_iter_next(inputs, it)) {
			std::string key = json_object_iter_key(it);
			if (key.empty() || key.size() >= inputCapacity)
				return false;
			auto v = json_object_iter_value(it);
			auto type = json_string_value(json_object_get(v, "type"));
			if (!type)
				return false;
			auto display = json_object_get(v, "display");
			if (std::string(type) == "video" && id.empty()) {
				id = key;
				if (display) {
					if (!json_is_string(display) ||
					    std::string(json_string_value(display)) != "manual")
						return false;
					manual = true;
				}
			} else if (std::string(type) == "audio" && audioId.empty() && !display)
				audioId = key;
			else
				return false;
		}
		return true;
	}
};
} // namespace act
