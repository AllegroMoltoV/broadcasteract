// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <miniz.h>
#include <jansson.h>
#include <string>
#include <memory>
#include "decode.hpp"
#include <vector>
namespace act {
struct Package {
	bool unsupported = false;
	Failure failure = Failure::Zip;
	std::string code, id, audioId;
	bool modern = false, manual = false;
	std::vector<std::string> names;
	unsigned w = 0, h = 0;
	ImageError imageError{};
	bool load(const char *data, size_t length, Bank &b)
	{
		mz_zip_archive z{};
		if (!mz_zip_reader_init_mem(&z, data, length, 0))
			return false;
		struct Close {
			mz_zip_archive &z;
			~Close() { mz_zip_reader_end(&z); }
		} close{z};
		auto files = mz_zip_reader_get_num_files(&z);
		b.count = b.used = 0;
		unsigned total = 0;
		if (files < 2 || files > maxAssets + 4)
			return false;
		std::string manifest;
		for (unsigned i = 0; i < files; ++i) {
			mz_zip_archive_file_stat s{};
			if (!mz_zip_reader_file_stat(&z, i, &s) || !s.m_is_supported || s.m_is_encrypted ||
			    s.m_uncomp_size > packageCapacity)
				return false;
			unsigned mode = (s.m_external_attr >> 16) & 0170000;

			std::string name = s.m_filename;
			if (name.size() + 1 != mz_zip_reader_get_filename(&z, i, nullptr, 0))
				return false;
			if ((name == "images/" || name == "audio/") && s.m_is_directory && (!mode || mode == 0040000) &&
			    !s.m_uncomp_size)
				continue;
			if (!s.m_uncomp_size || (mode && mode != 0100000) ||
			    (total += unsigned(s.m_uncomp_size)) > mediaBytes)
				return false;
			auto dst = name == "manifest.json" ? &manifest : name == "main.js" ? &code : nullptr;
			if (!dst) {
				bool image = name.rfind("images/", 0) == 0;
				if (!image && name.rfind("audio/", 0) != 0)
					return false;
				auto key = name.substr(image ? 7 : 6);
				if (key.size() <= 4 || key.size() >= 128 ||
				    key.substr(key.size() - 4) != (image ? ".png" : ".wav") ||
				    key.find_first_of("/\\:") != std::string::npos || b.count >= maxAssets)
					return false;
				for (auto &old : names)
					if (!_stricmp(old.c_str(), key.c_str()))
						return false;
				std::string bytes(size_t(s.m_uncomp_size), 0);
				if (!mz_zip_reader_extract_to_mem(&z, i, bytes.data(), bytes.size(), 0))
					return false;
				failure = image ? Failure::Png : Failure::Wav;
				auto &a = b.items[b.count];
				a.offset = b.used;
				if (!(image ? png(bytes, a, b, imageError) : wav(bytes, a, b)))
					return false;
				++b.count;
				b.used += a.size;
				failure = Failure::Zip;
				names.push_back(key);
				continue;
			}
			if (!dst->empty())
				return false;
			dst->resize(size_t(s.m_uncomp_size));
			if (!mz_zip_reader_extract_to_mem(&z, i, dst->data(), dst->size(), 0) ||
			    dst->find('\0') != std::string::npos)
				return false;
		}
		if (code.empty() || manifest.empty() || !b.valid())
			return false;
		failure = Failure::Manifest;
		std::unique_ptr<json_t, decltype(&json_decref)> root(
			json_loadb(manifest.data(), manifest.size(), JSON_REJECT_DUPLICATES, nullptr), json_decref);
		auto get = [&](const char *name) {
			return json_object_get(root.get(), name);
		};
		if (!root || !json_is_integer(get("apiVersion")))
			return false;
		modern = json_integer_value(get("apiVersion")) == 2;
		unsupported = !modern && json_integer_value(get("apiVersion")) != 1;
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
		if (!json_is_object(inputs) || json_object_size(inputs) > (modern ? 2u : 1u))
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
				if (modern && display) {
					if (!json_is_string(display) ||
					    std::string(json_string_value(display)) != "manual")
						return false;
					manual = true;
				}
			} else if (modern && std::string(type) == "audio" && audioId.empty() && !display)
				audioId = key;
			else
				return false;
		}
		return true;
	}
};
} // namespace act
