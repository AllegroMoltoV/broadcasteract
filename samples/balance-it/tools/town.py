# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw an evening shopping street in the style of a mid-century travel print."""
import math

def paint(box,oval,poly,line,save):
    def bowl(x,y,s,c):
        oval(x-20*s,y,40*s,21*s,c)
        box(x-22*s,y,44*s,4*s,c,2*s)
        box(x-9*s,y+19*s,18*s,3*s,c)
        for i in (-9,0,9):
            line([(x+(i+t)*s,y+h*s) for t,h in [(0,-4),(2,-9),(-2,-14),(0,-19)]],c,2)
    dark='#382d39'
    dusk='#69404a'
    roof='#403742'
    cream='#ffdea1'
    red='#bb3927'
    pale='#efa269'
    stops=[(0,(81,99,134)),(128,(211,126,117)),(255,(255,183,106)),(380,(255,222,146))]
    for (a,lo),(b,hi) in zip(stops,stops[1:]):
        for y in range(a,b):
            box(0,y,960,1,tuple(round(u+(v-u)*(y-a)/(b-a)) for u,v in zip(lo,hi)))
    oval(633,167,127,127,'#ffedb1')
    for x,y,w in [(14,92,180),(122,136,154),(302,91,85),(653,123,148),(711,213,153),(560,256,112),(142,227,213)]:
        for dx,dy,s in [(0,0,1),(.4,-5,.35),(.6,8,.52),(-.12,6,.39)]:
            poly([(x+w*dx,y+dy),(x+w*(dx+s*.65),y+dy-3),(x+w*(dx+s),y+dy),(x+w*(dx+s*.24),y+dy+2)],'#ffc284')
    # Distant hillside, broadcast tower and chimney stacks.
    for i,c in enumerate(['#da8060','#ad5953']):
        poly([(0,420)]+[(x,320+26*i+26*math.sin(.018*x+i)+6*math.sin(x/9)) for x in range(0,965,5)]+[(960,420)],c)
    x=695
    for a in (-1,1):
        line([(x,157),(x+4*a,217),(x+12*a,282),(x+39*a,358)],dusk,3)
        line([(x+10*a,285),(x-25*a,334)],dusk,3)
        line([(x+5*a,231),(x-11*a,277)],dusk,2)
        line([(x+6*a,254),(x-7*a,232)],dusk,2)
    for y,w in [(212,14),(218,12),(248,16),(269,23),(276,39),(284,34),(306,40)]:
        box(x-w/2,y,w,4,dusk)
    oval(x-2,155,5,5,cream)
    for x in [279,316,757]:
        box(x,258,10,110,dusk)
        for y in range(265,320,19): box(x,y,10,7,pale)
    box(0,351,960,189,'#895353')
    for x in range(0,960,52):
        y=351+int(12*math.sin(x))
        box(x,y,52,66,dusk)
        poly([(x-5,y),(x+9,y-17),(x+45,y-17),(x+57,y)],roof)
        for i in range(5): box(x+4+9*i,y+8,6,13,pale)
    poly([(0,540),(425,398),(535,398),(960,540)],'#b7735a')
    poly([(171,540),(457,399),(501,399),(737,540)],'#db905c')
    for x,y,w in [(269,499,65),(346,463,74),(575,470,60),(525,443,30),(410,421,32)]:
        box(x,y,w,2,pale)
    # Power distribution poles, ceramic insulators, sagging lines.
    def pole(x,y,s):
        box(x-5*s,y,10*s,400-y,dark)
        box(x-4*s,y,2*s,394-y,'#946253')
        for h in (y+13*s,y+49*s):
            box(x-42*s,h,84*s,5*s,dark)
            for dx in (-36,-22,22,36):
                box(x+(dx-2)*s,h-9*s,5*s,9*s,dark)
                oval(x+(dx-3)*s,h-11*s,7*s,6*s,'#a67d68')
        box(x-19*s,y+65*s,16*s,34*s,dark)
        for i in range(3): box(x-17*s,y+(68+i*5)*s,13*s,2*s,dusk)
    for x,y,s in [(314,250,.43),(735,247,.46),(199,75,1),(820,47,1.14)]:
        pole(x,y,s)
    def wire(a,b,c,h,sag,w=1):
        line([(a+(c-a)*i/64,b+(h-b)*i/64+sag*i*(64-i)/1024) for i in range(65)],dark,w)
    for j in range(3):
        wire(-10,16+j*19,163+j*14,79,24)
        wire(163+j*14,79,299+j*7,253,21)
        wire(861-j*16,52,750-j*7,249,19)
        wire(861-j*16,52,966,-10+j*23,19)
    wire(-10,107,199,127,18,2)
    wire(199,127,314,270,27)
    wire(780,52,105,-48,49)
    wire(780,58,105,-42,51)
    wire(960,93,820,103,12,2)
    for x in [114,128,142]:
        line([(x-5,137),(x-3,133),(x+1,136),(x+5,132)],dark,2)
    # Recessed storefronts.
    for x,y,w in [(232,301,99),(659,325,96),(709,279,130),(146,236,131)]:
        box(x,y,w,435-y,roof)
        box(x+4,y+10,w-8,28,'#dfae76')
        for a in range(x+7,x+w-10,14):
            box(a,y+50,11,380-y,'#bf6747')
            box(a,y+62,10,28,cream)
        box(x-5,y+42,w+10,11,dark)
        for j in range(x+9,x+w-10,12):
            box(j,y+10,3,28,roof)
    # Cedar lattice, tiled canopy and split indigo curtain.
    box(0,153,171,322,'#703e35')
    for x in range(0,174,10):
        box(x,154,3,314,dark)
    box(0,175,157,68,dark)
    box(0,179,153,60,'#eac082')
    bowl(76,206,1,dark)
    for x in (8,107):
        for y in (203,211): box(x,y,36,3,dark)
    for x in range(2,160,26):
        box(x,298,22,147,'#f49a51')
        for i in range(3): box(x+6*i,302,2,141,dusk)
    for y in [371,411,445,457]: box(0,y,167,5,dark)
    for x in (0,53,106):
        box(x,273,51,75,'#263e50',3)
        box(x,341,51,2,'#b6a37f')
        oval(x+14,298,24,24,cream)
        oval(x+17,301,18,18,'#263e50')
    for x,y,w in [(0,137,178),(0,243,184),(789,182,182)]:
        poly([(x,y),(x+w-17,y),(x+w,y+30),(x-11,y+30)],roof)
        for i in range(x,x+w-9,10):
            line([(i,y),(i-8,y+25)],'#78616a',3)
            oval(i-11,y+23,11,8,dark)
        box(x-10,y+29,w+11,6,dark)
    # Oversized red chochin and enamel shop sign.
    box(161,263,4,47,dark)
    box(149,293,28,93,dark,5)
    oval(132,300,62,79,dark)
    oval(135,302,56,74,red)
    oval(140,303,43,72,'#f5592c')
    for y in range(310,370,6): box(142,y,42,1,'#b93225')
    oval(150,326,26,26,cream)
    oval(155,331,16,16,red)
    box(793,168,167,306,dark)
    box(802,181,158,54,red)
    bowl(880,206,1,cream)
    for x in (810,914):
        for y in (203,211): box(x,y,34,3,cream)
    for x in range(808,960,29):
        box(x,273,23,144,pale)
        box(x+9,278,3,137,dusk)
    for y in [336,396,415]: box(800,y,160,5,roof)
    for i in range(9):
        x=770+24*i
        c=cream if i%2 else red
        poly([(x+23,238),(x+47,238),(x+24,281),(x,281)],c)
        box(x,276,24,17,c,6)
    box(748,126,56,142,dark,8)
    box(752,130,48,134,'#ffe29c',5)
    for y in (157,197,237):
        poly([(776,y-15),(790,y),(776,y+15),(762,y)],red)
        oval(772,y-4,8,8,cream)
    # Cast iron pillar box.
    oval(791,497,126,16,'#673b42')
    box(836,364,45,136,dark,8)
    box(840,375,37,118,red,4)
    box(844,384,6,104,'#e9683c')
    box(825,365,67,84,dark,11)
    box(829,368,59,76,'#ce3923',9)
    box(835,374,10,64,'#f15a2d',4)
    oval(819,344,79,45,dark)
    oval(823,348,71,37,red)
    box(817,368,83,10,dark,4)
    box(821,368,75,6,'#ec5131',3)
    box(835,383,46,10,dark,3)
    box(844,405,29,20,cream,2)
    line([(845,406),(858,416),(872,406)],red,2)
    box(826,488,65,12,dark,5)
    # Wooden sandwich board and shop shadow.
    oval(45,505,183,19,'#663b42')
    poly([(95,511),(126,393),(184,393),(207,511)],dark)
    poly([(104,496),(130,400),(182,400),(159,496)],'#ebc88c')
    bowl(148,437,.65,dark)
    for y in (462,470,478): box(125-(y-462)/4,y,32,3,dark)
    save('town')
