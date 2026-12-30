# SPDX-License-Identifier: GPL-2.0-or-later
"""Run fixtures through the real AppContainer ZIP loader, IPC and JS bindings."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

build = Path(sys.argv[1]).resolve()
inputs = {"camera": {"type": "video", "display": "manual"}, "mic": {"type": "audio"}}


def run(name, body, frames=1, fail=None, bindings=inputs, *, render="", version=3, prefix="", start="", diagnostic=None):
    script = prefix + """
    const p=physics;
    let i=0, a,b, hit=false, bounced=false;
    function check(x){if(!x) throw Error('check');}
    function start(){""" + start + """}
    function update(dt){
    """ + body + """
    i++;
    }
    function stop(){}
    """
    if render is not None:
        script += "function render(){" + render + "}"
    with tempfile.TemporaryDirectory(dir=build) as directory:
        path = Path(directory) / 'test.bactgame'
        with zipfile.ZipFile(path, 'w') as z:
            z.writestr('manifest.json', json.dumps(dict(name=name, version="1", author="AllegroMoltoV",
                       apiVersion=version, width=1280, height=720, inputs=bindings)))
            z.writestr('main.js', script)
            if name.startswith('sprite'):
                z.write(Path(__file__).resolve().parents[1]/'samples/balance-it/images/mark.png', 'images/m.png')
            if name in ('playSound', 'soundInRender'):
                path_wav = Path(__file__).resolve().parents[1] / 'samples/balance-it/audio/bell.wav'
                z.write(path_wav, 'audio/bell.wav')
        if name == "profile":
            cmd = [build/'worker-test.exe', build/'broadcasteract-worker.exe', path]
            with subprocess.Popen([cmd[0], '--hold-profile'], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, text=True) as holder:
                try:
                    if holder.stdout.readline().strip() != "locked":
                        raise RuntimeError("Could not hold the profile mutex")
                    blocked = subprocess.run([*cmd, "1"], capture_output=True, text=True, timeout=30)
                    if blocked.returncode != 12 or "launch=profile-lock error=0x000005b4" not in blocked.stdout:
                        raise RuntimeError((blocked.returncode, blocked.stdout, blocked.stderr))
                finally:
                    holder.stdin.close()
                    holder.wait(timeout=30)
                if holder.returncode:
                    raise RuntimeError("Could not release the profile mutex")
            subprocess.run([*cmd, "--abandon-profile"], check=True, timeout=30)
        result = subprocess.run([build/'worker-test.exe', build/'broadcasteract-worker.exe', path, str(frames)],
                                capture_output=True, text=True, timeout=30)
        print(name, result.stdout.strip(), result.stderr.strip(), flush=True)
        if version != 3 and 'unsupported=1' not in result.stdout:
            raise RuntimeError((name, version, result.stdout))
        if result.returncode != (fail or 0):
            raise RuntimeError((name, result.returncode))
        if diagnostic is not None and (result.stdout.strip() != "run=rejected detail=" + diagnostic or result.stderr):
            raise RuntimeError((name, result.stdout, result.stderr))


run("dock", """
check(dock.event()===null);
dock.show([{type:"text",label:"モード"}, {type:"button",id:"left",label:"左"},
           {type:"meter",label:"level",value:.5}, {type:"slider",id:"s",label:"s",value:1},
           {type:"checkbox",id:"t",label:"t",value:0}]);""",frames=2)
run("dockDuplicate", "dock.show(Array(2).fill({type:'button',id:'x',label:'x'}));", fail=15)
run("dockOverflow", "dock.show(Array(17).fill({type:'text',label:'-'}));", fail=15)
run("dockValue", "dock.show([{type:'meter',label:'level',value:NaN}]);", fail=15)
run("dockRender", "", render="dock.event();", fail=15)

run("syntax", "", fail=14, prefix="const value = ;", diagnostic="eval SyntaxError main.js:1:15")
run("reference", "", fail=14, prefix="const value = missingName;", diagnostic="eval ReferenceError main.js:1:15")
run("multiline", "", fail=14, prefix="// 日本語\r\n\nconst value = missingName;", diagnostic="eval ReferenceError main.js:3:15")
run("startError", "", fail=14, start="missingName;", diagnostic="start")
run("noStack", "", fail=14, prefix="Error.stackTraceLimit=0; missingName;", diagnostic="eval ReferenceError")
run("customStack", "", fail=14, prefix="Error.prepareStackTrace=()=> '    at main.js:1:2'; missingName;",
    diagnostic="eval ReferenceError")
run("private", "", fail=14, prefix=r"throw 'C:\\Users\\private\\game.js';", diagnostic="eval")
run("proxy", "", fail=14, prefix="throw new Proxy({}, {get(){while(true){}}, getPrototypeOf(){while(true){}}});",
    diagnostic="eval")
run("accessors", "", fail=14, prefix="""
const e=new ReferenceError('private');
for(const key of ['name','message','stack','toString']) Object.defineProperty(e,key,{get(){while(true){}}});
throw e;""", diagnostic="eval ReferenceError main.js:2:13")
run("evalLoop", "", fail=14, prefix="while(true){}", diagnostic="eval")

run("profile", "check(i===0)")
run("mixed", """
const m=input("mic").levels();
check(m.available && m.rms===0.25 && m.peak===0.5);
check(input("camera").alphaAt(10,10)===1);
""", 60, render="""
draw.save();draw.translate(100,100);draw.rotate(Math.PI/2);draw.save();draw.scale(2,3);
draw.video("camera",0,0,50,50);
draw.restore();draw.restore();draw.text("HUD",0,0,20);
""")
run("ball", """
if(!i){
 p.createWorld();
 a=p.createBody({x:200,y:50,radius:20,restitution:1});
 b=p.createBody({type:'static',x:200,y:350,width:600,height:40});
 p.setVelocity(a,0,0,1);
}
for(const pair of p.step()) if([pair.a,pair.b].includes(a)&&[pair.a,pair.b].includes(b)) hit=true;
const s=p.state(a);
if(i===5) check(s.y>65 && s.y<75 && s.angle>0 && s.angularVelocity>0);
if(s.vy<0) bounced=true;
if(i===59) check(hit && bounced);
""",60)
run("stack", """
if(!i){
 p.createWorld();
 a=p.createBody({type:'kinematic',x:400,y:400,width:300,height:40,friction:1});
 for(let k=0;k<3;k++) b=p.createBody({x:400,y:350-k*60,width:100,height:60,friction:1});
}
if(i===90) {
 check(Math.abs(p.state(b).y-230)<3);
 p.setVelocity(a,120,0);
}
p.step();
if(i===119) check(p.state(b).x>450);
""",120)
run("reset", """
p.createWorld({gravityY:0});
a=p.createBody({radius:10});p.impulse(a,10,0);p.step();
check(p.state(a).vx>0);p.destroyBody(a);
try{p.state(a)}catch(e){return}throw Error('stale');
""",30)
run("reuse", """
if (!i) {
 p.createWorld({gravityY:0});
 a=Array.from({length:64}, (_,k)=>p.createBody({radius:1,x:k*10}));
 i++; return;
}
const ids=a;
p.destroyBody(ids[31]);
const replacement = p.createBody({radius:1,x:999});
check(Math.abs(p.state(replacement).x-999)<0.01 && Math.abs(p.state(ids[63]).x-630)<0.01);
let rejected=false;
try {p.state(ids[31])} catch(e) {rejected=true;}
check(rejected);
""", 2)
run("friction", """
if(!i){
 p.createWorld();
 a=p.createBody({x:200,y:90,width:40,height:40,friction:1,vx:200});
 b=p.createBody({type:"static",x:400,y:130,width:800,height:40,friction:1});
}
p.step();
if(i===29) check(Math.abs(p.state(a).vx)<5);
""",30)
run("audioOnly", "check(input('mic').levels().available);", bindings={"mic":{"type":"audio"}})
run("dense", """
if(!i){p.createWorld({gravityY:0});for(let k=0;k<64;k++)p.createBody({radius:10});}
p.step();
""",120)
for name, code in {
    'underflow':'draw.restore()','unbalanced':'draw.save()', 'nan':'draw.rotate(NaN)',
    'scale':'draw.scale(257,1)', 'depth':'for(let n=0;n<65;n++)draw.save()',
    'excess':'for(let n=0;n<257;n++)draw.translate(0,0)',
}.items():
    run(name, "", fail=15, render=code)
for name, code in {
    'stale':'p.createWorld();a=p.createBody({radius:10});p.createWorld();p.state(a)',
    'invalid':'p.createWorld();p.createBody({radius:Infinity})',
    'exhaust':'p.createWorld();for(let j=0;j<65;j++)p.createBody({radius:5})',
    'duplicate':'p.createWorld();p.step();p.step()',
    'budget':'p.createWorld();a=p.createBody({radius:1});for(let j=0;j<511;j++)p.state(a)',
}.items():
    run(name, code, fail=15)
run("twoAudio", "", fail=13, bindings={"a":{"type":"audio"}, "b":{"type":"audio"}})


# Unsupported versions must fail at load, before the script can run.
for version in (1, 2, 4):
    run("unsupported", "", fail=13, bindings={}, version=version)
run("missingRender", "", fail=14, render=None)
run("drawInUpdate", "draw.text('bad',0,0,16)", fail=15)
run("transformInUpdate", "draw.translate(1,2)", fail=15)
for name, draw in {
    "inputInRender": "input('camera')",
    "boundsInRender": "a.bounds()",
    "maskInRender": "a.alphaAt(10,10)",
    "levelsInRender": "b.levels()",
    "physicsInRender": "p.createWorld()",
    "endInRender": "game.end()",
    "throwInRender": "throw Error('render')",
    "loopInRender": "while(true){}",
}.items():
    run(name, "a=input('camera'); b=input('mic');", fail=15, render=draw)
run("renderOnce", "check(i===(a||0))", frames=3, render="a=(a||0)+1")
run("skipFinalRender", "game.end()", render="throw Error('unexpected render')")
run("playSound", "audio.play('bell.wav')")
run("volume", """
audio.seVolume(0);audio.bgmVolume(0);
const mic=input("mic").levels();
check(mic.available && mic.rms===.25 && mic.peak===.5);
dock.show(Array(16).fill({type:"text",label:"-"}));
audio.bgmVolume(1);audio.seVolume(.25);
""", bindings={"mic":{"type":"audio"}})
run("volumeRender", "", render="audio.seVolume(.5)", fail=15)
run("volumeStart", "", start="audio.bgmVolume(1)", fail=14)
for kind in ("seVolume", "bgmVolume"):
    for value in ("", "NaN", "Infinity", "-.1", "1.01", "true", "'.1'", "0,1"):
        run(kind, f"audio.{kind}({value})", fail=15)
run("soundInRender", "", render="audio.play('bell.wav')", fail=15)

for index, style in enumerate(['{source:[0,0,1,1],opacity:0,grayscale:true,tint:"#aAbB90"}',
                               '{source:[0,0,0,1]}', '{source:[0,0,8192,8192]}', '{source:[0.5,0,1,1]}',
                               '{source:[-1,0,1,1]}', '{opacity:NaN}', '{opacity:1.01}', '{tint:"#ffff"}',
                               '{grayscale:1}', '{source:[0,1,2]}', 'null']):
    run(f'sprite{index}', '', fail=15 if index else None,
        render=f'draw.image("m.png",0,0,10,10,{style});')
