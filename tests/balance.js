// SPDX-License-Identifier: GPL-2.0-or-later
const fs=require("node:fs"),vm=require("node:vm"),assert=require("node:assert/strict");
const code=fs.readFileSync(require("node:path").join(__dirname,"../samples/balance-it/main.js"),"utf8");
const ctx=vm.createContext({assert,console});
vm.runInContext(code+ `
// Keep the post-landing choices reproducible in this VM only.
let seed=17;
Math.random=()=>((seed=seed*16807%2147483647)/2147483647);
const b={x:0,y:0,width:1280,height:720};
let cx=640;
player={alphaAt:(x,y)=> ((x-cx)/90)**2+((y-200)/112)**2<=1 || (x>520 && x<750 && y>330) || (x>600 && x<609 && y>32) ? 1:0};
let p=locate(b);
assert(Math.abs(p.x-cx)<8 && Math.abs(p.y-88)<16);
track(p);
cx+=55;
for(let n=0;n<10;n++) track(locate(b));
assert(goal>750 && goal<800);
player.alphaAt=()=>0;
assert.equal(locate(b),null);
player.alphaAt=()=>1;
assert.equal(locate(b),null);
const still={x:0,y:0,vx:0,vy:0,angle:0,angularVelocity:0};
const onTop={...still,y:-50};
assert(rests(onTop,still));
assert(!rests({...onTop,x:188,y:-12},still));
assert(!rests({...onTop,vy:-100},still));
assert(!rests({...onTop,angle:0.5},still));
console.log("silhouette, alpha, tilt, bounce, side contact OK");
`,ctx);

// Budget and lifecycle checks use a stationary mock. Box2D is exercised in OBS.
vm.runInContext(`
let commands, ops, phys, depth, ended=false, bodies=[], visible=true;
const mask={bounds:()=>b,alphaAt:(x,y)=>visible && ((x-640)/120)**2+((y-200)/145)**2<=1 ? 1:0};
function input(){return mask;}
const game={end(){ended=true;}};
let hits=[], noodles=0;
const physics={
    createWorld(){phys++;bodies=[];},
    createBody(o){phys++;return bodies.push({...still,...o})-1;},
    state(i){phys++;return bodies[i];},
    setVelocity(){phys++;},step(){phys++;return hits.splice(0);}
};
const audio={play(){commands++;}};
const draw={image(name){commands++;if(name==="soba.png")noodles++;assert.notEqual(name,"lean.png");},video(){commands++;},text(){commands++;},
    save(){ops++;depth++;},restore(){ops++;depth--;},translate(){ops++;},rotate(){ops++;}};
let peak=[0,0,0];
function frame(){
    noodles=commands=ops=phys=depth=0;
    update(1/30);
    if(!ended) render();
    peak=peak.map((v,i)=>Math.max(v,[commands,ops,phys][i]));
    assert(commands<=64 && ops<=256 && phys<=512 && bodies.length<=64 && depth===0);
}
start();
visible=false; frame(); assert.equal(phase,"ready");
visible=true; for(let i=0;i<60;i++)frame();
assert.equal(score,3);
assert.equal(noodles,1);
visible=false;
const before=clock;
for(let i=0;i<8;i++)frame();
assert.equal(clock,before-8);
const frozen=clock; frame(); assert.equal(clock,frozen);
visible=true; frame(); assert.equal(clock,frozen-1);
while(boxes.length<47) add(BASE,-H*(boxes.length+.5));
score=47;
clock=2;frame();frame();
assert.equal(boxes.length,48);
assert.equal(noodles,2);
hits.push({a:boxes[0],b:tray});
frame();
assert.equal(noodles,2);
bodies[boxes[47]].y=-47.5*H;
hits.push({a:boxes[46],b:boxes[47]});
frame();
assert.equal(noodles,1);
assert.equal(score,47);
for(let j=0;j<5;j++)frame();
assert.equal(score,47);
frame();
assert.equal(score,48);assert.equal(phase,"win");
for(let i=0;i<139;i++)frame();
assert(ended);
ended=false;
phase="fall";score=47;
bodies[boxes[47]].y=60;
frame(); assert.equal(phase,"spill");assert.equal(score,47);
for(let i=0;i<80;i++)frame();
stop();start();frame();assert.equal(score,3);
console.log("restart, input recovery, 48 tiers, peak [draw+sound, transforms, physics]",peak);
`,ctx);
