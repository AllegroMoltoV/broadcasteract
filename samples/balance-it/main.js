"use strict";
// World coordinates are in pixels. The tray's upper edge is y = 0.
const W = 200, H = 50, FPS = 30, BASE = 640;
const clamp = (n, lo, hi) => Math.min(hi, Math.max(lo, n));
let player, tray, boxes, score, phase, clock, nextX, stable, touched, flash;
let origin, head, goal, countdown, missing, age, scale;

function world(x) {
    physics.createWorld({gravityY: 1120});
    tray = physics.createBody({type:"kinematic", x, y:12, width:252, height:24, friction:0.86});
    boxes = [];
    for (let i=0; i<3; ++i) add(x, -(i+0.5)*H);
    score = 3;
    phase = "aim";
    clock = 99;
    nextX = clamp(x+65, 350, 930);
    age = flash = 0;
    scale = 1;
}

function scatter(states) {
    // Only after a loss: fan the stack out and let the pieces bounce along the street.
    physics.createBody({type:"static",x:BASE,y:305/scale+18,width:6000,height:36,
                        restitution:0.38,friction:0.45});
    states.forEach((item,i)=>{
        const side=i%2 ? 1 : -1;
        physics.setVelocity(boxes[i],item.vx*0.4+side*(310+Math.random()*205),
                            -100-Math.random()*165,side*(2+Math.random()*4));
    });
}

function add(x,y) {
    boxes.push(physics.createBody({x,y,width:W,height:H,friction:0.69,restitution:0.025}));
    stable = 0;
    touched = false;
}

// Compare the new base against the supporting rim in the rim's local frame.
function rests(a,b) {
    const dx=a.x-b.x, dy=a.y-b.y;
    const c=Math.cos(b.angle), s=Math.sin(b.angle);
    return Math.abs(dx*c+dy*s)<W*0.56 &&
           Math.abs(-dx*s+dy*c+H)<7 &&
           Math.abs(a.angle-b.angle)<0.13 &&
           Math.abs(a.vy-b.vy)<40 && Math.abs(a.vx-b.vx)<65 &&
           Math.abs(a.angularVelocity)<0.6;
}

function advance(dt) {
    const pos=physics.state(tray);
    const velocity=clamp((goal-pos.x)*9,-640,640);
    const dv=clamp(velocity-pos.vx,-2200*dt,2200*dt);
    physics.setVelocity(tray,pos.vx+dv,0);
    if (phase==="aim" && --clock===0) {
        const top=physics.state(boxes[boxes.length-1]);
        add(nextX,top.y-H-142);
        phase="fall";
    }
    const hits=physics.step();
    const states=boxes.map(id=>physics.state(id));
    const last=states.length-1;
    if (phase==="spill" || phase==="win") {
        clock++;
        return states;
    }
    age++;
    if (flash>0) flash--;
    // A missed delivery is lost once it drops past its intended tier.
    if (states.some((a,i)=>a.y>H || Math.abs(a.angle)>1.35 ||
                         (i>0 && a.y>states[i-1].y+H*0.6))) {
        phase="spill";
        clock=0;
        scatter(states);
        audio.play("spill.wav");
    } else if (phase==="fall") {
        const a=boxes[last], b=boxes[last-1];
        if (hits.some(h=>(h.a===a && h.b===b)||(h.a===b && h.b===a))) touched=true;
        stable=touched && rests(states[last],states[last-1]) ? stable+1 : 0;
        if (stable>=7) {
            score++;
            flash=14;
            audio.play(score%5===0 ? "bell.wav":"tap.wav");
            schedule();
        }
    }
    return states;
}

// Reject thin isolated strands. Median of several scan lines resists asymmetric hair.
function locate(b) {
    const unit=b.width/320, step=b.height/180;
    const centers=[];
    let crown;
    for (let j=1;j<148 && centers.length<7;j+=3) {
        const y=b.y+(j+0.5)*step;
        let run=0, count=0, center=0;
        for (let i=1;i<320;i+=3) {
            const x=b.x+(i+0.5)*unit;
            run=player.alphaAt(x,y)>=0.5 ? run+1 : 0;
            if (run>count) {
                count=run;
                center=x-1.5*unit*(run-1);
            }
        }
        if (count>=96) return null;
        if (count<5) continue;
        if (crown===undefined) crown=y;
        centers.push(center);
    }
    if (centers.length<4) return null;
    centers.sort((a,b)=>a-b);
    return {x:centers[Math.floor(centers.length/2)],y:crown};
}

