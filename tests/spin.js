// SPDX-License-Identifier: GPL-2.0-or-later
const {join}=require('node:path');
const root=join(__dirname,'../samples/spin-it');
const assert=require('node:assert/strict');
const fs=require('node:fs');
const vm=require('node:vm');
let rms,available,center,ended,commands,depth,maxCommands=0,rotations=[],plays=[];
let seed=17, stripeCenter;
const math=Object.create(Math);
math.random=()=>((seed=seed*16807%2147483647)/2147483647);
const camera={
    bounds:()=>({x:160,y:0,width:960,height:720}),
    alphaAt:(x,y)=>Number(y>85 && Math.abs((x-160)/960-center)<.085)
};
function asset(path){
    assert(fs.existsSync(join(root,path)),path);
    commands++;
}
const ctx=vm.createContext({
    Math:math,game:{end(){ended=true;}},
    input:id=>id==='player'?camera:{levels:()=>({available,rms,peak:rms*2})},
    audio:{play(name){asset('audio/'+name); plays.push(name);}},
    draw:{
        image(name,x,y,w,h){
            assert(w>0&&h>0&&Number.isFinite(x+y+w+h));
            if(name==='stripe.png') stripeCenter=x+w/2;
            asset('images/'+name);
        },
        text(){commands++;},video(id,x,y,w,h){
            assert.equal(depth,0);
            assert.equal(id,'player');
            assert(x>=912 && x+w<=1248 && y>=484 && y+h<=694);
            const b=camera.bounds();
            assert(Math.abs(w/h-b.width/b.height)<1e-6);
            commands++;
        },
        translate(){},rotate(a){rotations.push(a);},save(){depth++;},restore(){depth--;}
    }
});
vm.runInContext(fs.readFileSync(join(root,'main.js'),'utf8')+'\nfunction state(){return s}',ctx);
function step(n,r=0,x=.5,ok=true){
    rms=r;center=x;available=ok;
    for(let i=0;i<n;i++){
        stripeCenter=undefined;
        depth=commands=0;
        ctx.update(1/30);
        if(!ended) ctx.render();
        assert.equal(depth,0);
        maxCommands=Math.max(maxCommands,commands);
        assert(commands<=64);
    }
}
function setup(noise=0,voice=.05){
    ended=false; plays=[];ctx.start();
    step(40,noise,NaN);
    step(8,noise,.5,false);
    assert.equal(ctx.state().samples.length,0);
    step(39,noise);
    assert.equal(ctx.state().phase,'voice');
    step(5,voice);
    assert.equal(ctx.state().phase,'fly');
    return ctx.state();
}
for(const [noise,voice] of [[0,.0002],[.001,.012],[.03,.12],[.04,1.2]]){
    const s=setup(noise,voice);
    step(12,noise*1.2);
    step(1,voice*2);
    step(8,noise);
    assert.equal(s.cool,0);
    rotations=[];
    step(1,voice);
    assert.equal(s.turn,0);
    step(1,voice);
    assert.equal(s.turn,24);
    step(23,voice);
    assert.equal(rotations.at(-1),Math.PI*2);
    step(74,voice,.65);
    assert.equal(plays.filter(a=>a==='spin.wav').length,1);
    assert.equal(s.score,0);
    assert.equal(s.phase,'fly');
    assert(s.x>.95);
    step(6,noise);
    step(2,voice);
    assert.equal(s.turn,24);
    console.log('onset 2 ticks, held once, rearmed',noise,voice);
}
let s=setup();
step(89);
assert.equal(s.phase,'fly');
step(1);
assert.equal(s.phase,'over');
step(105);
assert(ended);
ctx.stop();
s=setup();
step(82);
step(2,.05);
step(19);
assert.equal(s.score,3);
assert.equal(s.chain,3);
step(6);
step(2,.05);
assert.equal(s.turn,0);
assert(s.cool>0);
for(const delta of [.379,.381]){
    s=setup();
    s.next=100;
    const p={x:delta,t:1};
    s.objects=[p];
    const {x,w}=ctx.project(p);
    assert.equal(x<=w/2,delta<.38);
    step(1);
    assert.equal(s.phase==='over',delta<.38);
}
s=setup();
step(40,0,.5,false);
assert.equal(s.frame,12);
step(10,0,NaN);
assert.equal(s.frame,17);
step(1);
assert.equal(s.frame,18);
for(const age of [0,1350,2700]){
    s=setup();
    s.frame=age;
    ctx.formation();
    console.log('age / approach / interval',age,s.objects[0].t,s.next);
    assert.equal(s.next,98-55*age/2700+((age===1350)?.5:0));
}
console.log('collision, combo, cooldown, pause, restart OK. max commands',maxCommands);
// RMS alone cannot reject a sustained sound above threshold.
s=setup(.001,.012);
step(8,.001);
step(2,.008);
assert.equal(s.turn,24);
console.log('sustained non-speech RMS .008 triggered spin as expected');
s=setup();
step(45,0,.49);
assert.equal(s.x,0);
step(12,0,.43);
assert(s.x<-.9 && s.bank>0);
step(40,0,.43);
assert.equal(s.score,0);
assert.equal(s.phase,'fly');
console.log('dead zone, left bank and evasion OK');

// A complete first encounter, including a second voice command at the wall.
for(const action of ['coast','spin','dodge']){
    s=setup();
    step(82);
    step(2,.05);
    step(30);
    assert.equal(s.score,3);
    const wall=s.objects.find(p=>p.wall);
    assert.equal(Math.abs(wall.x),0);
    step(wall.t-14);
    assert.equal(Math.abs(wall.x),0);
    assert.equal(s.cool,0);
    step(14,action==='spin'?.05:0,action==='dodge'?.42:.5);
    assert.equal(s.phase,action==='dodge'?'fly':'over');
    assert.equal(s.score,3);
    if(action==='spin') assert(s.turn>0);
    if(action!=='dodge') assert.equal(plays.at(-1),'crash.wav');
}
for(const age of [600,2700]){
    s=setup();
    s.frame=age;
    s.wave=4;
    ctx.formation();
    const wall=s.objects[0],startX=wall.x;
    step(15);
    assert.notEqual(startX,wall.x);
    console.log('moving wall',age,wall.amplitude,wall.rate);
    const impact=wall.amplitude*Math.sin(wall.phase);
    step(wall.t);
    assert.equal(wall.x,impact);
    assert.equal(s.phase,Math.abs(impact)<=.38?'over':'fly');
    assert.equal(s.score,0);
}
for(const direction of [-1,1]){
    s=setup();
    s.wave=4;
    ctx.formation();
    const wall=s.objects[0];
    // Sample the same approach at fixed game updates, independent of OBS capture timing.
    step(wall.t-32);
    const first=stripeCenter;
    step(16);
    assert(Number.isFinite(first) && Number.isFinite(stripeCenter));
    assert.notEqual(first,stripeCenter);
    assert.equal(Math.sign(stripeCenter-640),Math.sign(wall.x));
    step(16,0,.5+direction*.08);
    assert.equal(wall.t,0);
    assert(s.x*direction>.9);
    assert.equal(s.phase,'fly');
    const atImpact=s.frame;
    step(1,0,.5+direction*.08);
    assert(!ended && s.phase==='fly' && s.frame===atImpact+1, 'flight must continue after the wall');
    assert.equal(s.score,0);
}
for(const [width,height] of [[1280,720],[405,720],[720,720],[1280,360]]){
    camera.bounds=()=>({x:0,y:0,width,height});
    step(1);
}
console.log('wall collision, spin failure, dodge, camera fit OK');
