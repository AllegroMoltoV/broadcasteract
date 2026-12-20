"use strict";
const FPS=30, TURN=24, RECHARGE=51, HIT=0.38, TAU=2*Math.PI;
const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
const median=a=>a.sort((x,y)=>x-y)[a.length>>1];
let s, camera, mic;
function start(){
    camera=input("player");
    mic=input("mic");
    s={phase:"quiet",samples:[],centers:[],origin:0,span:0.07,x:0,bank:0,
       active:false,loud:0,low:0,turn:0,cool:0,score:0,chain:0,frame:0,
       next:0,wave:0,objects:[],effects:[],lost:0,dead:0,flow:0,missing:0};
}
function stop(){ camera=mic=s=null; }

// Upper silhouette midpoint in input coordinates, independent of video placement.
function head(b){
    const rows=[];
    for(let j=8;j<122 && rows.length<8;j+=4){
        let left=320,right=-1,count=0;
        for(let i=1;i<320;i+=3){
            if(camera.alphaAt(b.x+b.width*i/320,b.y+b.height*j/180)>=0.5){
                left=Math.min(left,i);
                right=i;
                count++;
            }
        }
        if(count>99) return null;
        if(count>=6) rows.push((left+right)/640);
    }
    return rows.length>=5 ? median(rows) : null;
}
function calibrate(x,r){
    const a=s.samples;
    if(s.phase==="quiet"){
        a.push(r);
        s.centers.push(x);
        if(a.length===39){
            s.noise=median(a);
            s.origin=median(s.centers);
            s.phase="voice";
            s.samples=[];
        }
    }else{
        if(r>Math.max(0.00001,s.noise*2.2)) a.push(r);
        else a.length=0;
        if(a.length===5){
            const voice=median(a);
            s.on=s.noise+Math.max(s.noise*0.9,(voice-s.noise)*0.32);
            s.off=s.noise+(s.on-s.noise)*0.42;
            s.phase="fly";
            s.active=true;
            audio.play("go.wav");
        }
    }
}
function listen(level){
    if(!level.available){s.loud=s.low=0;return;}
    s.low=level.rms<s.off?s.low+1:0;
    if(s.low>=6) s.active=false;
    s.loud=level.rms>=s.on?s.loud+1:0;
    if(!s.active && s.loud>=2){
        s.active=true;
        if(!s.cool){
            s.turn=TURN;
            s.cool=TURN+RECHARGE;
            s.chain=0;
            audio.play("spin.wav");
        }
    }
}
function formation(){
    const n=s.wave++, difficulty=Math.min(1,s.frame/(FPS*90));
    const approach=Math.round(90-36*difficulty);
    s.next=Math.round(98-55*difficulty);
    if(n%3===1){
        // A wall gets its own approach window. First teach the dodge at rest.
        const index=(n-1)/3;
        const amplitude=index===0?0:0.24+0.42*difficulty;
        const wall={wall:true,t:approach,amplitude,rate:0.035+0.042*difficulty,phase:index*2.4};
        wall.x=wallPosition(wall);
        s.objects.push(wall);
        return;
    }
    const x=n%4===0?0:(n%2?1:-1)*(0.43+Math.random()*0.33);
    const count=n===0?3:1+Math.floor(Math.random()*3);
    for(let i=0;i<count;i++){
        const side=i===0?0:i===1?-1:1;
        s.objects.push({x:x+side*0.26,t:approach+i*6});
    }
}
function wallPosition(p){
    return p.amplitude*Math.sin(p.phase-p.rate*p.t);
}
// Project lateral separation and wingspan with the same perspective factor.
function project(p){
    const k=1/(1+Math.max(0,p.t)*0.088);
    return {x:(p.x-s.x)*850*k,w:HIT*1700*k};
}
function fly(x,level){
    const offset=x-s.origin;
    s.span=Math.max(s.span,Math.min(0.22,Math.abs(offset)));
    const target=Math.sign(offset)*clamp((Math.abs(offset)-0.012)/(s.span-0.012),0,1);
    s.x+=0.26*(target-s.x);
    s.bank+=0.2*(-0.25*s.x-s.bank);
    if(s.turn) s.turn--;
    if(s.cool) s.cool--;
    listen(level);
    if(--s.next<=0) formation();
    s.frame++;
    s.flow+=1+s.frame/(s.frame+2700);
    s.effects=s.effects.filter(e=>++e.age<13);
    for(const p of s.objects){
        p.t--;
        if(p.wall) p.x=wallPosition(p);
        if(p.t!==0 || Math.abs(p.x-s.x)>HIT) continue;
        if(p.wall || !s.turn){
            audio.play("crash.wav");
            s.phase="over";
            return;
        }
        s.chain++;
        s.score++;
        s.effects.push({x:project(p).x,age:0});
        audio.play("hit.wav");
    }
    s.objects=s.objects.filter(p=>p.t>0);
}
function img(name,x,y,w,h){
    draw.image(name+".png",x-w/2,y-h/2,w,h);
}
function world(){
    draw.save();
    draw.translate(640,360);
    const u=s.turn?(TURN-s.turn+1)/TURN:0;
    draw.rotate(s.bank+TAU*u);
    img("sky",-70*s.x,0,1700,1700);
    for(let i=0;i<12;i++){
        const q=((s.flow*0.012+i*0.317)%1)**2;
        const dx=((i*7%13)-6)*180-s.x*270;
        img("wake",dx*q,32+590*q,8+245*q,1+10*q);
    }
    const threat=s.objects.find(p=>!p.wall && p.t<=24 && Math.abs(p.x-s.x)<=HIT);
    for(let i=s.objects.length-1;i>=0;i--){
        const p=s.objects[i], a=project(p);
        if(p.wall) img("wall",a.x,0,a.w,a.w*324/264);
        else img("monster",a.x,0,a.w,a.w*224/400);
        if(p===threat){
            const d=106+p.t*7;
            img(s.turn?"lock":"danger",a.x,0,d,d);
        }
    }
    for(const e of s.effects){
        const size=180+e.age*39;
        img(e.age<7?"blast":"embers",e.x,0,size,size);
    }
    draw.restore();
}
let viewBounds, viewLevel;
function render(){
    const b=viewBounds, level=viewLevel;
    world();
    if(s.turn) img("rush",640,360,1280,720);
    img("deck",640,360,1280,720);
    const fit=Math.min(336/b.width,210/b.height);
    const w=b.width*fit,h=b.height*fit;
    draw.video("player",1080-w/2,694-h,w,h);
    draw.text(String(s.score).padStart(4,"0"),102,26,43);
    img(s.phase==="over"?"offline":s.turn?"rolling":s.cool?"charging":"ready",640,652,270,53);
    const energy=s.turn?s.turn/TURN:1-s.cool/RECHARGE;
    if(energy>0) draw.image("bar.png",520,682,240*energy,7);
    const wall=s.objects.find(p=>p.wall && p.t<=42);
    if(wall && s.phase==="fly"){
        img("dodge",640,125,252,52);
        img("stripe",640+wall.x*172,579,2*HIT*172,10);
    }
    img("pointer",640+s.x*172,589,22,16);
    if(level.available && level.rms>0)
        draw.image("bar.png",68,649,Math.min(142,142*level.rms/(s.on||0.04)),10);
    if(s.phase==="over"){
        img("over",640,306,640,156);
        img("plate",640,438,224,86);
        draw.text(String(s.score).padStart(4,"0"),570,400,59);
    }else if(s.lost>5 || s.missing>12){
        img(s.lost>5?"video":"mic",640,215,460,72);
    }else if(s.phase!=="fly"){
        img("title",640,218,700,210);
        img("help",640,350,500,56);
        img(s.phase,640,443,560,90);
        if(s.phase==="quiet" && s.samples.length)
            draw.image("bar.png",410,496,460*s.samples.length/39,6);
    }else if(s.chain>1 && s.effects.length){
        img("plate",640,204,128,70);
        draw.text("x"+s.chain,601,170,54);
    }
}
function update(dt){
    if(s.phase==="over" && ++s.dead>=105){game.end();return;}
    const b=camera.bounds(), x=head(b), level=mic.levels();
    s.lost=x===null?s.lost+1:0;
    s.missing=level.available?0:s.missing+1;
    if(s.phase==="fly"){
        if(s.lost<=5 && s.missing<=12) fly(x===null?s.origin:x,level);
    }else if(s.phase!=="over" && x!==null && level.available){
        calibrate(x,level.rms);
    }
    viewBounds=b;
    viewLevel=level;
}
