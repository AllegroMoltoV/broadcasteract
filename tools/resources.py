# SPDX-License-Identifier: GPL-2.0-or-later
"""Read the optional local OBS resource counters. No game or source controls."""
import argparse
import ctypes as c
import json
import struct
import sys
import uuid

k = c.WinDLL("kernel32", use_last_error=True)
k.OpenFileMappingW.restype = k.MapViewOfFile.restype = c.c_void_p
k.MapViewOfFile.argtypes = [c.c_void_p, c.c_uint, c.c_uint, c.c_uint, c.c_size_t]
k.CloseHandle.argtypes = k.UnmapViewOfFile.argtypes = [c.c_void_p]
k.GetTickCount64.restype = c.c_ulonglong
ROW = struct.Struct("<I40sI3Q18I2Q")
STATES = "stopped ready running error missing loading unconfigured invalid".split()
FIELDS = "assets decodedBytes memoryBytes draw effects music commands".split()


def decode(pid, raw, max_age):
    _, ident, state, generation, tick, update, *values = ROW.unpack(raw)
    now = k.GetTickCount64()
    data = dict(pid=pid, source=str(uuid.UUID(ident[:36].decode("ascii"))),
                state=STATES[state], session=generation, update=update,
                limits=dict(assets=64, memoryBytes=32*1024*1024, commands=128, voices=8))
    age = now - tick if tick else None
    data.update(sampleMs=tick or None, ageMs=age, current=None, voices=None,
                audioSampleMs=None, audioAgeMs=None, peak=None, voicePeak=None)
    if tick:
        data['peak'] = dict(zip(FIELDS, values[7:14]))
    _, fx, midi, peak, session, at = values[14:]
    if session == generation and at:
        data.update(audioSampleMs=at, audioAgeMs=now-at, voicePeak=peak)
    if state != 2:
        return data
    if tick and age <= max_age:
        data['current'] = dict(zip(FIELDS, values))
    else:
        data['state'] = 'stale' if tick else 'pending'
    if session == generation and at and now-at <= max_age and midi <= 8:
        data['voices'] = dict(effects=fx, music=midi, total=fx+midi)
    return data


def read(pid, max_age=1000):
    handle = k.OpenFileMappingW(4, False, f"Local\\Broadcasteract.Resources.1.{pid}")
    if not handle:
        raise c.WinError(c.get_last_error())
    try:
        size = ROW.size * 256
        ptr = k.MapViewOfFile(handle, 4, 0, 0, size)
        if not ptr:
            raise c.WinError(c.get_last_error())
        try:
            for _ in range(5):
                # Even, unchanged video and audio sequence numbers imply a stable copy.
                before = c.string_at(ptr, size)
                raw = c.string_at(ptr, size)
                if raw == before and not any((raw[i] | raw[i+128]) & 1
                                             for i in range(0, size, ROW.size)):
                    return [decode(pid, raw[i:i+ROW.size], max_age)
                            for i in range(0, size, ROW.size) if raw[i+4]]
            raise RuntimeError('busy')
        finally:
            k.UnmapViewOfFile(ptr)
    finally:
        k.CloseHandle(handle)


def processes():
    n = 1024
    while True:
        pids = (c.c_ulong * n)()
        used = c.c_ulong()
        if not k.K32EnumProcesses(pids, c.sizeof(pids), c.byref(used)):
            raise c.WinError(c.get_last_error())
        if used.value < c.sizeof(pids):
            return pids[:used.value//4]
        n *= 2


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--max-age-ms', type=int, default=1000)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--list', action='store_true')
    mode.add_argument('--source', type=uuid.UUID)
    args = parser.parse_args()
    if args.source and not args.pid:
        parser.error('--source requires --pid')
    try:
        rows = []
        for pid in [args.pid] if args.pid else processes():
            try:
                rows.extend(read(pid, args.max_age_ms))
            except OSError as e:
                if args.pid or e.winerror not in (2, 5):
                    raise
        if args.list:
            print(json.dumps({'sources': rows}))
            return 0
        result = next((r for r in rows if r['source'] == str(args.source)), None)
        print(json.dumps(result or {'state':'source-not-found'}))
        return 0 if result and result['current'] else 1
    except (ValueError, IndexError, OSError, RuntimeError) as e:
        print(json.dumps({'state':'unavailable', 'winerror':getattr(e, 'winerror', None)}))
        return 1


if __name__ == '__main__':
    sys.exit(main())
