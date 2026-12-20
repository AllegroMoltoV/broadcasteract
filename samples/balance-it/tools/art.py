# SPDX-License-Identifier: GPL-2.0-or-later
"""Original print-style sprites and synthesized wooden percussion."""
from PIL import Image, ImageDraw, ImageFont
from pathlib import Path
import math, random, wave
import numpy as np

base = Path(__file__).resolve().parents[1]
rng = random.Random(513)
ink, cream, red, gold, teal = '#202637','#fff3cd','#db4931','#ffbd48','#176164'
def canvas(w,h):
    global im,d
    im=Image.new('RGBA',(w*2,h*2))
    d=ImageDraw.Draw(im)
def box(x,y,w,h,c,r=0):
    d.rounded_rectangle((2*x,2*y,2*(x+w)-1,2*(y+h)-1),2*r,c)
def oval(x,y,w,h,c):
    d.ellipse((2*x,2*y,2*(x+w)-1,2*(y+h)-1),c)
def poly(points,c):
    d.polygon([(2*x,2*y) for x,y in points],c)
def line(points,c,w=1):
    d.line([(2*x,2*y) for x,y in points],c,2*w,joint='curve')
def label(x,y,s,size,c=cream):
    font=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',size*2)
    d.text((x*2,y*2),s,font=font,anchor='mm',fill=c)
def save(name):
    im.resize((im.width//2,im.height//2),Image.Resampling.LANCZOS).save(base/'images'/(name+'.png'),optimize=True)

from town import paint
canvas(960,540)
paint(box,oval,poly,line,save)

for k in range(2):
    canvas(320,80)
    box(0,1,320,79,ink,10)
    box(5,5,310,67,'#813e2a',7)
    box(7,8,306,50,'#ce7336',5)
    box(9,12,302,41,['#efab54','#e69748'][k],4)
    for i in range(24):
        x=rng.randint(18,230)
        y=rng.randint(15,50)
        line([(x,y),(x+20,y-1),(x+rng.randint(25,64),y)],rng.choice(['#ffcc75','#cf803f']))
    box(8,7,304,5,'#ffda86',2)
    box(5,61,310,9,'#bd602f',3)
    box(10,61,300,3,'#ffb553')
    for x in (24,276):
        box(x,4,20,69,'#542c24',2)
        box(x+3,5,14,64,'#913329')
        for y in (16,55): oval(x+7,y,6,6,gold)
    for x in (60,245): box(x,20,15,22,'#9e4d29',2)
    oval(137,10,46,46,'#963728')
    for j in range(3): box(147,22+j*8,26,4,cream,2)
    save('wood'+str(k))
canvas(408,46)
box(24,17,360,29,ink,8)
box(30,21,348,18,'#ae4724',5)
box(34,26,340,7,gold)
box(0,0,408,26,ink,9)
box(5,5,398,14,red,5)
box(10,5,388,4,'#ffa85f',2)
save('tray')

def synth(name,notes,dur):
    rate=24000
    t=np.arange(int(dur*rate))/rate
    signal=np.zeros_like(t)
    for start,f in notes:
        u=np.maximum(0,t-start)
        signal+=np.exp(-18*u)*(np.sin(6.283*f*u)+0.4*np.sin(6.283*2.71*f*u))
        signal+=0.32*np.exp(-7*u)*np.sin(6.283*1.5*f*u)
    with wave.open(str(base/'audio'/(name+'.wav')),'wb') as stream:
        stream.setparams((1,2,rate,0,'NONE',''))
        stream.writeframes((signal*12000/max(abs(signal))).astype('<i2').tobytes())
synth('tap',[(0,468),(.065,704)],.48)
synth('bell',[(0,704),(.09,939),(.18,1174)],.72)
synth('spill',[(i*.075,370*(.79**i)) for i in range(7)],.95)

canvas(306,80)
box(0,0,306,80,ink,20)
box(4,4,298,72,gold,17)
box(7,7,292,66,ink,15)
label(112,39,'Balance It!',36)
box(211,10,84,60,red,11)
save('sign')
for name,title in [('end','GAME OVER'),('win','PERFECT!'),('wait','ALPHA ?')]:
    canvas(350,84)
    box(0,0,350,84,ink,19)
    box(5,5,340,74,gold,16)
    box(8,8,334,68,red if name=='end' else teal,14)
    label(175,40,title,44)
    save(name)
canvas(104,65)
for offset,color in [(0,ink),(6,gold)]:
    poly([(offset,5+offset),(104-offset,5+offset),(52,64-offset)],color)
line([(26,19),(52,42),(78,19)],ink,5)
save('mark')
canvas(220,92)
for x,y,r in [(17,53,13),(49,26,20),(98,13,11),(178,35,16),(203,70,10)]:
    for a,color in [(r,ink),(r-3,gold)]:
        poly([(x-a,y),(x-3,y-3),(x,y-a),(x+3,y-3),(x+a,y),(x+3,y+3),(x,y+a),(x-3,y+3)],color)
save('spark')

# A shallow view into the top basket with soba, nori and scallions.
canvas(320,38)
poly([(0,37),(19,0),(301,0),(319,37)],ink)
poly([(7,35),(24,5),(296,5),(313,35)],'#ffbd62')
poly([(14,32),(28,9),(292,9),(306,32)],'#613b2e')
for i in range(55):
    x=rng.randrange(31,247)
    y=rng.randrange(15,28)
    line([(x+j,y+3*math.sin((x+j)*.15+i)) for j in range(51)],rng.choice(['#ead399','#bea16d','#ffedb8']),2)
for j in range(11):
    x=rng.randint(90,207)
    y=rng.randint(14,28)
    line([(x,y),(x+rng.randint(9,29),y+rng.randint(-6,6))],'#1c3936',4)
for x,y in [(212,10),(223,18),(235,10),(207,20),(236,21)]:
    oval(x,y,14,9,'#98d460')
    oval(x+4,y+2,6,5,'#345742')
save('soba')