function track(p) {
    if (!head) {
        head={x:p.x,y:p.y};
        origin=p.x;
        goal=BASE;
    }
    if (Math.abs(p.x-head.x)>2.5) head.x+=0.45*(p.x-head.x);
    head.y+=0.25*(p.y-head.y);
    goal=clamp(BASE+(head.x-origin)*2.45,300,980);
}

function start() {
    player=input("player");
    head=null;
    phase="ready";
    countdown=60;
    missing=0;
}

function stop() {
    player=null;
    boxes=null;
}

function sprite(name,x,y,w,h,angle) {
    draw.save();
    draw.translate(x,y);
    draw.rotate(angle);
    draw.image(name,-w/2,-h/2,w,h);
    draw.restore();
}

const LIMIT=48, DECK=398;
function schedule() {
    if (score===LIMIT) {
        phase="win";
        clock=0;
        return;
    }
    // Aim within reach of the neutral pose; telegraph each delivery.
    phase="aim";
    clock=Math.max(51,92-3*(score-4));
    const side=score%2 ? 1 : -1;
    nextX=BASE+side*(105+Math.min(55,(score-4)*6)+Math.random()*24);
}

let view;
function prepareView(b, states) {
    const pos=physics.state(tray);
    const end=phase==="spill" || phase==="win";
    if (!end) scale+=(Math.min(1,365/((score+1)*H+145))-scale)*0.12;
    view = {b, states, pos, end, phase};
}

function render() {
    draw.image("town.png",0,0,1280,720);
    if (!view) {
        draw.image("wait.png",465,278,350,84);
        return;
    }
    const {b, states, pos, end, phase} = view;
    const screenX=x=>BASE+(x-BASE)*scale;
    const tx=screenX(pos.x);
    const height=b.y+b.height-head.y;
    const zoom=clamp(340/height,0.56,1.6);
    draw.video("player",tx+(b.x-head.x)*zoom,DECK+20*scale+(b.y-head.y)*zoom,
               b.width*zoom,b.height*zoom);
    draw.image("tray.png",tx-129*scale,DECK-2*scale,258*scale,29*scale);
    for (let i=0;i<states.length;i++) {
        const item=states[i];
        sprite(i%2 ? "wood1.png":"wood0.png",screenX(item.x),DECK+item.y*scale,
               202*scale,51*scale,item.angle);
        const exposed = phase==="fall" && !touched && i===states.length-2;
        if (exposed || (i===states.length-1 && phase!=="spill")) {
            sprite("soba.png",screenX(item.x+35*Math.sin(item.angle)),
                   DECK+(item.y-35*Math.cos(item.angle))*scale,201*scale,24*scale,item.angle);
        }
    }
    if (phase==="aim") {
        const w=52+(clock<20 ? 16 : 7)*Math.sin(age*0.22);
        const y=Math.max(60,DECK-scale*(score*H+44+94*Math.min(1,clock/80)));
        draw.image("mark.png",screenX(nextX)-w/2,y-w*0.58,w,w*0.58);
    }
    if (flash>0 && !end) {
        const top=states[states.length-1];
        draw.image("spark.png",screenX(top.x)-116,DECK+top.y*scale-98+3*flash,232,97);
    }
    if (end && clock>=63) {
        const width=350+22*Math.sin(Math.min(1,(clock-63)/9)*Math.PI);
        draw.image(phase==="win"?"win.png":"end.png",640-width/2,145,width,width*0.24);
        draw.image("sign.png",487,247,306,80);
        draw.text(String(score).padStart(2,"0"),712,258,44);
    } else {
        draw.image("sign.png",106,48,306,80);
        draw.text(String(score).padStart(2,"0"),331,59,44);
    }
}

function update(dt) {
    if ((phase==="spill" || phase==="win") && clock>=138) {
        game.end();
        return;
    }
    view = null;
    const b=player.bounds(), p=locate(b);
    if (p) {
        track(p);
        missing=0;
    } else missing++;
    if (!head || (missing>8 && phase!=="spill" && phase!=="win")) {
        return;
    }
    if (phase==="ready") {
        if (countdown===60) world(BASE);
        phase="ready";
        origin=head.x;
        goal=BASE;
        physics.step();
        prepareView(b,boxes.map(id=>physics.state(id)));
        if (--countdown===0) phase="aim";
        return;
    }
    prepareView(b,advance(dt));
}
