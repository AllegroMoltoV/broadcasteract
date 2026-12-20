# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate original artwork and PCM effects."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import numpy as np
import math, random, wave

root=Path(__file__).resolve().parents[1]
images=root/'images'
sounds=root/'audio'
for folder in (images,sounds):
    folder.mkdir(exist_ok=True)
rng=random.Random(88)
navy='#08132c'
steel='#28395c'
cyan='#54fff2'
gold='#ffdf59'
white='#fff6dc'
red='#ff3457'
fontdir=Path('C:/Windows/Fonts')
def canvas(w,h):
    global im,d
    im=Image.new('RGBA',(w,h))
    d=ImageDraw.Draw(im)
def save(name):
    if name in ('blast','embers','rush','sky'):
        im.thumbnail((600,600) if name=='sky' else (192,192))
    if name=='deck':
        im.resize((960,540),Image.Resampling.LANCZOS).save(images/(name+'.png'),optimize=True)
        return
    im.save(images/(name+'.png'),optimize=True)
def poly(points,color):
    d.polygon(points,color)
def line(points,color,w=1):
    d.line(points,color,w)
def label(x,y,t,size,color=white,stroke=0,italic=False):
    font=ImageFont.truetype(str(fontdir/('DejaVuSans-BoldOblique.ttf' if italic else 'DejaVuSans-Bold.ttf')),size)
    d.text((x,y),t,font=font,anchor='mm',fill=color,stroke_width=stroke,stroke_fill=navy)

canvas(850,850)
stops=[(0,'10103b'),(265,'4337a2'),(351,'ef628e'),(411,'ffbe68'),(425,'fff08e'),(426,'ed7092'),(462,'724397'),(540,'253775'),(850,'071737')]
for (a,c),(b,e) in zip(stops,stops[1:]):
    for y in range(a,b):
        rgb=tuple(round(int(c[i:i+2],16)+(int(e[i:i+2],16)-int(c[i:i+2],16))*(y-a)/(b-a)) for i in (0,2,4))
        line([0,y,849,y],rgb)
for _ in range(270):
    x,y=rng.randrange(850),rng.randrange(320)
    line([x,y,x+rng.randrange(2),y],'#ffebc1')
