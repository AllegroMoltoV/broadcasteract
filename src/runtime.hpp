// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "fixed-step.hpp"
#include "tone-map.hpp"
#include <jansson.h>
#include "dock-js.hpp"
#include "session.hpp"
#include "eval-error.hpp"
#include <vector>
#include <quickjs.h>
#include <memory>
#include "physics.hpp"

#include <cmath>
#include <limits>
#include <string>
#include <chrono>
#include <algorithm>

namespace act {
struct BundleAccess {
	virtual unsigned acquire(const std::string &) = 0;
	virtual std::string query(unsigned,bool) = 0;
	virtual bool sibling(unsigned, const std::string &, unsigned &) = 0;
	virtual bool resolve(unsigned,unsigned,unsigned &) = 0;
};
class Runtime {
	JSRuntime *rt = nullptr;
	JSContext *ctx = nullptr;
	using Clock = std::chrono::steady_clock;
	Clock::time_point deadline{};
	std::chrono::milliseconds limit;
	static int interrupt(JSContext *, void *p) { return Clock::now() >= static_cast<Runtime *>(p)->deadline; }
	JSValue update = JS_UNDEFINED, render = JS_UNDEFINED, shutdown = JS_UNDEFINED;
	bool drawing = false;
	static JSValue wrongPhase(JSContext *c)
	{
		selfOf(c)->bad = true;
		return JS_ThrowTypeError(c, "Operation not allowed in this phase");
	}
	const Mask *mask = nullptr;
	Rect rect{};
	std::string id;
	unsigned w = width, h = height;
	static Runtime *selfOf(JSContext *c) { return static_cast<Runtime *>(JS_GetContextOpaque(c)); }
	static JSValue bounds(JSContext *c, JSValueConst, int, JSValueConst *)
	{
		auto s = selfOf(c);
		if (!s->mask || s->drawing)
			return wrongPhase(c);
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
		if (s->drawing)
			return wrongPhase(c);
		if (!n || !JS_IsString(a[0]))
			return JS_ThrowTypeError(c, "Invalid input");
		size_t len;
		auto name = JS_ToCStringLen(c, &len, a[0]);
		if (!name)
			return JS_EXCEPTION;
		bool audio = len && s->audioId.size() == len && !memcmp(name, s->audioId.data(), len);
		bool valid = len && s->id.size() == len && !memcmp(name, s->id.data(), len);
		JS_FreeCString(c, name);
		if (audio) {
			auto obj = JS_NewObject(c);
			JS_SetPropertyStr(c, obj, "levels", JS_NewCFunction(c, readLevels, "levels", 0));
			return obj;
		}
		if (!valid)
			return JS_ThrowTypeError(c, "Unknown input");
		auto v = JS_NewObject(c);
		JS_SetPropertyStr(c, v, "alphaAt", JS_NewCFunction(c, alphaAt, "alphaAt", 2));
		JS_SetPropertyStr(c, v, "bounds", JS_NewCFunction(c, bounds, "bounds", 0));
		return v;
	}
	static JSValue finish(JSContext *c, JSValueConst, int, JSValueConst *)
	{
		if (!selfOf(c)->mask || selfOf(c)->drawing)
			return wrongPhase(c);
		selfOf(c)->ended = true;
		return JS_UNDEFINED;
	}

