# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate isolated test pulses and exercise a probe build."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import io
import json
import math
import struct
import subprocess
import sys
import wave

build, dest = map(Path, sys.argv[1:])
dest.mkdir(exist_ok=True)
instrument = dict(sample="pipe.wav", rootNote=69, loopStart=0, loopEnd=2400)
header = dict(apiVersion=3, name="MIDI check", version="1", author="ACT", width=640, height=360)


def smf(*tracks):
    data = struct.pack(">4sIHHH", b"MThd", 6, int(len(tracks)>1), len(tracks), 500)
    for t in tracks:
        t += bytes.fromhex("00 ff 2f 00")
        data += struct.pack(">4sI", b"MTrk", len(t)) + t
    return data


# One isolated key on two independent channels. 500 ms hold, 500 ms rest.
pulse = smf(bytes.fromhex("00 ff 51 03 07 a1 20 87 68 ff 01 00"),
            bytes.fromhex("00 90 45 7f 83 74 45 00"),
            bytes.fromhex("00 91 45 7f 83 74 81 45 00"))


def wave_bytes(hz, count=2400):
    buf = io.BytesIO()
    with wave.open(buf, 'wb') as w:
        w.setparams((1, 2, 48000, count, 'NONE', ''))
        w.writeframes(b''.join(struct.pack('<h', round(8000*math.sin(2*math.pi*hz*i/48000))) for i in range(count)))
    return buf.getvalue()


pipe, fx = wave_bytes(660), wave_bytes(1200)


def run(name, body, expected=0, *, score=pulse, tones=None, extra=None, meta=None, frames=165):
    path = dest / (name + '.bactgame')
    manifest = dict(header, music=dict(tones=tones if tones is not None else
                    dict(pipe=instrument, twin=instrument)), **(meta or {}))
    code = """let n=0,h;
function start(){}
function update(){ ++n; BODY }
function render(){draw.text("Test",20,20,20)}
function stop(){}
""".replace('BODY', body)
    with ZipFile(path, 'w', ZIP_DEFLATED) as z:
        z.writestr('manifest.json', json.dumps(manifest))
        z.writestr('main.js', code)
        z.writestr('music/test.mid', score)
        z.writestr('audio/pipe.wav', pipe)
        z.writestr('audio/fx.wav', fx)
        for key, value in (extra or {}).items():
            z.writestr(key, value)
    result = subprocess.run([build/'worker-test.exe', build/'broadcasteract-worker.exe', path, str(frames)],
                            capture_output=True, timeout=30)
    print(name, result.returncode, result.stdout.decode(errors="replace"), flush=True)
    assert result.returncode == expected, name
    if name in ('truncated','dense','badChannel','badVolume','badTone'):
        assert b'detail=midi' in result.stdout
    if name == 'badLoop':
        assert b'detail=wav' in result.stdout


for mode in ('silent','standard','sample'):
    play = "" if mode == 'silent' else """
    if(n===1)music.play("test.mid",{loop:true,parts:[1],tones:TONES});
    if(n===24)music.enable(2,true);
    if(n===57)music.enable(1,false);
    if(n===80)music.volume(.5);
    if(n===93)music.play("test.mid",{loop:true,tones:{1:"Lead",2:"Pad"}});
    if(n===122)music.stop();
    """.replace('TONES', '{1:"pipe",2:"twin"}' if mode=='sample' else '{1:"Soft",2:"Bass"}')
    if mode == 'sample':
        play += 'if(n===1){audio.bgmVolume(.5);audio.seVolume(.25);}'
    run(mode, play + 'if(n===9 || n===39 || n===100 || n===126)audio.play("fx.wav");')

