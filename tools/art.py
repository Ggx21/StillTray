"""Optional maintainer tool. Draw original StillTray icon and synthetic UI test fixtures.
Run from the repository root with Python and Pillow. No input images are used.
"""
from pathlib import Path
from PIL import Image, ImageDraw
from math import sin, pi, exp
from random import Random

def color(h):
    return tuple(bytes.fromhex(h))

def mix(a, b, t):
    return tuple(round(x+(y-x)*t) for x,y in zip(a,b))

def logo():
    im=Image.new("RGBA",(1024,1024))
    d=ImageDraw.Draw(im)
    d.rounded_rectangle((0,0,1023,1023),248,fill="#146653")
    d.ellipse((558,166,794,402),fill="#ffda85")
    d.polygon([(110,679),(353,286),(572,626),(717,469),(920,794),(186,794)],fill="#9ee0ba")
    d.polygon([(115,735),(362,490),(571,686),(718,592),(927,819),(113,819)],fill="#146653")
    d.polygon([(114,805),(368,576),(556,754),(711,651),(913,835),(114,835)],fill="#fafbf2")
    Path("assets").mkdir(exist_ok=True)
    im.save("assets/StillTray.ico",sizes=[(i,i) for i in (16,20,24,32,40,48,64,128,256)])
    im.resize((128,128),Image.Resampling.LANCZOS).save("assets/logo.png")

palettes = [
    ("499d9f","ffdb9e","fff0b8","104b4b"), ("456587","e6b8af","f9dad3","263962"),
    ("db7057","ffd698","fff0c2","7c3241"), ("78b5c8","efe4c4","fffbd4","175367"),
    ("725483","ffb690","ffd6ae","35294b"), ("adbd87","f8eabb","fff4c8","1e5649"),
    ("ce8a61","ffe8b2","f9f0ce","693441"), ("426582","8db1c6","f7e8b7","152a44"),
    ("d8857d","f9d4af","fff7e2","613e54"), ("4d928a","d8e0c2","ffdf9a","143b45"),
    ("214568","cf858b","ffddb4","161e39"), ("6f9fb4","e9d7be","fff1d6","2d5164"),
]

def scene(index):
    sky, light, sun, dark = map(color,palettes[index])
    rng=Random(901+index)
    w,h=1000,625
    im=Image.new("RGB",(w,h))
    d=ImageDraw.Draw(im)
    for y in range(h):
        d.line((0,y,w,y),fill=mix(sky,light,min(1,y/(h*.68))))
    x,y = rng.randrange(210,790),rng.randrange(100,280)
    if index in (1,7,10):
        for _ in range(65):
            u,v=rng.randrange(w),rng.randrange(210)
            d.ellipse((u,v,u+2,v+2),fill=mix(sky,sun,rng.random()))
    r=rng.randrange(38,91)
    d.ellipse((x-r,y-r,x+r,y+r),fill=sun)
    def pine(u,v,sz,col):
        for j in range(4):
            t=v-sz+j*sz*.17
            rad=sz*(.08+.032*j)
            d.polygon([(u,t),(u-rad,t+.38*sz),(u+rad,t+.38*sz)],fill=col)
        d.line((u,v-.3*sz,u,v),fill=col,width=max(1,int(sz/30)))
    def peaks(j):
        a=rng.random()*6
        b=rng.random()*6
        rough=[0]*w
        for size in [128,64,32,16,8,4,2]:
            knots=[rng.uniform(-1,1) for _ in range(w//size+2)]
            for k in range(w):
                i=k//size
                rough[k]+=size**.73*(knots[i]*(1-(k%size)/size)+knots[i+1]*(k%size)/size)
        return [int(285+65*j+65*sin(k*.005+a)+29*sin(.013*k+b)+rough[k]) for k in range(w)]
    if index in (4,8):
        for j in range(4):
            col=mix(light,dark,.23+j*.23)
            for u in range(-20,w,35+j*9):
                v=rng.randrange(183,411)+j*68
                width=rng.randrange(45,90)
                d.rectangle((u,v,u+width,h),fill=col)
                if rng.random()<.25: d.line((u+20,v-45,u+20,v),fill=col,width=3)
                for k in range(8,width-4,12):
                    for t in range(v+10,h,20):
                        if rng.random()<.22: d.rectangle((u+k,t,u+k+4,t+7),fill=light)
    else:
        for j in range(4):
            col=mix(light,dark,.19+j*.197)
            ys=peaks(j)
            d.polygon([(0,h),*enumerate(ys),(w,h)],fill=col)
            if j==3 and index%3:
                for k in range(0,w,6):
                    pine(k,ys[k]+3,rng.randint(10,65),col)
        if index%3!=1:
            start=425
            for u in range(start,h):
                d.line((0,u,w,u),fill=mix(light,sky,(u-start)/230))
            for _ in range(470):
                u=rng.randrange(-50,w)
                v=rng.randrange(start,h)
                d.line((u,v,u+rng.randrange(7,85),v),fill=mix(light,dark,rng.random()*.35),width=1)
            for _ in range(130):
                v=rng.randrange(start,h)
                u=rng.gauss(x,(v-start)*.3+6)
                d.line((u,v,u+rng.randrange(3,24),v),fill=sun,width=2)
        if index%3==2:
            for p in range(23):
                u=rng.randrange(-25,240)
                pine(u,657,rng.randrange(92,317)-u//3,dark)
        if index%3!=2:
            ys=peaks(3)
            d.polygon([(0,h),*((i,ys[i]+136) for i in range(w)),(w,h)],fill=dark)
    im.resize((800,500),Image.Resampling.LANCZOS).save(f"build/scenes/{index:02}.png")

if __name__=="__main__":
    logo()
    Path("build/scenes").mkdir(parents=True,exist_ok=True)
    for idx in range(len(palettes)):
        scene(idx)
