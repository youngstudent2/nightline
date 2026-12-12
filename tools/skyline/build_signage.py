"""Author the sixteen original lightbox designs used in Metropolis.h.
Python 3 + Pillow, Windows fonts, and DirectXTex. Logical sizes encode panel aspect ratios.
"""
from pathlib import Path
import math
import random
from tempfile import TemporaryDirectory

from PIL import Image, ImageDraw, ImageColor

from texture_build import compress, load_font, options

font_dir = None
size = 1024
atlas = Image.new("RGB", (size * 4, size * 4))
ink = "#07091f"
ice = "#bcf7ff"
teal = "#12dcff"
pink = "#ff216b"
gold = "#ffac40"
pearl = "#fff3da"
rng = random.Random(476)


def panel(w, h, a, b):
    global art, d
    art = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(art)
    a, b = ImageColor.getrgb(a), ImageColor.getrgb(b)
    for y in range(h):
        t = (y / h)**2
        d.line((0, y, w, y), tuple(round((1-t)*i+t*j) for i, j in zip(a, b)))


def emit(idx):
    # Four pixels of safe gutter on each side are excluded by panel UVs.
    atlas.paste(art.resize((size, size), Image.Resampling.LANCZOS),
                (idx % 4 * size, idx // 4 * size))


def title(x, y, txt, px, color, family="impact", anchor="mm"):
    if any(ord(c) > 127 for c in txt):
        family = "NotoSansSC-VF" if family == "impact" else family
    font = load_font(f"{family}.ttf", px, font_dir)
    if "VF" in family:
        font.set_variation_by_axes([850])
    d.text((x,y), txt, fill=color, font=font, anchor=anchor)


def disk(x, y, r, color, stroke=0):
    box = (x-r,y-r,x+r,y+r)
    if stroke:
        d.ellipse(box, outline=color, width=stroke)
    else:
        d.ellipse(box, color)


def star(x, y, r, col, inner=.27, points=4):
    d.polygon([(x+math.cos(i*math.pi/points)*r*k,y+math.sin(i*math.pi/points)*r*k)
               for i in range(2*points) for k in [inner if i%2 else 1]],col)


def barcode(x, y, w, h, c):
    end = x+w
    while x < end:
        ww = rng.choice((1,2,2,3,6,7,11))
        d.rectangle((x,y,x+ww,y+h),c)
        x += ww+rng.randrange(2,7)


def rays(x, y, r, ri, count, col, thick=3):
    for i in range(count):
        t = i*math.tau/count
        co, si = math.cos(t), math.sin(t)
        d.line((x+ri*co,y+ri*si,x+r*co,y+r*si), col, thick)


if __name__ == "__main__":
    opts = options("signage", fonts=True)
    font_dir = opts.font_dir
    # Vertical marques at the edge of the canal; alternate illuminated and dark faces.
    for i,(name,en,clr,base,fg) in enumerate([
        ("星港電機","ASTRO / E",teal,"#082148",ice),
        ("不夜都市","ALL NIGHT",pink,"#400825",pearl),
        ("無限軌道","ORBITAL",gold,"#2b100e",gold),
        ("極光運輸","AURORA",ice,"#0d2079",teal),
        ("東雲銀行","SHINONOME","#ff5538","#451528",pearl),
        ("月面通信","LUNA / TX","#aa56ff","#16092e","#ffbaff")]):
        panel(480,1920,ink,base)
        d.rectangle((18,18,461,1901),outline=clr,width=7)
        d.rectangle((31,31,448,448),fill=clr)
        disk(240,240,170,ink)
        if i%3 == 0:
            for k in range(3):
                d.polygon([(110,205+59*k),(370,130+59*k),(335,188+59*k),(110,230+59*k)],clr)
        elif i%3 == 1:
            star(240,240,157,clr,.52,8)
            disk(240,240,57,ink)
        else:
            rays(240,240,142,103,48,clr,6)
            disk(228,229,90,clr)
            disk(188,199,69,ink)
        for j,c in enumerate(name):
            title(240,620+307*j,c,292,fg)
        title(240,1770,en,60,clr,"arialbd")
        barcode(80,1831,312,42,clr)
        emit(i)

    for i,(name,tag,fg,accent,bg) in enumerate([
        ("HORIZON", "天際運輸", ice, teal, "#03467b"),
        ("FUSION", "核芯動力",pearl, pink, "#70102e"),
        ("SKYLINK","空中快線", ink, "#64162e", "#ff8124"),
        ("PRISM","光譜工業",ice, "#aa64ff", "#0c1240"),
        ("RADIANT","光子技研",ink, ink, teal),
    ]):
        panel(1920,600,bg,ink if fg!=ink else pearl)
        for k in range(17):
            x = 930+65*k
            d.polygon([(x,29),(x+32,29),(x-190,570),(x-220,570)],bg)
        for k in range(3):
            x = 58+110*k
            y = 300+60*((k+i)%3-1)
            d.polygon([(x,y+121),(x+74,y+121),(x+192,y-145),(x+121,y-145)],accent)
        title(520,250,name,259,fg,anchor="lm")
        title(530,492,tag,96,fg,anchor="lm")
        d.line((992,450,1815,450),accent,8)
        title(1815,513,f"PACIFIC   /   TIER 0{i+1}        +   +   +",49,fg,"consolab","rm")
        emit(6+i)

    # Tide / Orbital freighter service. Draw the sea and a striped solar disk.
    panel(1100,1100,"#160741","#d5286c")
    for _ in range(136):
        disk(rng.randrange(45,1055),rng.randrange(30,680),rng.randrange(1,4),ice)
    for y in range(163,721):
        if y > 389 and y % 41 < (y-364)/14: continue
        x = math.sqrt(313**2-(y-476)**2)
        d.line((550-x,y,550+x,y),(255,226-(y-163)//3,109))
    for y in range(653,1100,37):
        path = [(x, y+19*math.sin(x/48+y/63)) for x in range(0,1100,3)]
        d.polygon(path+[(1100,1100),(0,1100)],ink)
        d.line(path,teal if y<769 else "#055999",6)
    star(890,295,80,ice)
    title(550,864,"潮  汐",175,ice)
    title(550,1014,"T I D E   /   L I N E",53,pearl,"arialbd")
    emit(11)

    # A perimeter of warm lamps and a fan of enamel wings.
    panel(1100,1100,ink,"#441847")
    for r in (510,472,442):
        disk(550,550,r,gold,8)
    rays(550,550,463,450,176,gold,5)
    for s in (-1,1):
        for k in range(5):
            x = 550+s*(387-k*43)
            y = 270+81*k
            d.polygon([(550,452+58*k),(x,y),(x-s*42,y+87),(550,505+58*k)],pink if k%2 else gold)
    disk(550,570,126,ink)
    star(550,570,138,pearl)
    title(550,825,"A E R O",79,gold,"arialbd")
    emit(12)

    panel(1100,1100,"#08274e",ink)
    rays(550,550,500,416,120,teal,11)
    disk(550,550,390,teal,6)
    disk(550,550,330,"#212b6a")
    for edge in range(8):
        t = edge*math.pi/4
        def pt(a,r):
            return (550+math.cos(a)*r,550+math.sin(a)*r)
        d.polygon([pt(t,371),pt(t+0.7,230),pt(t+1,77),pt(t+0.03,184)],ice if edge%2 else teal)
    disk(550,550,61,ice)
    emit(13)

    # Night noodle bar. Simple bowl emblem with rising steam.
    panel(1100,1100,"#3d0818",ink)
    d.rounded_rectangle((35,35,1065,1065),95,outline=pink,width=20)
    d.rounded_rectangle((67,67,1033,1033),73,outline=gold,width=5)
    for i in range(3):
        d.line([(439+i*115+15*math.sin(k/29),131+k) for k in range(222)],gold,24)
    d.pieslice((237,157,863,667),0,180,pink)
    d.rectangle((208,401,892,444),pearl)
    d.rectangle((410,636,690,693),pink)
    title(550,847,"深夜食堂",187,pearl)
    emit(14)

    panel(1100,1100,"#11103c","#7213b5")
    for i in range(31):
        r = i*12
        d.ellipse((550-r,123,550+r,789),outline=ice if i%6==0 else "#e745ff",width=7)
    for i in range(22):
        y = i*30+133
        x = math.sqrt(333**2-(y-456)**2)
        d.line((550-x,y,550+x,y),teal,4)
    star(838,302,129,pearl)
    title(550,925,"V O Y A G E",116,ice,"arialbd")
    emit(15)

    if opts.preview:
        atlas.save(opts.out / "skyline_atlas.png")
    else:
        with TemporaryDirectory() as tmp:
            src = Path(tmp) / "skyline_atlas.png"
            atlas.save(src)
            compress(opts, [src])