run("fade", """
    if(n===1){
        music.play("test.mid",{loop:true,parts:[1,2],tones:{1:'Soft',2:'Bass'}});
        music.fade(1,0,0);
    }
    if(n===4) music.fade(1,1,.3);
    if(n===9) music.fade(1,0,.2);
    if(n===26) music.stop();
    if(n===31) {h=audio.start("fx.wav",true,0); audio.fade(h,1,1);}
    if(n===61) audio.fade(h,0,1);
    if(n===100) audio.fade(h,1,0);
""")
for name, body in {
    'fraction': 'music.fade(1.1,0,1)', 'ch0':'music.fade(0,0,0)', 'ch17':'music.fade(17,1,0)',
    'nan':'music.fade(1,NaN,0)', 'duration':'music.fade(1,0,-1)',
    'infinite':'audio.fade(audio.start("fx.wav",true,0),0,Infinity)',
    'gain':'audio.fade(audio.start("fx.wav",true,0),1.01,0)',
    'loopFlag':'audio.start("fx.wav",1,0)', 'startGain':'audio.start("fx.wav",false,-1)',
    'unknown':'audio.fade(1,0,1)', 'extra':'music.fade(1,0,0,1)'
}.items():
    run('fade-'+name, body, 15, frames=1)
for count in (125,126):
    run('fadeLimit'+str(count), 'h=audio.start("fx.wav",true,0);music.fade(16,1,0);'
        f'for(let i=0;i<{count};i++)audio.fade(h,.5,.2)', 0 if count==125 else 15, frames=1)
run("truncated", "", 13, score=pulse[:-1])
run("dense", "", 13, score=smf(bytes.fromhex("00 90 45 7f")*129 + bytes.fromhex("50 80 45 00")))
run("badLoop", "", 13, tones=dict(pipe=dict(instrument,loopEnd=2401)))
run("halfLoop", "", 13, tones=dict(pipe=dict(sample='pipe.wav',rootNote=69,loopStart=0)))
run("root", "", 13, tones=dict(pipe=dict(instrument,rootNote=128)))
run("many", "", 13, extra={f'audio/s{i}.wav':fx for i in range(62)})
run("badChannel", "music.enable(17,true)", 15)
run("badVolume", "music.volume(2)", 15)
run("badTone", 'music.play("test.mid",{tones:{1:"ghost"}})', 15)
run("over", "for(let i=0;i<128;i++)music.volume(.5)",15)
run("boundary", "for(let i=0;i<127;i++)music.volume(.5)",frames=3)
for count in (125,126):
    run("gains"+str(count), f"for(let i=0;i<{count};i++)audio.seVolume(1);"
        "audio.bgmVolume(.5);music.volume(.2)", 0 if count==125 else 15, frames=2)
run("minimal", 'if(n===1)music.play("test.mid")', tones={},
    score=smf(bytes.fromhex("00 90 45 7f 83 74 80 45 00")))
run("bundle", """
    if(n===1) h=assets.acquire('base','music');
    if(h.ready && n>10){
        if(!globalThis.started) music.play(h.music('test.mid'),{tones:{1:'pipe'}});
        globalThis.started=true;
        if(n>40) h.release();
    }
    if(n===150 && h.status!=='released') throw Error('not released');
""",meta=dict(bundles=[dict(id='music', assets=['test.mid','pipe.wav'])]))

run("invalidTrack", "", 13, score=smf(bytes.fromhex("80 80 80 80 90 45 40")))


def png(w, h):
    import zlib

    def chunk(tag, payload):
        return struct.pack('>I', len(payload)) + tag + payload + struct.pack('>I', zlib.crc32(tag+payload))

    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w,h,8,6,0,0,0)) +
            chunk(b'IDAT', zlib.compress(bytes((4*w+1)*h))) + chunk(b'IEND', b''))


# Both instruments address the same PCM. Two WAVs, one instrument copy,
# five events (including end) and one event copy must fit exactly.
room = 32*1024**2 - (3*2400*2 + 2*5*8)
rows, remainder = divmod(room, 4096)
background = png(1024, rows)
for overflow in (0, 1):
    run("retained-"+str(overflow), 'if(n===1)music.play("test.mid",{tones:{1:"pipe",2:"twin"}})',
        13 if overflow else 0, frames=3, extra={'images/a.png':background,
        'images/b.png':png(remainder//4 + overflow,1)})
