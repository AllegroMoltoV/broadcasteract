// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

struct Source {
	const char *name;
};
Source *obs_get_source_by_uuid(const char *);
inline const char *obs_source_get_name(Source *source) { return source->name; }
inline void obs_source_release(Source *) {}
inline const char *obs_module_text(const char *key) { return key; }
enum { LOG_INFO, LOG_WARNING };
inline void blog(int, const char *) {}
inline bool obs_source_removed(Source *) { return false; }
inline bool obs_source_showing(Source *) { return true; }
