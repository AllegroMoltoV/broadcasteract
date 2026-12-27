// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "dock-wire.hpp"
#include <quickjs.h>

namespace act {
struct DockJS {
	Panel panel{};
	ControlEvent event{};
	bool shown = false;

	template <size_t N>
	static bool string(JSContext *c, JSValueConst object, const char *key, char (&dest)[N], bool optional = false)
	{
		auto prop = JS_GetPropertyStr(c, object, key);
		size_t n = 0;
		const char *s = JS_IsString(prop) ? JS_ToCStringLen(c, &n, prop) : nullptr;
		bool ok = s && n && n < N && !std::memchr(s, 0, n);
		if (ok)
			std::memcpy(dest, s, n + 1);
		else if (optional && JS_IsUndefined(prop))
			ok = true;
		if (s)
			JS_FreeCString(c, s);
		JS_FreeValue(c, prop);
		return ok;
	}

	static bool parse(JSContext *c, JSValueConst obj, Control &row)
	{
		char type[16]{};
		if (!JS_IsObject(obj) || !string(c, obj, "type", type) || !string(c, obj, "label", row.label))
			return false;
		if (!std::strcmp(type, "button"))
			row.type = ControlType::Button;
		else if (!std::strcmp(type, "text"))
			row.type = ControlType::Text;
		else if (!std::strcmp(type, "meter"))
			row.type = ControlType::Meter;
		else if (!std::strcmp(type, "slider"))
			row.type = ControlType::Slider;
		else if (!std::strcmp(type, "checkbox"))
			row.type = ControlType::Checkbox;
		else
			return false;
		if (!string(c, obj, "id", row.field.id, !row.interactive()))
			return false;
		if (row.type == ControlType::Text || row.type == ControlType::Button)
			return true;
		auto val = JS_GetPropertyStr(c, obj, "value");
		bool ok = JS_IsNumber(val) && JS_ToFloat64(c, &row.field.value, val) == 0;
		JS_FreeValue(c, val);
		return ok;
	}

	bool show(JSContext *c, JSValueConst rows)
	{
		if (shown)
			return false;
		shown = true;
		int64_t n = 0;
		if (!JS_IsArray(rows) || JS_GetLength(c, rows, &n) < 0 || n < 0 || n > Panel::capacity)
			return false;
		panel = {};
		panel.count = static_cast<unsigned>(n);
		for (unsigned i = 0; i < panel.count; ++i) {
			auto item = JS_GetPropertyUint32(c, rows, i);
			bool ok = parse(c, item, panel.items[i]);
			JS_FreeValue(c, item);
			if (!ok)
				return false;
		}
		return panel.valid();
	}
	JSValue take(JSContext *c)
	{
		if (!event.id[0])
			return JS_NULL;
		auto obj = JS_NewObjectProto(c, JS_NULL);
		if (JS_IsException(obj))
			return obj;
		JS_SetPropertyStr(c, obj, "id", JS_NewString(c, event.id));
		JS_SetPropertyStr(c, obj, "value", JS_NewFloat64(c, event.value));
		event = {};
		return obj;
	}
};
} // namespace act
