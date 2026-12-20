// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mask.hpp"
#include <cstring>
namespace act {
// Provisional bounds for the manifest and script stage.
constexpr unsigned packageCapacity = 1024 * 1024, inputCapacity = 128, maxDimension = 8192;
enum class Action : uint32_t { Load, Run, Start, Update, Stop };
// Provisional budgets for the media integration tests.
constexpr unsigned maxAssets = 32, mediaBytes = 8 * 1024 * 1024, maxOps = 64, maxVoices = 8;
enum class Kind : uint32_t { Image, Text, Sound, Video };
struct Asset {
	Kind kind;
	uint32_t offset, size, w, h; // PCM uses sample rate and channel count.
};
struct Bank {
	uint32_t count, used;
	Asset items[maxAssets];
	uint8_t data[mediaBytes];
	bool valid() const
	{
		if (count > maxAssets || used > mediaBytes)
			return false;
		unsigned cursor = 0;
		for (unsigned i = 0; i < count; ++i) {
			auto a = items[i];
			if (a.offset != cursor || !a.size || a.size > used - cursor || !a.w || !a.h)
				return false;
			if (a.kind == Kind::Image) {
				if (a.w > maxDimension || a.h > maxDimension || a.size != 4ull * a.w * a.h)
					return false;
			} else if (a.kind == Kind::Sound) {
				if (a.w < 8000 || a.w > 192000 || a.h > 2 || a.size % (2 * a.h) ||
				    a.size > packageCapacity)
					return false;
			} else
				return false;
			cursor += a.size;
		}
		return cursor == used;
	}
};
struct Transform {
	float a = 1, b = 0, c = 0, d = 1, x = 0, y = 0;
	bool valid() const
	{
		for (float v : {a, b, c, d})
			if (!(v >= -256 && v <= 256))
				return false;
		return x >= -65536 && x <= 65536 && y >= -65536 && y <= 65536;
	}
};
struct Levels {
	float rms, peak;
	uint32_t available;
};
struct Op {
	Transform transform;
	Kind kind;
	unsigned id;
	Rect r;
	char text[128];
};
struct Batch {
	unsigned count;
	Op ops[maxOps];
	bool valid(const Bank *b) const
	{
		if (count > maxOps)
			return false;
		unsigned voices = 0;
		for (unsigned i = 0; i < count; ++i) {
			auto &o = ops[i];
			auto r = o.r;
			if (!o.transform.valid())
				return false;
			if (o.kind != Kind::Video && o.kind != Kind::Text &&
			    (!b || o.id >= b->count || b->items[o.id].kind != o.kind))
				return false;
			if (o.kind == Kind::Sound) {
				if (++voices > maxVoices)
					return false;
				continue;
			}
			if (!(r.x >= -65536 && r.x <= 65536 && r.y >= -65536 && r.y <= 65536 && r.w > 0 &&
			      r.w <= maxDimension))
				return false;
			if (o.kind == Kind::Text) {
				if (r.w > 256 || !memchr(o.text, 0, sizeof o.text))
					return false;
			} else if ((o.kind != Kind::Video && o.kind != Kind::Image) ||
				   !(r.h > 0 && r.h <= maxDimension))
				return false;
		}
		return true;
	}
};
// Only the parent renders diagnostic text. Never log strings from the worker.
enum class Failure : uint32_t {
	None,
	Zip,
	Manifest,
	Png,
	Wav,
	Runtime,
	Eval,
	Start,
	Update,
	Stop,
	Deadline,
	Transform,
	Physics,
	Audio
};
enum class ImageStep : uint32_t { Bounds, Factory, Stream, Memory, Decoder, Initialize, Frame, Size, Converter, Format, Copy };
struct ImageError {
	ImageStep step;
	int32_t hr;
	const char *name() const
	{
		switch (step) {
		case ImageStep::Bounds: return "bounds";
		case ImageStep::Factory: return "factory";
		case ImageStep::Stream: return "stream";
		case ImageStep::Memory: return "memory";
		case ImageStep::Decoder: return "decoder";
		case ImageStep::Initialize: return "initialize";
		case ImageStep::Frame: return "frame";
		case ImageStep::Size: return "size";
		case ImageStep::Converter: return "converter";
		case ImageStep::Format: return "format";
		case ImageStep::Copy: return "copy";
		default: return "unknown";
		}
	}
};
enum class ErrorKind : uint32_t { Unknown, Syntax, Reference, Type, Range, Plain };
struct EvalError {
	ErrorKind kind;
	uint32_t line, column;
};
struct Reply {
	EvalError eval;
	ImageError imageError;
	Failure failure;
#ifdef ACT_PROBE
	int64_t jsTicks, sampleTicks;
#endif
	Batch batch;
	uint64_t replyGeneration, replyFrame, updates;
	uint32_t ok, w, h, ended, unsupported;
	char id[inputCapacity], audioId[inputCapacity];
	uint32_t manual;
};
struct Message {
#ifdef ACT_PROBE
	unsigned delayMs;
#endif
	// Provisional transport capacity for the standalone runtime tests.
	char script[packageCapacity];
	uint32_t length;
	uint64_t generation, frame;
	Action action;
	Mask alpha;
	Levels levels;
	Rect rect;
	Reply reply;
	Bank bank;
#ifdef ACT_TRACE
	// Single writer. Publish the frame last at receipt, before any injected delay.
	struct {
		int64_t generation, update, frame, received, begin, end, signal, signalled;
	} trace;
#endif
};
} // namespace act
