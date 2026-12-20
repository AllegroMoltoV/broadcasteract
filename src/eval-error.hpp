// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "session.hpp"
#include <quickjs.h>
#include <charconv>
#include <chrono>
#include <string_view>

namespace act {
inline void firstLocation(EvalError &out, std::string_view stack)
{
	// QuickJS-NG emits a bare filename for parse errors and a named frame for bytecode.
	auto frame = stack.substr(0, stack.find('\n'));
	constexpr std::string_view prefix = "    at ", file = "main.js:";
	if (frame.substr(0, prefix.size()) != prefix)
		return;
	frame.remove_prefix(prefix.size());
	if (!frame.empty() && frame.back() == ')') {
		auto open = frame.find(" (");
		if (open == frame.npos)
			return;
		frame.remove_prefix(open + 2);
		frame.remove_suffix(1);
	}
	if (frame.substr(0, file.size()) != file)
		return;
	auto end = frame.data() + frame.size();
	uint32_t line = 0, column = 0;
	auto l = std::from_chars(frame.data() + file.size(), end, line);
	if (l.ec != std::errc{} || !line)
		return;
	if (l.ptr != end) {
		if (*l.ptr != ':')
			return;
		auto c = std::from_chars(l.ptr + 1, end, column);
		if (c.ec != std::errc{} || c.ptr != end)
			return;
	}
	out.line = line;
	out.column = column;
}

inline JSValue evaluate(JSContext *ctx, const char *script, size_t size, EvalError &out,
			std::chrono::steady_clock::time_point deadline)
{
	// Keep these references private. Never look up properties on the thrown value.
	static constexpr char capture[] = R"js([
		Object.getOwnPropertyDescriptor(Error.prototype, "stack").get,
		Object.getOwnPropertyDescriptor(Error, "prepareStackTrace").get,
		SyntaxError.prototype, ReferenceError.prototype, TypeError.prototype, RangeError.prototype, Error.prototype
	])js";
	auto refs = JS_Eval(ctx, capture, sizeof(capture) - 1, "diagnostics.js", JS_EVAL_TYPE_GLOBAL);
	if (JS_IsException(refs))
		return refs;
	auto result = JS_Eval(ctx, script, size, "main.js", JS_EVAL_TYPE_GLOBAL);
	if (JS_IsException(result) && std::chrono::steady_clock::now() < deadline) {
		auto error = JS_GetException(ctx);
		if (JS_IsError(error) && !JS_IsUncatchableError(error)) {
			auto proto = JS_GetPrototype(ctx, error);
			uint32_t index = 2;
			for (auto kind : {ErrorKind::Syntax, ErrorKind::Reference, ErrorKind::Type, ErrorKind::Range, ErrorKind::Plain}) {
				auto builtin = JS_GetPropertyUint32(ctx, refs, index++);
				bool match = JS_IsStrictEqual(ctx, proto, builtin);
				JS_FreeValue(ctx, builtin);
				if (match) {
					out.kind = kind;
					break;
				}
			}
			JS_FreeValue(ctx, proto);
			auto read = [&](uint32_t i) {
				auto getter = JS_GetPropertyUint32(ctx, refs, i);
				auto v = JS_Call(ctx, getter, error, 0, nullptr);
				JS_FreeValue(ctx, getter);
				return v;
			};
			auto prepare = read(1);
			if (out.kind != ErrorKind::Unknown && JS_IsUndefined(prepare)) {
				auto stack = read(0);
				if (JS_IsString(stack)) {
					size_t length;
					if (auto str = JS_ToCStringLen(ctx, &length, stack)) {
						firstLocation(out, {str, length});
						JS_FreeCString(ctx, str);
					}
				}
				JS_FreeValue(ctx, stack);
			}
			JS_FreeValue(ctx, prepare);
		}
		JS_FreeValue(ctx, error);
	}
	JS_FreeValue(ctx, refs);
	return result;
}
} // namespace act