	static JSValue alphaAt(JSContext *ctx, JSValueConst, int argc, JSValueConst *args)
	{
		auto self = static_cast<Runtime *>(JS_GetContextOpaque(ctx));
		if (!self->mask || self->drawing)
			return wrongPhase(ctx);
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
	std::unique_ptr<Physics> physics;
	static JSValue simulate(JSContext *c, JSValueConst, int n, JSValueConst *a)
	{
		auto s = selfOf(c);
		if (s->drawing)
			return wrongPhase(c);
		if (!s->physics)
			s->physics = std::make_unique<Physics>();
		auto v = s->physics->invoke(c, n, a, s->mask != nullptr);
		if (JS_IsException(v))
			s->apiError = Failure::Physics;
		return v;
	}
	const Snapshot *initial = nullptr;
	Snapshot *snapshot = nullptr;
	SaveState saveState = SaveState::Disabled;
	static JSValue loadState(JSContext *c, JSValueConst, int, JSValueConst *)
	{
		auto saved = selfOf(c)->initial;
		return saved && saved->length && saved->length <= saveBytes
			? JS_NewStringLen(c, saved->bytes, saved->length) : JS_NULL;
	}
	static JSValue saveStatus(JSContext *c, JSValueConst, int, JSValueConst *)
	{
		switch (selfOf(c)->saveState) {
		case SaveState::Ready: return JS_NewString(c, "ready");
		case SaveState::Pending: return JS_NewString(c, "pending");
		case SaveState::Saved: return JS_NewString(c, "saved");
		case SaveState::Error: return JS_NewString(c, "error");
		default: return JS_NewString(c, "disabled");
		}
	}
	static JSValue saveStateText(JSContext *c, JSValueConst, int n, JSValueConst *a)
	{
		auto s = selfOf(c);
		if (!s->mask || s->drawing)
			return wrongPhase(c);
		if (n != 1 || !JS_IsString(a[0]))
			return JS_ThrowTypeError(c, "Expected a string");
		if (!s->snapshot || s->saveState == SaveState::Disabled || s->saveState == SaveState::Error)
			return JS_FALSE;
		size_t size;
		auto text = JS_ToCStringLen(c, &size, a[0]);
		if (!text)
			return JS_EXCEPTION;
		bool valid = size && size <= saveBytes && !memchr(text, 0, size);
		if (valid) {
			memcpy(s->snapshot->bytes, text, size);
			s->snapshot->length = uint32_t(size);
			s->saveState = SaveState::Pending;
		}
		JS_FreeCString(c, text);
		return valid ? JS_TRUE : JS_ThrowRangeError(c, "Invalid storage text");
	}
	bool manual = false;
	std::string audioId;
	std::string packages = "[]";
	BundleAccess *bundles=nullptr;
	const ToneMap *tones = nullptr;
	const Bank *media = nullptr;
	unsigned musicLease = 0;
	uint64_t lastPlayback = 0;
	bool musicCommand(json_t *a)
	{
		auto &m = batch->music;
		auto arg = [&](int i){return json_array_get(a,i);};
		auto op = json_string_value(arg(0));
		if (!op || batch->commands() >= maxOps) return false;
		++m.commands;
		if (!strcmp(op,"stop")) {
			m.action = Music::Stop;
			musicLease = 0;
			return true;
		}
		if (!strcmp(op,"volume")) {
			double v = json_number_value(arg(1));
			if (!json_is_number(arg(1)) || !(v >= 0 && v <= 1)) return false;
			m.volume = float(v);
			return true;
		}
		if (!strcmp(op,"enable")) {
			auto ch = json_integer_value(arg(1));
			if (ch < 1 || ch > 16 || !json_is_boolean(arg(2))) return false;
			unsigned bit = 1u << (ch - 1);
			m.changes |= bit;
			if (json_is_true(arg(2))) m.parts |= bit;
			else m.parts &= ~bit;
			return true;
		}
		auto file = json_string_value(arg(1));
		if (strcmp(op,"play") || !file || !*file || !json_is_boolean(arg(2)) || !json_is_number(arg(3)) ||
		    !json_is_integer(arg(4)) || json_integer_value(arg(4)) < 0 || json_integer_value(arg(4)) > 65535 ||
		    json_array_size(arg(5)) != 16) return false;
		m.action = Music::Play;
		m.fading = 0;
		m.loop = json_is_true(arg(2));
		m.volume = float(json_number_value(arg(3)));
		if (!(json_number_value(arg(3)) >= 0 && json_number_value(arg(3)) <= 1)) return false;
		m.parts = unsigned(json_integer_value(arg(4)));
		m.changes = 65535;
		auto lookup = [&](const std::string &name, unsigned &slot) {
			auto it = std::find(names->begin(), names->end(), name);
			if (it == names->end()) return false;
			slot = unsigned(it - names->begin());
			return true;
		};
		musicLease = 0;
		if (*file == ':') {
			unsigned item;
			if (sscanf_s(file,":%u:%u",&musicLease,&item)!=2 || !bundles->resolve(musicLease,item,m.song))
				return false;
		} else if (!lookup(file,m.song)) return false;
		if (media->items[m.song].kind != Kind::Midi) return false;
		const char *standard[] = {"Soft","Bass","Lead","Pad","Grain"};
		for (unsigned i=0; i<16; ++i) {
			auto &t = m.tones[i];
			t = {};
			auto entry = json_array_get(arg(5), i);
			if (json_is_null(entry)) continue;
			auto key = json_string_value(entry);
			if (!key) return false;
			for (unsigned j=0; j<5; ++j)
				if (!strcmp(key, standard[j])) t.slot = j+1;
			if (t.slot) continue;
			auto it = tones->find(key);
			if (it == tones->end()) return false;
			auto &def = it->second;
			t = def.value;
			unsigned slot;
			if (!lookup(def.name,slot) && !bundles->sibling(musicLease,def.name,slot)) return false;
			t.slot = slot+6;
		}
		return true;
	}
	static JSValue startEffect(JSContext *c, JSValueConst th, int n, JSValueConst *a)
	{
		auto s = selfOf(c);
		double initial;
		if (n != 3 || !JS_IsBool(a[1]) || !JS_IsNumber(a[2]) || JS_ToFloat64(c,&initial,a[2]) ||
		    !(initial >= 0 && initial <= 1) || s->lastPlayback == maxPlayback) {
			s->bad = true;
			return JS_ThrowTypeError(c,"Invalid playback");
		}
		auto result = emit<Kind::Sound>(c,th,1,a);
		if (JS_IsException(result)) return result;
		auto &o = s->batch->ops[s->batch->count-1];
		o.playback = {++s->lastPlayback, unsigned(JS_ToBool(c,a[1])), float(initial)};
		return JS_NewFloat64(c,double(o.playback.id));
	}
	template<bool Part>
	static JSValue fade(JSContext *c, JSValueConst, int n, JSValueConst *a)
	{
		auto s = selfOf(c);
		if (!s->mask || s->drawing || !s->batch) return wrongPhase(c);
		double id, value, seconds;
		auto number = [&](int i, double &v) {
			return JS_IsNumber(a[i]) && !JS_ToFloat64(c,&v,a[i]) && std::isfinite(v);
		};
		if (n != 3 || !number(0,id) || id < 1 || id > (Part ? 16 : s->lastPlayback) ||
		    id != floor(id) || !number(1,value) || value < 0 || value > 1 ||
		    !number(2,seconds) || seconds < 0 || seconds > (std::numeric_limits<float>::max)() ||
		    s->batch->commands() >= maxOps) {
			s->bad = true;
			return JS_ThrowTypeError(c,"Invalid fade");
		}
		Fade change{float(value),float(seconds)};
		auto &b = *s->batch;
		if constexpr (Part) {
			const unsigned ch = unsigned(id)-1;
			++b.music.commands;
			b.music.fading |= 1u << ch;
			b.music.fades[ch] = change;
		} else {
			b.fades[b.fadeCount++] = {uint64_t(id),change};
		}
		return JS_UNDEFINED;
	}
	template<bool Bgm>
	static JSValue volume(JSContext *c, JSValueConst, int n, JSValueConst *a)
	{
		auto s = selfOf(c);
		if (!s->mask || s->drawing || !s->batch)
			return wrongPhase(c);
		double value;
		if (n != 1 || !JS_IsNumber(a[0]) || JS_ToFloat64(c, &value, a[0]) ||
		    !(value >= 0 && value <= 1) || s->batch->commands() >= maxOps) {
			s->bad = true;
			return JS_ThrowTypeError(c, "Invalid volume command");
		}
		auto &change = Bgm ? s->batch->bgm : s->batch->se;
		++change.commands;
		change.value = float(value);
		return JS_UNDEFINED;
	}
	static JSValue musicCall(JSContext *c, JSValueConst, int n, JSValueConst *a)
	{
		auto s = selfOf(c);
		if (!s->mask || s->drawing || n != 1 || !JS_IsString(a[0])) return wrongPhase(c);
		size_t len;
		auto str = JS_ToCStringLen(c,&len,a[0]);
		if (!str) return JS_EXCEPTION;
		auto data = len <= saveBytes ? json_loadb(str,len,JSON_REJECT_DUPLICATES,nullptr) : nullptr;
		JS_FreeCString(c,str);
		bool ok = data && s->musicCommand(data);
		json_decref(data);
		if (!ok) {
			s->apiError = Failure::Midi;
			return wrongPhase(c);
		}
		return JS_UNDEFINED;
	}
	bool installMusic(JSValue global)
	{
		constexpr char api[] = R"JS(((send,fade) => {
			const encode = JSON.stringify;
			return Object.freeze({
				play(file, {loop=false, volume=1, parts, tones={}}={}) {
					let mask = parts === undefined ? 65535 : 0;
					if (parts !== undefined && !Array.isArray(parts)) throw TypeError("Expected channels");
					if (parts !== undefined) for (let ch of parts) {
						if (!Number.isInteger(ch) || ch<1 || ch>16) throw RangeError("Invalid channel");
						mask |= 1 << (ch-1);
					}
					const ids = Array(16).fill(null);
					for (const [k,v] of Object.entries(tones)) {
						if (!/^(?:[1-9]|1[0-6])$/.test(k) || typeof v!=="string") throw RangeError("Invalid instrument");
						ids[k-1] = v;
					}
					send(encode(["play",file,loop,volume,mask,ids]));
				},
				enable(ch,on){send(encode(["enable",ch,on]))},
				fade,
				volume(v){send(encode(["volume",v]))},
				stop(){send(encode(["stop"]))}
			});
		}))JS";
		auto make = JS_Eval(ctx,api,sizeof(api)-1,"music.js",JS_EVAL_TYPE_GLOBAL);
		if (JS_IsException(make)) return false;
		auto native = JS_NewCFunction(ctx,musicCall,"music",1);
		JSValue args[] = {native, JS_NewCFunction(ctx,fade<true>,"fade",3)};
		auto obj = JS_Call(ctx,make,JS_UNDEFINED,2,args);
		JS_FreeValue(ctx,args[1]);
		JS_FreeValue(ctx,make);
		JS_FreeValue(ctx,native);
		return !JS_IsException(obj) && JS_SetPropertyStr(ctx,global,"music",obj)>=0;
	}
	static JSValue accessBundle(JSContext *c, JSValueConst, int n, JSValueConst *a)
	{
		auto self=selfOf(c);
		if(!self->mask || !self->bundles || n!=2 || (self->drawing && (!JS_IsBool(a[1]) || JS_ToBool(c,a[1])))) return wrongPhase(c);
		if(JS_IsString(a[0]) && JS_IsString(a[1])) {
			std::string key;
			for(int i=0;i<2;i++) {
				size_t len=0;
				auto s=JS_ToCStringLen(c,&len,a[i]);
				if(!s) return JS_EXCEPTION;
				bool valid=len<64 && !memchr(s,0,len) && !memchr(s,':',len);
				if(valid) key+=s;
				JS_FreeCString(c,s);
				if(!valid) return JS_NewInt32(c,0);
				if(!i) key+=':';
			}
			return JS_NewUint32(c,self->bundles->acquire(key));
		}
		uint32_t id=0;
		if(!JS_IsNumber(a[0]) || JS_ToUint32(c,&id,a[0])<0) return JS_ThrowTypeError(c,"Invalid lease");
		bool release = JS_ToBool(c,a[1])==1;
		if (id && release && self->musicLease == id) {
			self->musicLease = 0;
			self->batch->music.action = Music::Stop;
		}
		auto result=self->bundles->query(id,release);
		return JS_ParseJSON(c,result.data(),result.size(),"bundle");
	}
	Levels levels{};
	DockJS dock;
	static JSValue showPanel(JSContext *c, JSValueConst, int n, JSValueConst *a)
	{
		auto s = selfOf(c);
		if (!s->mask || s->drawing)
			return wrongPhase(c);
		if (n != 1 || !s->dock.show(c, a[0])) {
			s->bad = true;
			return JS_ThrowTypeError(c, "Invalid dock panel");
		}
		return JS_UNDEFINED;
	}
	static JSValue panelEvent(JSContext *c, JSValueConst, int, JSValueConst *)
	{
		auto s = selfOf(c);
		if (!s->mask || s->drawing)
			return wrongPhase(c);
		return s->dock.take(c);
	}
	Failure apiError = Failure::None;
	static JSValue readLevels(JSContext *c, JSValueConst, int, JSValueConst *)
	{
		auto s = selfOf(c);
		if (s->drawing)
			return wrongPhase(c);
		if (!s->mask) {
			s->apiError = Failure::Audio;
			return JS_ThrowTypeError(c, "Call levels() during update");
		}
		auto v = JS_NewObjectProto(c, JS_NULL);
		JS_SetPropertyStr(c, v, "available", JS_NewBool(c, s->levels.available));
		JS_SetPropertyStr(c, v, "peak", JS_NewFloat64(c, s->levels.peak));
		JS_SetPropertyStr(c, v, "rms", JS_NewFloat64(c, s->levels.rms));
		return v;
	}
	Transform matrix{}, stack[transformDepth];
	unsigned depth = 0, transforms = 0;
	enum Change { Save, Restore, Translate, Rotate, Scale };
	template <Change op> static JSValue change(JSContext *c, JSValueConst, int n, JSValueConst *a)
	{
		auto s = selfOf(c);
		auto fail = [&]() {
			s->apiError = Failure::Transform;
			s->bad = true;
			return JS_ThrowRangeError(c, "Check draw arguments, transform limit and save/restore pairs");
		};
		if (!s->drawing || ++s->transforms > transformOps || n != (op == Rotate ? 1 : op <= Restore ? 0 : 2))
			return fail();
		double v[2]{};
		for (int i = 0; i < n; ++i)
			if (!JS_IsNumber(a[i]) || JS_ToFloat64(c, &v[i], a[i]) < 0 || !std::isfinite(v[i]) ||
			    fabs(v[i]) > 65536)
				return fail();
		auto &m = s->matrix;
		const auto t = m;
		float x = float(v[0]), y = float(v[1]);
		if constexpr (op == Save) {
			if (s->depth >= transformDepth)
				return fail();
			s->stack[s->depth++] = m;
		} else if constexpr (op == Restore) {
			if (!s->depth)
				return fail();
			m = s->stack[--s->depth];
		} else if constexpr (op == Translate) {
			m.x += x * t.a + y * t.c;
			m.y += x * t.b + y * t.d;
		} else if constexpr (op == Scale) {
			m.a *= x;
			m.b *= x;
			m.c *= y;
			m.d *= y;
		} else {
			float cs = std::cos(x), sn = std::sin(x);
			m.a = t.a * cs + t.c * sn;
			m.b = t.b * cs + t.d * sn;
			m.c = t.c * cs - t.a * sn;
			m.d = t.d * cs - t.b * sn;
		}
		if (!m.valid())
			return fail();
		return JS_UNDEFINED;
	}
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
		const bool styled = K == Kind::Image && n == 6;
		if (styled)
			--n;
		if ((K == Kind::Sound ? s->drawing : !s->drawing) || !s->batch || !s->mask || s->batch->commands() >= maxOps ||
		    n != (K == Kind::Sound			   ? 1
			  : (K == Kind::Image || K == Kind::Video) ? 5
								   : 4) ||
		    !JS_IsString(a[0]))
			return fail();
		auto &o = s->batch->ops[s->batch->count++];
		o = {};
		o.kind = K;
		o.transform = s->matrix;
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
		if (K == Kind::Video) {
			if (!s->manual || s->id != o.text) {
				s->apiError = Failure::Transform;
				return fail();
			}
		} else if (K != Kind::Text && o.text[0]==':') {
			unsigned handle=0,item=0;
			if(!s->bundles || sscanf_s(o.text,":%u:%u",&handle,&item)!=2 ||
			   !s->bundles->resolve(handle,item,o.id)) return fail();
		} else if (K != Kind::Text) {
			if(!len) return fail();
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
		if (styled) {
			if (!s->media || o.id >= s->media->count || !JS_IsObject(a[5]) || JS_IsArray(a[5]))
				return fail();
			auto asset = s->media->items[o.id];
			auto &style = o.style;
			style = {0, 0, asset.w, asset.h, 0xffffff, 0, 1};
			auto read = [&](const char *key, auto parse) {
				auto value = JS_GetPropertyStr(c, a[5], key);
				bool ok = JS_IsUndefined(value) || (!JS_IsException(value) && parse(value));
				JS_FreeValue(c, value);
				return ok;
			};
			if (!read("source", [&](JSValue rect) {
				if (!JS_IsArray(rect)) return false;
				auto length = JS_GetPropertyStr(c, rect, "length");
				double d;
				bool ok = JS_IsNumber(length) && !JS_ToFloat64(c, &d, length) && d == 4;
				JS_FreeValue(c, length);
				unsigned *dest[] = {&style.x, &style.y, &style.w, &style.h};
				for (unsigned i = 0; ok && i < 4; ++i) {
					auto e = JS_GetPropertyUint32(c, rect, i);
					ok = JS_IsNumber(e) && !JS_ToFloat64(c, &d, e) && d >= 0 &&
					     d <= maxDimension && d == floor(d);
					JS_FreeValue(c, e);
					if (ok) *dest[i] = unsigned(d);
				}
				return ok;
			}) || !read("grayscale", [&](JSValue value) {
				if (!JS_IsBool(value)) return false;
				style.grayscale = JS_ToBool(c, value);
				return true;
			}) || !read("tint", [&](JSValue value) {
				if (!JS_IsString(value)) return false;
				size_t size;
				auto p = JS_ToCStringLen(c, &size, value);
				if (!p) return false;
				bool ok = size == 7 && *p == '#' && strspn(p+1, "0123456789abcdefABCDEF") == 6;
				if (ok) style.tint = unsigned(strtoul(p+1, nullptr, 16));
				JS_FreeCString(c, p);
				return ok;
			}) || !read("opacity", [&](JSValue value) {
				double d;
				if (!JS_IsNumber(value) || JS_ToFloat64(c, &d, value) || !(d >= 0 && d <= 1))
					return false;
				style.opacity = float(d);
				return true;
			}) || asset.kind != Kind::Image || !style.valid(asset))
				return fail();
		}
		return JS_UNDEFINED;
	}
	explicit Runtime(std::chrono::milliseconds budget = std::chrono::milliseconds(100)) : limit(budget) {}
	Runtime(const Runtime &) = delete;
	Runtime &operator=(const Runtime &) = delete;
	~Runtime()
	{
		if (ctx) {
			JS_FreeValue(ctx, shutdown);
			JS_FreeValue(ctx, render);
			JS_FreeValue(ctx, update);
			JS_FreeContext(ctx);
		}
		if (rt)
			JS_FreeRuntime(rt);
	}
	Failure failure = Failure::Runtime;
	EvalError eval{};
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
			JS_SetPropertyStr(ctx, audio, "start", JS_NewCFunction(ctx, startEffect, "start", 3));
			JS_SetPropertyStr(ctx, audio, "fade", JS_NewCFunction(ctx, fade<false>, "fade", 3));
			JS_SetPropertyStr(ctx, audio, "bgmVolume", JS_NewCFunction(ctx, volume<true>, "bgmVolume", 1));
			JS_SetPropertyStr(ctx, audio, "seVolume", JS_NewCFunction(ctx, volume<false>, "seVolume", 1));
			{
				auto make =
				    JS_Eval(ctx, physicsApi, sizeof(physicsApi) - 1, "physics.js", JS_EVAL_TYPE_GLOBAL);
				auto native = JS_NewCFunction(ctx, simulate, "physics", 0);
				auto api = JS_Call(ctx, make, JS_UNDEFINED, 1, &native);
				JS_FreeValue(ctx, make);
				JS_FreeValue(ctx, native);
				if (JS_IsException(api)) {
					JS_FreeValue(ctx, global);
					JS_FreeValue(ctx, draw);
					JS_FreeValue(ctx, audio);
					return false;
				}
				JS_SetPropertyStr(ctx, global, "physics", api);
				JS_SetPropertyStr(ctx, draw, "save", JS_NewCFunction(ctx, change<Save>, "save", 0));
				JS_SetPropertyStr(ctx, draw, "restore",
						  JS_NewCFunction(ctx, change<Restore>, "restore", 0));
				JS_SetPropertyStr(ctx, draw, "translate",
						  JS_NewCFunction(ctx, change<Translate>, "translate", 2));
				JS_SetPropertyStr(ctx, draw, "rotate",
						  JS_NewCFunction(ctx, change<Rotate>, "rotate", 1));
				JS_SetPropertyStr(ctx, draw, "scale", JS_NewCFunction(ctx, change<Scale>, "scale", 2));
				JS_SetPropertyStr(ctx, draw, "video",
						  JS_NewCFunction(ctx, emit<Kind::Video>, "video", 5));
			}
			JS_SetPropertyStr(ctx, global, "draw", draw);
			JS_SetPropertyStr(ctx, global, "audio", audio);
			if (tones && !installMusic(global)) {
				JS_FreeValue(ctx,global);
				return false;
			}
			auto storage = JS_NewObject(ctx);
			JS_SetPropertyStr(ctx, storage, "load", JS_NewCFunction(ctx, loadState, "load", 0));
			JS_SetPropertyStr(ctx, storage, "save", JS_NewCFunction(ctx, saveStateText, "save", 1));
			JS_SetPropertyStr(ctx, storage, "status", JS_NewCFunction(ctx, saveStatus, "status", 0));
			JS_SetPropertyStr(ctx, global, "storage", storage);
			auto panel = JS_NewObject(ctx);
			JS_SetPropertyStr(ctx, panel, "show", JS_NewCFunction(ctx, showPanel, "show", 1));
			JS_SetPropertyStr(ctx, panel, "event", JS_NewCFunction(ctx, panelEvent, "event", 0));
			JS_SetPropertyStr(ctx, global, "dock", panel);
			auto game = JS_NewObject(ctx);
			static constexpr char wrapper[]=R"JS(
		(native => ({acquire(pkg,key) {
			if(typeof pkg!=="string" || typeof key!=="string") throw TypeError("Expected package and bundle IDs");
			const id=native(pkg,key);
			let r=id?{status:"loading"}:{status:"error",error:"unknown-or-full"};
			function poll() {
				if(r.status==="loading") r=native(id,false);
				return r;
			}
			function ref(name) {
				const i=poll().files?.indexOf(name);
				if(i===undefined || i<0) throw RangeError("Unknown asset");
				return ":"+id+":"+i;
			}
			return {
				get status(){return poll().status},
				get ready(){return poll().status==="ready"},
				get error(){return poll().error},
				get files(){return poll().files?.slice()},
				get data(){return poll().data},
				image:ref,sound:ref,music:ref,
				release(){if(id && r.status!=="released") native(id,true);r={status:"released"}}
			};
		}}))
		)JS";
			auto factory=JS_Eval(ctx,wrapper,sizeof(wrapper)-1,"assets.js",JS_EVAL_TYPE_GLOBAL);
			auto native=JS_NewCFunction(ctx,accessBundle,"access",2);
			auto assets=JS_Call(ctx,factory,JS_UNDEFINED,1,&native);
			JS_FreeValue(ctx,native);
			JS_FreeValue(ctx,factory);
			if(JS_IsException(assets)) {
				JS_FreeValue(ctx,game);
				JS_FreeValue(ctx,global);
				return false;
			}
			JS_SetPropertyStr(ctx,global,"assets",assets);
			auto content = JS_ParseJSON(ctx, packages.c_str(), packages.size(), "packages");
			if (JS_IsException(content) || JS_SetPropertyStr(ctx, game, "packages", content) < 0) {
				JS_FreeValue(ctx, game);
				JS_FreeValue(ctx, global);
				return false;
			}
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
		auto result = evaluate(ctx, script, size, eval, deadline);
		if (JS_IsException(result))
			return false;
		JS_FreeValue(ctx, result);
		global = JS_GetGlobalObject(ctx);
		auto init = JS_GetPropertyStr(ctx, global, "start");
		shutdown = JS_GetPropertyStr(ctx, global, "stop");
		update = JS_GetPropertyStr(ctx, global, "update");
		if (inputId)
			render = JS_GetPropertyStr(ctx, global, "render");
		JS_FreeValue(ctx, global);
		failure = Failure::Start;
		auto started = JS_Call(ctx, init, JS_UNDEFINED, 0, nullptr);
		JS_FreeValue(ctx, init);
		if (JS_IsException(started))
			return false;
		JS_FreeValue(ctx, started);
		if (bad || !JS_IsFunction(ctx, shutdown) || !JS_IsFunction(ctx, update) || (inputId && !JS_IsFunction(ctx, render)))
			return false;
		failure = Failure::Deadline;
		return Clock::now() < deadline;
	}
	bool step(const Mask &m, Rect r, uint32_t *probeValue = nullptr)
	{
		deadline = Clock::now() + limit;
		if (physics)
			physics->begin();
		apiError = Failure::None;
		dock.shown = false;
		dock.panel.count = 0;
		matrix = {};
		depth = transforms = 0;
		mask = &m;
		rect = r;
		auto dt = JS_NewFloat64(ctx, FixedStep::seconds);
		auto val = JS_Call(ctx, update, JS_UNDEFINED, 1, &dt);
		JS_FreeValue(ctx, dt);
		// A single update owns the time budget, command count and response.
		if (!JS_IsException(val) && !ended && !bad && !JS_IsUndefined(render) && Clock::now() < deadline) {
			JS_FreeValue(ctx, val);
			drawing = true;
			val = JS_Call(ctx, render, JS_UNDEFINED, 0, nullptr);
			drawing = false;
		}
		mask = nullptr;
		if (JS_IsException(val))
			return false;
		bool valid = !probeValue || (JS_IsNumber(val) && JS_ToUint32(ctx, probeValue, val) == 0);
		JS_FreeValue(ctx, val);
		if (depth)
			apiError = Failure::Transform;
		return !depth && !bad && valid && Clock::now() < deadline;
	}
	bool stop()
	{
		deadline = Clock::now() + limit;
		auto v = JS_Call(ctx, shutdown, JS_UNDEFINED, 0, nullptr);
		bool ok = !bad && !JS_IsException(v) && Clock::now() < deadline;
		JS_FreeValue(ctx, v);
		return ok;
	}
};
} // namespace act
