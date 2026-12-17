// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "fixed-step.hpp"
#include "session.hpp"
#include <vector>
#include <quickjs.h>
#include <cmath>
#include <string>
#include <chrono>

namespace act {
class Runtime {
	JSRuntime *rt = nullptr;
	JSContext *ctx = nullptr;
	using Clock = std::chrono::steady_clock;
	Clock::time_point deadline{};
	std::chrono::milliseconds limit;
	static int interrupt(JSContext *, void *p) { return Clock::now() >= static_cast<Runtime *>(p)->deadline; }
	JSValue update = JS_UNDEFINED;
	const Mask *mask = nullptr;
	Rect rect{};
	std::string id;
	unsigned w = width, h = height;
	static Runtime *selfOf(JSContext *c) { return static_cast<Runtime *>(JS_GetContextOpaque(c)); }
	static JSValue bounds(JSContext *c, JSValueConst, int, JSValueConst *)
	{
		auto s = selfOf(c);
		if (!s->mask)
			return JS_ThrowTypeError(c, "No frame");
		auto v = JS_NewObject(c);
		auto r = s->rect;
		JS_SetPropertyStr(c, v, "x", JS_NewFloat64(c, r.x));
		JS_SetPropertyStr(c, v, "y", JS_NewFloat64(c, r.y));
		JS_SetPropertyStr(c, v, "width", JS_NewFloat64(c, r.w));
		JS_SetPropertyStr(c, v, "height", JS_NewFloat64(c, r.h));
		return v;
	}
	static JSValue input(JSContext *c, JSValueConst, int n, JSValueConst *a)
	{
		auto s = selfOf(c);
		if (!n || !JS_IsString(a[0]) || s->id.empty())
			return JS_ThrowTypeError(c, "Invalid input");
		size_t len;
		auto name = JS_ToCStringLen(c, &len, a[0]);
		if (!name)
			return JS_EXCEPTION;
		bool valid = s->id.size() == len && !memcmp(name, s->id.data(), len);
		JS_FreeCString(c, name);
		if (!valid)
			return JS_ThrowTypeError(c, "Unknown input");
		auto v = JS_NewObject(c);
		JS_SetPropertyStr(c, v, "alphaAt", JS_NewCFunction(c, alphaAt, "alphaAt", 2));
		JS_SetPropertyStr(c, v, "bounds", JS_NewCFunction(c, bounds, "bounds", 0));
		return v;
	}
	static JSValue finish(JSContext *c, JSValueConst, int, JSValueConst *)
	{
		selfOf(c)->ended = true;
		return JS_UNDEFINED;
	}

