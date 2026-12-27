// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cstring>

namespace act {
enum class ControlType : uint32_t { Text, Meter, Button, Slider, Checkbox };
struct ControlEvent {
	char id[48];
	double value;
};
struct Control {
	ControlType type;
	char label[192];
	ControlEvent field;

	bool interactive() const
	{
		return type == ControlType::Button || type == ControlType::Slider || type == ControlType::Checkbox;
	}
	bool valid() const
	{
		if (type > ControlType::Checkbox || !label[0] || !std::memchr(label, 0, sizeof label) ||
		    !std::memchr(field.id, 0, sizeof field.id) || (interactive() && !field.id[0]) ||
		    !(field.value >= 0 && field.value <= 1) ||
		    (type == ControlType::Checkbox && field.value != 0 && field.value != 1))
			return false;
		for (auto p = field.id; *p; ++p)
			if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
			      (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.'))
				return false;
		return true;
	}
};
struct Panel {
	static constexpr unsigned capacity = 16;
	unsigned count;
	Control items[capacity];
	bool valid() const
	{
		if (count > capacity)
			return false;
		for (unsigned i = 0; i < count; ++i) {
			if (!items[i].valid())
				return false;
			for (unsigned j = 0; j < i; ++j)
				if (items[i].field.id[0] && !std::strcmp(items[i].field.id, items[j].field.id))
					return false;
		}
		return true;
	}
	bool samePage(const Panel &b) const
	{
		if (count != b.count)
			return false;
		for (unsigned i = 0; i < count; ++i) {
			auto &a = items[i];
			auto &other = b.items[i];
			if (a.type != other.type || std::strcmp(a.field.id, other.field.id) ||
			    (a.interactive() && std::strcmp(a.label, other.label)))
				return false;
		}
		return true;
	}
};
} // namespace act