for _ in range(74):
    x,y=rng.randrange(850),rng.randrange(255,406)
    w=rng.randrange(14,142)
    poly([x,y,x+w//3,y-3,x+w//2,y-2,x+w*3//5,y-6,x+w,y],rng.choice(['#ffab98','#f87d98','#a757a2']))
    line([x,y+2,x+w//2,y+2],'#ffd191')
for y in range(-67,68):
    if y>8 and y%9<2:continue
    r=int(math.sqrt(67**2-y*y))
    line([485-r,391+y,485+r,391+y],white if y<0 else '#fff596')
for k,color in enumerate(['#bc5285','#703e85','#332f67']):
    x=-20
    while x<850:
        w=rng.randrange(29,116)
        h=int((0.12+min(1,abs(x+w/2-425)/200))*rng.randrange(18,86)/(1+k*.4))
        peak=x+w//3
        poly([x,425,peak,425-h,x+w,425],color)
        poly([peak,425-h,peak+6,425-h//2,x+w,425],'#ec7582' if k==0 else '#965386')
        x+=w//2
for _ in range(1160):
    x,y=rng.randrange(850),rng.randrange(426,850)
    c='#ffe192' if abs(x-485)<rng.randrange(10,75) and y<540 else rng.choice(['#6759b3','#ac70c1','#428ac0'])
    line([x,y,x+rng.randrange(2,20),y],c)
for x in range(-4000,5000,260):
    line([425,427,x,850],'#548aca')
save('sky')
canvas(190,10)
poly([0,6,155,0,189,6,38,9],'#ffeabf')
save('wake')

# Winged cyclops
canvas(400,224)
for side in range(2):
    poly([0,121,13,56,51,15,99,37,152,93,145,175,110,139,80,163,71,119,42,111,20,130,27,94],navy)
    poly([12,91,24,58,53,25,100,49,153,109,134,150,106,122,86,143,77,110,44,99,30,108,41,74],'#70288f')
    poly([24,61,54,26,96,45,148,100,59,54,45,72],red)
    poly([43,90,58,61,111,95,85,92,69,98],'#ec4181')
    poly([68,67,138,104,128,132,101,109,90,124],'#bf327a')
    line([21,65,51,25,87,41],'#ffa27e',4)
    poly([169,77,127,52,108,1,149,27,191,33],navy)
    poly([159,62,134,46,120,16,147,34,177,39],gold)
    poly([120,16,147,34,166,38,143,40],white)
    im=im.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    d=ImageDraw.Draw(im)
d.ellipse((118,34,282,211),'#84154a',navy,8)
d.ellipse((128,41,272,175),red)
d.arc((133,46,267,164),208,299,'#ff9c7d',6)
d.ellipse((150,52,250,140),gold,navy,7)
d.ellipse((161,60,239,128),white)
d.ellipse((174,62,226,129),'#21e8cb',navy,4)
poly([200,64,213,95,200,125,187,95],navy)
d.ellipse((185,73,198,86),'white')
poly([136,125,172,143,228,143,264,125,246,174,222,195,178,195,154,174],navy)
d.ellipse((178,175,222,192),'#fa3871')
for x,y,w,h in [(151,140,19,34),(175,149,15,14),(192,149,16,17),(210,149,15,14),(230,140,19,34)]:
    poly([x,y,x+w,y,x+w//2,y+h],white)
save('monster')

# Riveted steel bulkhead
canvas(264,324)
d.rounded_rectangle((0,0,263,323),10,navy)
d.rectangle((7,7,256,316),'#62728b','#c9d3dc',4)
for x in [15,134]:
    d.rectangle((x,57,x+114,266),'#38475e',navy,4)
    for y in range(64,254,22):
        line([x+7,y,x+108,y],'#59697d',4)
for a,b in [(21,242),(242,21)]:
    line([a,60,b,264],navy,29)
    line([a,60,b,264],'#8193aa',19)
    line([a,60,b,264],'#55647b',10)
for y in (15,271):
    d.rectangle((12,y,251,y+38),navy)
    for x in range(15,220,40):
        poly([x,y+34,x+16,y+4,x+35,y+4,x+19,y+34],gold)
for x in (24,240):
    for y in (71,161,252):
        d.ellipse((x-8,y-8,x+8,y+8),'#bac9db',navy,3)
poly([132,73,214,218,50,218],navy)
poly([132,90,198,209,66,209],gold)
label(132,166,'!',80,navy)
save('wall')
canvas(252,52)
poly([13,0,251,0,238,51,0,51],navy)
label(126,24,'←  DODGE  →',29,gold)
save('dodge')
canvas(132,10)
d.rectangle((0,0,131,9),navy)
for x in range(0,120,15):
    poly([x,9,x+6,0,x+13,0,x+7,9],gold)
save('stripe')

canvas(1280,720)
for side in range(2):
    poly([0,0,345,0,206,22,102,111,0,332],navy)
    poly([0,0,263,0,134,29,52,127,0,253],steel)
    line([0,294,88,106,190,15,290,0],'#7488ad',5)
    line([6,265,74,108],cyan,5)
    poly([0,425,104,552,421,609,468,589,650,589,650,720,0,720],navy)
    poly([0,458,100,563,411,622,464,603,650,603,650,719,0,719],steel)
    line([0,436,101,555,408,611],cyan,4)
    poly([0,545,351,633,403,719,0,719],'#111f40')
    for i in range(8):
        x=224+i*18
        line([x,650+i*4,x+12,632+i*4],gold if i<3 else '#677e9c',7)
    for i in range(10):
        x=640-18*i
        line([x,575,x,565 if i%3 else 560],white,3)
    im=im.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    d=ImageDraw.Draw(im)
poly([385,720,458,604,822,604,895,720],navy)
line([406,717,469,615,811,615,874,717],'#527395',4)
for x in (456,824):
    d.ellipse((x-9,673,x+9,691),cyan)
d.rectangle((519,681,761,690),steel)
poly([32,24,277,24,241,95,32,95],navy)
line([34,25,34,94,235,94],gold,4)
label(70,58,'K',30,gold)
label(140,622,'MIC   /   IN',19,cyan)
d.rectangle((66,647,212,661),steel)
for a in range(4):
    d.arc((591,311,689,409),a*90+12,a*90+78,white,3)
line([566,360,611,360],white,4)
line([669,360,714,360],white,4)
d.ellipse((636,356,644,364),white)
# Video opening from (912,484) to (1248,694)
d.rounded_rectangle((894,434,1266,711),17,navy,'#8196b5',4)
d.rounded_rectangle((901,441,1259,704),12,steel)
d.rectangle((908,480,1252,698),'#08152c',navy,4)
for x in range(912,1249,21):
    line([x,484,x,694],'#143653')
for y in range(484,695,21):
    line([912,y,1248,y],'#143653')
for x,dx in [(910,1),(1250,-1)]:
    for y,dy in [(482,1),(696,-1)]:
        line([x+dx*22,y,x,y,x,y+dy*18],cyan,4)
d.ellipse((919,452,933,466),cyan)
label(1019,459,'PILOT CAM',22,white)
for i in range(5):
    line([1160+16*i,468,1171+16*i,451],cyan if i<3 else '#7286a9',7)
save('deck')
canvas(128,70)
poly([12,0,127,0,115,69,0,69],navy)
save('plate')
canvas(500,56)
poly([14,0,499,0,486,55,0,55],navy)
label(250,26,'←  LEAN  →     /     VOICE  ↻',28,cyan)
save('help')
canvas(25,18)
poly([0,17,12,0,24,17],gold)
save('pointer')
canvas(4,4)
d.rectangle((0,0,3,3),cyan)
save('bar')
for name,c in [('danger',gold),('lock',cyan)]:
    canvas(180,180)
    for i in range(4):
        d.arc((4,4,175,175),i*90+16,i*90+74,navy,10)
        d.arc((4,4,175,175),i*90+16,i*90+74,c,6)
    save(name)
for name,txt,c in [('offline','OFFLINE',red),('ready','SPIN READY',cyan),('rolling','SPINNING',gold),('charging','CHARGING',white)]:
    canvas(270,53)
    label(135,25,txt,33,c,0,True)
    save(name)
for name,t,c in [('quiet','01    HOLD STILL   /   SILENCE',white),('voice','02    SAY  “AH”   /   SPIN',gold),('mic','MIC   /   NO SIGNAL',gold),('video','CHECK  AVATAR',gold)]:
    canvas(560,90)
    poly([25,0,559,0,534,89,0,89],navy)
    line([24,1,554,1],cyan,5)
    label(280,44,t,31,c)
    save(name)
for name,t,size in [('title','SPIN IT!',142),('over','GAME OVER',92)]:
    canvas(700,210 if name=='title' else 170)
    y=92 if name=='title' else 74
    for i in range(5):
        poly([10+i*8,y+56-16*i,687,y+52-16*i,651,y+64-16*i],cyan if i%2 else gold)
    for offset,color,stroke in [(14,red,12),(8,red,7),(0,white,7)]:
        label(350,y+offset,t,size,color,stroke,True)
    save(name)
for name in ('blast','embers','rush'):
    canvas(320,320)
    for i in range(65):
        a=rng.random()*math.tau
        r=rng.randint(98,200) if name=='rush' else rng.randint(55,155)
        start=r*({'blast':0.05,'embers':0.68,'rush':0.64}[name])
        line([160+math.cos(a)*start,160+math.sin(a)*start,160+math.cos(a)*r,160+math.sin(a)*r],
             rng.choice([cyan,white] if name=='rush' else [red,gold,white]),rng.randint(1,3 if name=='rush' else 9))
    if name=='blast':
        for r,c in [(62,red),(50,gold),(34,white)]:
            d.ellipse((160-r,160-r,160+r,160+r),c)
    save(name)

rate=22050
noise=np.random.default_rng(22)
for name,length,f0,f1,hiss in [('go',.32,440,1320,0),('spin',.69,140,1280,.14),
                                ('hit',.32,370,55,.65),('crash',.93,155,29,.85)]:
    t=np.arange(int(rate*length))/rate
    phase=math.tau*(f0*t+(f1-f0)*t*t/(2*length))
    samples=(np.sin(phase)+.24*np.sin(phase*2)+hiss*noise.standard_normal(len(t)))
    samples*=np.minimum(1,t*150)*(1-t/length)**1.5
    with wave.open(str(sounds/(name+'.wav')),'wb') as wav:
        wav.setparams((1,2,rate,0,'NONE',''))
        wav.writeframes((np.clip(samples*7800,-31000,31000)).astype('<i2').tobytes())