	static JSValue alphaAt(JSContext *ctx, JSValueConst, int argc, JSValueConst *args)
	{
		auto self = static_cast<Runtime *>(JS_GetContextOpaque(ctx));
		if (!self->mask)
			return JS_ThrowTypeError(ctx, "No active video frame");
		double x, y;
		if (argc != 2 || !JS_IsNumber(args[0]) || !JS_IsNumber(args[1]) || JS_ToFloat64(ctx, &x, args[0]) < 0 ||
		    JS_ToFloat64(ctx, &y, args[1]) < 0 || !std::isfinite(x) || !std::isfinite(y))
			return JS_ThrowTypeError(ctx, "Invalid point");
		if (x < 0 || y < 0 || x >= self->w || y >= self->h)
			return JS_NewInt32(ctx, 0);
		auto alpha = self->rect.at(*self->mask, float(x), float(y));
#ifdef ACT_PROBE
		if (!self->sample.QuadPart)
			QueryPerformanceCounter(&self->sample);
#endif
		return JS_NewFloat64(ctx, alpha / 255.);
	}

public:
#ifdef ACT_PROBE
	LARGE_INTEGER sample{};
#endif
	bool ended = false;
	const std::vector<std::string> *names = nullptr;
	Batch *batch = nullptr;
	bool bad = false;
	template<Kind K> static JSValue emit(JSContext *c, JSValueConst, int n, JSValueConst *a)
	{
		auto s = selfOf(c);
		auto fail = [&]() {
			s->bad = true;
			return JS_ThrowTypeError(c, "Invalid media command");
		};
		if (!s->batch || !s->mask || s->batch->count >= maxOps ||
		    n != (K == Kind::Sound   ? 1
			  : K == Kind::Image ? 5
					     : 4) ||
		    !JS_IsString(a[0]))
			return fail();
		auto &o = s->batch->ops[s->batch->count++];
		o = {};
		o.kind = K;
		size_t len = 0;
		auto str = JS_ToCStringLen(c, &len, a[0]);
		if (!str)
			return fail();
		bool valid = len < sizeof o.text && !memchr(str, 0, len);
		if (valid)
			memcpy(o.text, str, len);
		JS_FreeCString(c, str);
		if (!valid)
			return fail();
		if (K != Kind::Text) {
			if (!s->names)
				return fail();
			auto it = std::find(s->names->begin(), s->names->end(), o.text);
			if (it == s->names->end())
				return fail();
			o.id = unsigned(it - s->names->begin());
		}
		float v[4]{};
		for (int i = 1; i < n; ++i) {
			double d;
			if (!JS_IsNumber(a[i]) || JS_ToFloat64(c, &d, a[i]) < 0 || !std::isfinite(d) || fabs(d) > 65536)
				return fail();
			v[i - 1] = float(d);
		}
		o.r = {v[0], v[1], v[2], v[3]};
		return JS_UNDEFINED;
	}
	explicit Runtime(std::chrono::milliseconds budget = std::chrono::milliseconds(100)) : limit(budget) {}
	Runtime(const Runtime &) = delete;
	Runtime &operator=(const Runtime &) = delete;
	~Runtime()
	{
		if (ctx) {
			JS_FreeValue(ctx, update);
			JS_FreeContext(ctx);
		}
		if (rt)
			JS_FreeRuntime(rt);
	}
	Failure failure = Failure::Runtime;
	bool start(const char *script, size_t size, const char *inputId = nullptr, unsigned canvasW = width,
		   unsigned canvasH = height)
	{
		if (rt)
			return false;
		rt = JS_NewRuntime();
		if (!rt)
			return false;
		// Initial test limits match the sibling worker. Tune with real packages.
		JS_SetMemoryLimit(rt, 64 * 1024 * 1024);
		JS_SetMaxStackSize(rt, 512 * 1024);
		deadline = Clock::now() + limit;
		JS_SetInterruptHandler(rt, interrupt, this);
		ctx = JS_NewContext(rt);
		if (!ctx)
			return false;
		JS_SetContextOpaque(ctx, this);
		auto global = JS_GetGlobalObject(ctx);
		w = canvasW;
		h = canvasH;
		int rc;
		if (inputId) {
			id = inputId;
			auto draw = JS_NewObject(ctx), audio = JS_NewObject(ctx);
			JS_SetPropertyStr(ctx, draw, "image", JS_NewCFunction(ctx, emit<Kind::Image>, "image", 5));
			JS_SetPropertyStr(ctx, draw, "text", JS_NewCFunction(ctx, emit<Kind::Text>, "text", 4));
			JS_SetPropertyStr(ctx, audio, "play", JS_NewCFunction(ctx, emit<Kind::Sound>, "play", 1));
			JS_SetPropertyStr(ctx, global, "draw", draw);
			JS_SetPropertyStr(ctx, global, "audio", audio);
			auto game = JS_NewObject(ctx);
			JS_DefinePropertyValueStr(ctx, game, "width", JS_NewUint32(ctx, w), JS_PROP_ENUMERABLE);
			JS_DefinePropertyValueStr(ctx, game, "height", JS_NewUint32(ctx, h), JS_PROP_ENUMERABLE);
			JS_SetPropertyStr(ctx, game, "end", JS_NewCFunction(ctx, finish, "end", 0));
			JS_SetPropertyStr(ctx, global, "game", game);
			rc = JS_SetPropertyStr(ctx, global, "input", JS_NewCFunction(ctx, input, "input", 1));
		} else
			rc = JS_SetPropertyStr(ctx, global, "alphaAt", JS_NewCFunction(ctx, alphaAt, "alphaAt", 2));
		JS_FreeValue(ctx, global);
		if (rc < 0)
			return false;
		failure = Failure::Eval;
		auto result = JS_Eval(ctx, script, size, "main.js", JS_EVAL_TYPE_GLOBAL);
		if (JS_IsException(result))
			return false;
		JS_FreeValue(ctx, result);
		global = JS_GetGlobalObject(ctx);
		auto init = JS_GetPropertyStr(ctx, global, "start");
		update = JS_GetPropertyStr(ctx, global, "update");
		JS_FreeValue(ctx, global);
		failure = Failure::Start;
		auto started = JS_Call(ctx, init, JS_UNDEFINED, 0, nullptr);
		JS_FreeValue(ctx, init);
		if (JS_IsException(started))
			return false;
		JS_FreeValue(ctx, started);
		if (!JS_IsFunction(ctx, update))
			return false;
		failure = Failure::Deadline;
		return Clock::now() < deadline;
	}
	bool step(const Mask &m, Rect r, uint32_t *probeValue = nullptr)
	{
		deadline = Clock::now() + limit;
		mask = &m;
		rect = r;
		auto dt = JS_NewFloat64(ctx, FixedStep::seconds);
		auto val = JS_Call(ctx, update, JS_UNDEFINED, 1, &dt);
		mask = nullptr;
		JS_FreeValue(ctx, dt);
		if (JS_IsException(val))
			return false;
		bool valid = !probeValue || (JS_IsNumber(val) && JS_ToUint32(ctx, probeValue, val) == 0);
		JS_FreeValue(ctx, val);
		return !bad && valid && Clock::now() < deadline;
	}
	bool stop()
	{
		deadline = Clock::now() + limit;
		auto global = JS_GetGlobalObject(ctx);
		auto fn = JS_GetPropertyStr(ctx, global, "stop");
		JS_FreeValue(ctx, global);
		auto v = JS_Call(ctx, fn, JS_UNDEFINED, 0, nullptr);
		JS_FreeValue(ctx, fn);
		bool ok = !JS_IsException(v) && Clock::now() < deadline;
		JS_FreeValue(ctx, v);
		return ok;
	}
};
} // namespace act
