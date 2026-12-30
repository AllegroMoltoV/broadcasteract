// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mask.hpp"
#include "dock-wire.hpp"
#include <cstring>
#include <memory>
#include <new>
namespace act {
// Bound archive transport, expansion and decoded media independently.
constexpr unsigned MiB = 1024 * 1024;
constexpr unsigned packageCapacity = 8 * MiB, entryCapacity = 2 * MiB, expandedCapacity = 16 * MiB;
constexpr unsigned pcmCapacity = MiB, inputCapacity = 128, maxDimension = 8192;
constexpr unsigned transformDepth = 64, transformOps = 256;
enum class Action : uint32_t { Load, Run, Start, Update, Stop };
constexpr unsigned maxAssets = 64, mediaBytes = 32 * MiB, maxOps = 128, maxVoices = 8;
} // namespace act
#include "score.hpp"
namespace act {
enum class Kind : uint32_t { Image, Text, Sound, Video, Midi };
struct Asset {
	Kind kind;
	uint32_t offset, size, w, h; // PCM uses sample rate and channel count.
	uint32_t retained;
};
struct BankHeader {
	uint32_t count, used;
	Asset items[maxAssets];
	unsigned cost() const
	{
		unsigned result = used;
		for (unsigned i = 0; i < count; ++i)
			result += items[i].retained;
		return result;
	}
	bool valid() const
	{
		if (count > maxAssets || used > mediaBytes)
			return false;
		unsigned cursor = 0;
		for (unsigned i = 0; i < count; ++i) {
			auto a = items[i];
			if (a.offset != cursor || !a.size || a.size > used - cursor || !a.w || !a.h)
				return false;
			if (a.retained && (a.retained != a.size || (a.kind != Kind::Midi && a.kind != Kind::Sound)))
				return false;
			if (a.kind == Kind::Midi) {
				if (a.retained != a.size || a.size > entryCapacity || a.size % sizeof(MidiEvent))
					return false;
			} else if (a.kind == Kind::Image) {
				if (a.w > maxDimension || a.h > maxDimension || a.size != 4ull * a.w * a.h)
					return false;
			} else if (a.kind == Kind::Sound) {
				if (a.w < 8000 || a.w > 192000 || a.h > 2 || a.size % (2 * a.h) ||
				    a.size > pcmCapacity)
					return false;
			} else
				return false;
			cursor += a.size;
		}
		return cursor == used && cost() <= mediaBytes;
	}
};
// Shared memory contains only offsets and bytes, never process-local pointers.
struct Bank : BankHeader {
	uint8_t data[mediaBytes];
	uint8_t *destination(unsigned) { return data + used; }
};

// Validate a private snapshot before using any offsets or allocating its payload.
// Keep the exact size while it is unchanged, and drop old storage on a decrease.
struct LocalBank : BankHeader {
	LocalBank() : BankHeader{} {}
	std::unique_ptr<uint8_t[]> data;
	bool copyFrom(const Bank &source)
	{
		const BankHeader header = source;
		if (!header.valid())
			return false;
		if (used != header.used) {
			data.reset();
			used = count = 0;
			if (header.used) {
				data.reset(new (std::nothrow) uint8_t[header.used]);
				if (!data)
					return false;
			}
		}
		if (header.used)
			memcpy(data.get(), source.data, header.used);
		for (unsigned i = 0; i < header.count; ++i) {
			auto a = header.items[i];
			if (a.kind == Kind::Midi && !validScore(data.get() + a.offset, a.size))
				return false;
		}
		static_cast<BankHeader &>(*this) = header;
		return true;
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
struct ImageStyle {
	unsigned x, y, w, h, tint, grayscale;
	float opacity;
	bool valid(const Asset &a) const
	{
		return w && h && w <= a.w && h <= a.h && x <= a.w - w && y <= a.h - h &&
		       tint <= 0xffffff && grayscale <= 1 && opacity >= 0 && opacity <= 1;
	}
};
constexpr uint64_t maxPlayback = (uint64_t{1} << 53) - 1; // JS Number safe integer
struct Playback {
	uint64_t id;
	unsigned loop;
	float volume;
};
struct Op {
	Transform transform;
	Kind kind;
	unsigned id;
	Rect r;
	char text[128];
	ImageStyle style;
	Playback playback;
};
struct VolumeChange {
	unsigned commands;
	float value;
	bool valid() const
	{
		return commands <= maxOps && value >= 0 && value <= 1 && (commands || value == 0);
	}
};
struct Batch {
	VolumeChange bgm, se;
	Music music;
	unsigned count;
	Op ops[maxOps];
	struct EffectFade {
		uint64_t id;
		Fade fade;
	};
	unsigned fadeCount;
	EffectFade fades[maxOps];
	unsigned commands() const { return count + music.commands + bgm.commands + se.commands + fadeCount; }
	bool valid(const BankHeader *b) const
	{
		const auto &m = music;
		if (m.commands > maxOps || m.action > 2 || m.parts > 65535 || m.changes > 65535 ||
		    m.loop > 1 || !((m.volume == -1 && m.action != Music::Play) || (m.volume >= 0 && m.volume <= 1)))
			return false;
		if (m.fading > 65535 || fadeCount > maxOps) return false;
		unsigned changed = 0;
		for (unsigned i=0; i<16; ++i)
			if (m.fading & (1u<<i)) {
				if (!m.fades[i].valid() || ++changed > m.commands) return false;
			}
		for (unsigned i=0; i<fadeCount; ++i)
			if (!fades[i].id || fades[i].id > maxPlayback || !fades[i].fade.valid()) return false;
		if (m.action == Music::Play) {
			if (!m.commands || !b || m.song >= b->count || b->items[m.song].kind != Kind::Midi)
				return false;
			for (auto t : m.tones) {
				if (t.slot <= 5)
					continue;
				if (t.slot - 6 >= b->count)
					return false;
				auto a = b->items[t.slot - 6];
				if (a.kind != Kind::Sound || !a.retained || t.root > 127 ||
				    (t.end ? t.begin >= t.end || t.end > a.size / (2 * a.h) : t.begin != 0))
					return false;
			}
		}
		if (count > maxOps || !bgm.valid() || !se.valid() || commands() > maxOps)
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
			if (o.style.w && (o.kind != Kind::Image || !o.style.valid(b->items[o.id])))
				return false;
			if (o.kind == Kind::Sound) {
				const auto &p = o.playback;
				if (++voices > maxVoices || p.id > maxPlayback || p.loop > 1 ||
				    !(p.volume >= 0 && p.volume <= 1) || (!p.id && (p.loop || p.volume)))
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
	Midi,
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
// A single UTF-8 snapshot, isolated from the game and media transport budgets.
constexpr unsigned saveBytes = 16 * 1024;
struct Snapshot {
	uint32_t length;
	char bytes[saveBytes];
};
enum class SaveState : uint32_t { Disabled, Ready, Pending, Saved, Error };
// Bound directory work and the number of ZIP headers crossing the process boundary.
constexpr unsigned maxAddons = 32;
enum class Issue : uint32_t { None, Invalid, Target, Version, Duplicate, Limit, Changed };
struct Reply {
	uint32_t skippedAddons, mediaChanged, decoded, catalogBytes;
	Issue issues[maxAddons+1];
	char gameId[64];
	Snapshot save;
	EvalError eval;
	ImageError imageError;
	Failure failure;
#ifdef ACT_PROBE
	int64_t jsTicks, sampleTicks;
#endif
	Batch batch;
	Panel panel;
	uint64_t replyGeneration, replyFrame, updates;
	uint32_t ok, w, h, ended, unsupported;
	char id[inputCapacity], audioId[inputCapacity];
	uint32_t manual;
};
struct Message {
	Snapshot initial;
	SaveState saveState;
#ifdef ACT_PROBE
	unsigned delayMs;
#endif
	// Provisional transport capacity for the standalone runtime tests.
	char script[packageCapacity];
	volatile long transfer;
	uint32_t archiveCount, archiveIndex, archiveSize;
	uint32_t length;
	uint64_t generation, frame;
	Action action;
	Mask alpha;
	ControlEvent control;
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
