"""Original lightboxes for Nightline's waterfront shopping district.

    python tools/skyline/build_market.py

Requires Pillow, numpy, Windows fonts, and the project's texconv. All art is
generated at the *printed* aspect ratio. UVs fit in an 8 by 8 atlas. The
renderer starts these panels at picture ID 16. No external images are used.
"""
import math
from functools import lru_cache
from pathlib import Path
import random
from tempfile import TemporaryDirectory

from PIL import Image, ImageDraw, ImageFilter, ImageColor
import numpy as np

from texture_build import compress, load_font, options

font_dir = None
N = 512
R = Image.Resampling.LANCZOS
PI = math.pi
SEED = 778376
rng = random.Random(SEED)
atlas = Image.new("RGB", (8 * N, 8 * N))
W, H = 600, 600
INK, WHITE = "#0c132f", "#fff4d6"
AQUA, RED, GOLD, LEAF = "#23efda", "#ed233d", "#ffbf39", "#199957"
bold, serif, kai = "NotoSansSC-VF", "NotoSerifSC-VF", "simkai"
roman, condensed, italic, vogue = "arialbd", "impact", "arialbi", "georgiab"
shop = [
    # fascia, english, feature dish, selling line, price/tag, dark, light, accent, secondary
    ("港湾大排档","HARBOUR GRILL","香辣膏蟹","每日到港  ·  活鲜现炒","68","#631128","#fff1ad","#ff483b","#ffba31"),
    ("陆记烧烤","SMOKE & FIRE","炭烤肉串","小火慢烤  ·  一打十二串","36","#251426","#ffc73b","#fc5420","#ffefe0"),
    ("阿海鱼丸","AH HOI","手打鱼丸","鲜汤熬足八小时","18","#073753","#fff6d9","#fe7828","#40e0d9"),
    ("满福面馆","MAN FU","牛肉汤面","现拉细面  ·  秘制红汤","26","#761d18","#fff1b8","#fb3b29","#ffb12d"),
    ("潮汐茶铺","TIDAL TEA","茉莉青茶","手采新茶  ·  每日现泡","16","#105448","#faffc3","#b3eb60","#45d4b3"),
    ("凌晨便利店","AFTER HOURS","气泡汽水","第二罐半价","08","#004650","#f4ffed","#fa7828","#29d2a6"),
    ("红帆火锅","RED SAIL","麻辣锅底","古法熬制  ·  鲜切肥牛","58","#4c101d","#fff3b7","#ef1633","#ff9e2d"),
    ("蒸笼点心","BAMBOO","灌汤小笼","手工捏制  ·  趁热吃","22","#703314","#ffecd0","#ffa723","#f6502b"),
    ("环岛药房","ISLAND CARE","深夜药房","夜间服务窗口开放","24H","#035045","#f7ffe9","#28d9a6","#a6ec3d"),
    ("闪修车行","FLASH AUTO","极速快修","轮胎更换  ·  夜间补给","OPEN","#171331","#ffdd41","#ff6315","#f9f4ea"),
    ("云朵洗衣","CLOUD WASH","自助洗衣","洗烘一体  ·  随到随洗","24H","#11346a","#fbf4e8","#27e8f0","#367fff"),
    ("蓝调唱片","BLUE NOTEWAVE","海岸爵士","每周五晚  ·  黑胶试听会","LIVE","#111859","#ffeb66","#477bff","#ff3f78"),
    ("桃花甜品","MOMO","草莓奶油","手作奶油  ·  当季鲜果","32","#6c1642","#fff2e8","#ff77ab","#ffcc49"),
    ("渔灯寿司","FISHERMAN","炙烧寿司","深海直送  ·  师傅手握","46","#132442","#ffeec5","#ed363c","#76cbcf"),
    ("星港咖啡","PORT COFFEE","冰酿拿铁","每日限量  ·  自家烘焙","28","#073937","#fff0c3","#e8a34f","#40c699"),
    ("四季鲜果","SUN RIPE","鲜榨果汁","当季水果  ·  现切现榨","12","#154c32","#fcfbb0","#fead16","#a6de24"),
]

def rgb(c):
    return ImageColor.getrgb(c) if isinstance(c,str) else c

def mix(a,b,t):
    return tuple(round(x+(y-x)*t) for x,y in zip(rgb(a),rgb(b)))

def setpage(pic):
    global page, draw, W, H
    page=pic
    draw=ImageDraw.Draw(pic)
    W,H=page.size

def panel(w,h,a,b=None):
    out=Image.new("RGB",(w,h),a)
    setpage(out)
    if b:
        for y in range(h):
            draw.line((0,y,w,y),mix(a,b,y/(h-1)))

def line(p,c,w=5):
    draw.line(p, fill=c,width=w,joint="curve")

def poly(p,c,edge=None,t=4):
    draw.polygon(p,fill=c)
    if edge: line(p+[p[0]],edge,t)

def rect(x,y,w,h,c,e=None,t=3,r=0):
    draw.rounded_rectangle((x,y,x+w,y+h), radius=r, fill=c,outline=e,width=t)

def oval(x,y,w,h,c,e=None,t=3):
    draw.ellipse((x-w,y-h,x+w,y+h),fill=c,outline=e,width=t)

def dot(x,y,r,c,e=None,t=3):
    oval(x,y,r,r,c,e,t)

def arc(x,y,w,h,a,b,c,t):
    draw.arc((x-w,y-h,x+w,y+h),start=a,end=b, fill=c,width=t)

def bez(p,*rest,n=30):
    """Cubic spline. Three points per segment, starting at p."""
    out=[p]
    x,y=p
    for i in range(0,len(rest),3):
        (a,b),(c,d),(u,v)=rest[i:i+3]
        for j in range(1,n+1):
            s=j/n
            f=1-s
            out.append((x*f**3+3*a*f*f*s+3*c*f*s*s+u*s**3, y*f**3+3*b*f*f*s+3*d*f*s*s+v*s**3))
        x,y=u,v
    return out

def star(x,y,r,c,inner=.3,n=4,a=-PI/2):
    poly([(x+r*k*math.cos(a+i*PI/n),y+r*k*math.sin(a+i*PI/n))
          for i in range(2*n) for k in [inner if i%2 else 1]], c)

def rays(x,y,a,b,n,c,t=4,angle=0):
    for i in range(n):
        theta=i*math.tau/n+angle
        co,si=math.cos(theta),math.sin(theta)
        line([(x+co*a,y+si*a),(x+co*b,y+si*b)],c,t)

@lru_cache(None)
def font(f,px):
    result=load_font(f"{f}.ttf", px, font_dir)
    if f.endswith("VF"): result.set_variation_by_axes([880])
    return result

def text(x,y,msg,w,h,c,f=bold,angle=0,edge=None,sw=0):
    # Optical bounds independent of ascenders, font baseline and vertical metrics.
    face=font(f,max(92,min(h*2,400)))
    bounds=face.getbbox(msg,stroke_width=sw)
    patch=Image.new("RGBA",(bounds[2]-bounds[0]+8,bounds[3]-bounds[1]+8))
    ImageDraw.Draw(patch).text((4-bounds[0],4-bounds[1]),msg,font=face,fill=c,
                  stroke_fill=edge,stroke_width=sw)
    patch=patch.crop(patch.getbbox()).resize((int(w),int(h)),R)
    if angle:
        patch=patch.rotate(angle,resample=Image.Resampling.BICUBIC,expand=True)
    page.paste(patch,(int(x-patch.width/2),int(y-patch.height/2)),patch)

def sprite(src,x,y,w,angle=0,shade=False):
    patch=src.resize((int(w),int(w*src.height/src.width)),R)
    if angle: patch=patch.rotate(angle,resample=Image.Resampling.BICUBIC,expand=True)
    x,y=int(x-patch.width/2),int(y-patch.height/2)
    if shade:
        mask=patch.getchannel('A').filter(ImageFilter.GaussianBlur(3)).point(lambda x:int(x*.42))
        page.paste(INK,(x+8,y+14,x+8+patch.width,y+14+patch.height),mask)
    page.paste(patch,(x,y),patch)

def fade_caption(start,end,col=INK):
    """Fade a busy background behind type at either end of a print."""
    row=np.arange(H,dtype=np.float32)
    mask=np.clip((row-start)/(end-start),0,1)
    mask=Image.fromarray((mask[:,None]*225).astype(np.uint8)).resize((W,H))
    page.paste(col,(0,0,W,H),mask)

def finish(idx):
    # Eight texels bleed on each side, corresponding to 0.002 in UV space.
    # Extend the actual edge colours through the guard, including at corners.
    tiny=page.resize((N-16,N-16),R)
    border=np.pad(np.asarray(tiny),((8,8),(8,8),(0,0)),mode='edge')
    atlas.paste(Image.fromarray(border),((idx%8)*N,(idx//8)*N))
    previews[idx]=page.resize((400,int(400*H/W)),R)

def steam(x,y,dx=44):
    for i in range(3):
        a=x+(i-1)*dx
        line(bez((a,y),(a+38,y-39),(a-40,y-72),(a,y-110)),WHITE,10)

def leaf(x,y,col,n=1):
    poly(bez((x,y),(x-50*n,y-30),(x-61*n,y-87),(x-107*n,y-87),
             (x-101*n,y-18),(x-43*n,y+12),(x,y)),col)
    line([(x,y),(x-76*n,y-57)],WHITE,3)

def bowl(a,b):
    oval(300,476,118,38,a,INK,8)
    poly(bez((64,275),(73,561),(527,561),(536,275)),b,INK,9)
    arc(300,270,223,219,30,148,a,25)
    oval(300,281,241,98,WHITE,INK,9)
    oval(300,285,220,76,a)
    for i in range(10):
        x=110+40*i
        y=295+63*math.sqrt(1-((x-300)/213)**2)
        line([(x,y),(x+10,y+8)],WHITE,6)

def berry(x,y,r=65):
    poly(bez((x,y+r),(x-1.55*r,y-.1*r),(x-1.02*r,y-1.2*r),(x,y-.78*r),
             (x+1.02*r,y-1.2*r),(x+1.55*r,y-.1*r),(x,y+r)),RED,"#921335",5)
    for yy in range(3):
        for j in range(3-yy):
            oval(x+(j-(2-yy)/2)*r*.48,y+(yy-1)*r*.43,r*.041,r*.078,GOLD)
    star(x,y-.67*r,r*.53,LEAF,.37,6)

def icon(idx):
    """Draw each shop's identifying dish or service at a common illustration scale."""
    setpage(Image.new("RGBA",(600,600)))
    dark,light,accent,other=shop[idx][-4:]
    if idx==0:  # Pepper crab
        for sign in (1,-1):
            for k in range(4):
                x,y=300+sign*(216-10*k),225+56*k
                path=[(300+sign*107,y+60),(x,y),(x+sign*52,y+95)]
                line(path,INK,41);line(path,RED,28);line(path,GOLD,7)
            x=300+sign*192
            line([(x,154),(x-32*sign,256)],RED,38)
            poly(bez((x,208),(x+105*sign,190),(x+106*sign,71),(x,43),
                     (x+35*sign,99),(x+9*sign,120),(x+4*sign,127))+
                 bez((x+4*sign,127),(x-7*sign,115),(x-42*sign,70),(x-32*sign,46),
                     (x-128*sign,141),(x-47*sign,216),(x,208)),accent,INK,8)
            arc(x,135,62,69,-40,98,GOLD,10)
        oval(300,335,184,141,RED,INK,11)
        oval(300,305,156,110,accent)
        arc(300,314,141,96,191,302,GOLD,19)
        arc(300,321,152,121,32,135,"#fa8628",19)
        for x in (235,365):
            dot(x,196,36,WHITE,INK,7);dot(x-6,196,18,INK)
        for x in (264,300,336): dot(x,271,9,GOLD)
        arc(300,318,59,34,12,170,dark,9)
        for k in range(4): line([(223,478+k*17),(375,478+k*17)],GOLD,6)
    elif idx==1:  # Flame-grilled skewers
        poly(bez((301,534),(113,540),(68,371),(131,245),
                 (136,345),(207,377),(202,276),
                 (163,147),(299,175),(257,48),
                 (414,110),(311,269),(418,251),
                 (466,230),(414,114),(412,115),
                 (592,302),(532,513),(301,534)),RED,INK,8)
        poly(bez((274,514),(159,476),(247,372),(257,260),
                 (270,379),(359,232),(354,172),
                 (504,448),(436,521),(274,514)),GOLD)
        for i in range(2):
            for j in range(4):
                x=167+126*i+51*j
                y=419-91*j+45*i
                if j==0: line([(x-63,y+116),(x+176,y-319)],WHITE,14)
                cr=("#e94b17","#ef9920","#65ad47","#cf3228")[(j+i)%4]
                rect(x-43,y-44,92,81,cr,INK,6,18)
                line([(x-36,y-20),(x+23,y+24)],dark,9)
                line([(x-8,y-31),(x+31,y-2)],WHITE,6)
    elif idx in (2,3):
        bowl("#f4b653" if idx==2 else "#b52917",other if idx==2 else RED)
        if idx==2:
            steam(323,146)
            for x,y in [(165,216),(380,207),(283,160),(425,279),(234,266),(345,318)]:
                dot(x,y,56,"#eca151",INK,5); dot(x-3,y-9,47,light);dot(x-18,y-30,9,"#ffffff")
            for i in range(17):
                x,y=rng.randint(160,418),rng.randint(202,303)
                line([(x,y),(x+16,y+5)],LEAF,8)
            leaf(155,227,LEAF)
        else:
            for x in range(148,378,23):
                line(bez((x-47,288),(x+16,194),(x+86,356),(x+139,255)),GOLD,15)
            for x in range(201,337,17):
                line(bez((x,151),(x+48,217),(x-32,210),(x+16,285)),light,12)
            for dy in (0,21):
                line([(171,159+dy),(535,50+dy)],INK,25)
                line([(178,157+dy),(529,50+dy)],other,12)
            oval(402,236,74,58,WHITE,INK,5);dot(402,239,37,"#ff9920")
            for x in (150,197):
                oval(x,257,42,61,"#e66c31",dark,7)
                arc(x,257,30,42,0,305,WHITE,8)
            for x in (193,277,341):line([(x,307),(x+26,317)],LEAF,9)
    elif idx==4:
        line([(323,301),(416,45)],INK,43);line([(323,301),(416,45)],light,22)
        poly([(135,164),(465,164),(415,519),(187,519)],light,INK,10)
        poly([(153,250),(447,250),(407,482),(193,482)],"#74cc59")
        for x in range(213,412,48):
            dot(x,450-(x%11)*3,18,dark)
        dot(300,328,89,dark)
        leaf(300,327,accent);leaf(299,355,other,-1)
        rect(112,147,376,41,other,INK,7,15)
        line([(184,229),(205,361)],WHITE,17)
        leaf(219,141,accent);leaf(241,141,other,-1)
    elif idx==5:
        rect(156,67,288,458,accent,INK,12,56)
        for x in range(169,432):
            line([(x,119),(x,488)],mix(other,"#096a72",((x-254)/190)**2 if x>254 else .12),1)
        oval(300,90,135,29,"#bce7e0",INK,8)
        oval(276,90,46,13,dark)
        arc(300,494,141,32,0,180,light,8)
        dot(300,287,108,light);dot(300,287,94,accent)
        star(293,258,86,dark,.47,5)
        text(299,369,"POP!",177,64,WHITE,italic,9,edge=dark,sw=8)
        line([(182,151),(182,418)],WHITE,8)
        for x,y in [(121,360),(79,243),(128,106),(482,326),(504,395),(495,152),(531,221)]:
            dot(x,y,18,None,light,6)
    elif idx==6:
        for x in (74,526):dot(x,259,52,None,GOLD,27)
        oval(300,455,152,69,dark,GOLD,8)
        for x in (212,300,388):star(x,458,43,accent,.41,6)
        poly(bez((69,261),(125,475),(475,475),(531,261)),accent,INK,10)
        oval(300,246,241,103,other,INK,9)
        oval(300,241,210,78,RED)
        for k in range(44):
            a=rng.uniform(0,6.28);r=rng.uniform(.5,1)
            dot(300+r*191*math.cos(a),242+r*69*math.sin(a),rng.randint(4,12),rng.choice([dark,GOLD,LEAF]))
        poly([(244,68),(356,68),(384,264),(211,264)],"#ffca62",INK,8)
        oval(300,258,88,20,GOLD)
        oval(300,64,66,19,dark,other,9)
        for x in range(241,351,23):line([(x,246),((x-300)*.65+300,89)],"#da6325",11)
        arc(300,265,207,134,42,139,GOLD,8)
    elif idx==7:
        steam(314,146)
        oval(300,416,226,106,"#e89337",INK,9)
        rect(74,282,452,132,"#e89337")
        for i in range(8):line([(93+58*i,304),(93+58*i,455+(4-abs(4-i))*14)],dark,8)
        oval(300,278,226,117,dark,GOLD,15)
        for x,y in ((194,194),(367,185),(424,276),(272,279),(161,276)):
            poly(bez((x,y-80),(x+103,y-33),(x+111,y+57),(x,y+62),
                     (x-110,y+64),(x-91,y-20),(x,y-80)),light,dark,6)
            for a in (-1,1):
                for i in range(2):
                    line(bez((x,y-66),(x+(29*i+11)*a,y-36),(x+(29*i+15)*a,y-24),
                             (x+(24*i+17)*a,y+15)),"#e29045",5)
        for y in (272,312,368):arc(300,y,235,126,0,180,other,8)
    elif idx==8:
        poly([(218,71),(381,71),(381,220),(531,220),(531,379),(381,379),
              (381,528),(218,528),(218,379),(69,379),(69,220),(218,220)],light,dark,9)
        dot(300,300,108,accent,dark,10)
        line([(343,260),(264,337)],dark,75)
        for x,y,c in [(343,260,light),(264,337,"#ffe02a")]:
            dot(x,y,29,c)
            line([(x,y),((x-300)*.1+300,(y-300)*.1+300)],c,58)
        for x,y,r in ((95,111,32),(468,128,45),(104,481,39),(483,467,27)):
            star(x,y,r,other)
    elif idx==9:
        dot(309,300,205,INK,light,13)
        rays(309,300,178,198,38,light,10,.1)
        dot(309,300,157,"#3f4b67",WHITE,15)
        for i in range(5):
            a=i*PI*.4
            line([(309,300),(309+144*math.cos(a),300+144*math.sin(a))],WHITE,28)
        line([(169,456),(427,148)],dark,101);line([(169,456),(427,148)],accent,59)
        dot(163,455,66,other,INK,11);dot(163,455,26,INK)
        arc(431,156,82,82,-19,252,INK,59);arc(431,156,82,82,-15,249,other,37)
        star(99,130,62,light)
    elif idx==10:
        rect(117,64,366,474,light,INK,11,44)
        rect(129,72,344,85,other,INK,5,26)
        dot(416,116,24,light);rect(159,101,85,23,dark,r=6)
        dot(300,339,146,other,dark,10)
        dot(300,339,117,dark,light,10)
        poly(bez((196,324),(275,394),(291,252),(403,328),
                 (414,483),(185,484),(196,324)),accent)
        arc(303,346,82,79,204,275,light,12)
        for x,y,r in ((456,352,52),(492,211,29),(518,124,55),(121,433,72),(79,323,31)):
            dot(x,y,r,other,light,7);arc(x,y,r*.65,r*.65,189,257,light,5)
    elif idx==11:
        dot(283,308,232,"#0b092b",light,7)
        for r in range(115,224,8):dot(283,308,r,None,"#425baf",2)
        for a in (29,184,249):
            for r in range(116,226,9):arc(283,308,r,r,a,a+39,light,3)
        dot(283,308,93,other);dot(283,308,73,light)
        dot(283,308,37,accent);dot(283,308,14,dark)
        dot(498,111,57,light,INK,7);dot(498,111,25,dark)
        line([(498,111),(498,351),(424,429)],INK,39)
        line([(498,111),(498,351),(424,429)],light,17)
        line([(443,406),(397,459)],other,37)
        star(140,144,55,light)
    elif idx==12:
        oval(295,435,244,79,"#cc498b",WHITE,12)
        poly([(114,242),(463,210),(505,403),(176,468),(109,411)],"#f9a96a",dark,10)
        for y,c in ((323,RED),(355,WHITE),(394,WHITE)):
            poly([(116,y-37),(480,y-68),(491,y-36),(173,y+30),(116,y-6)],c,dark,5)
        poly([(104,218),(405,105),(481,223),(170,299),(104,273)],light,dark,10)
        line([(172,291),(180,462)],dark,6)
        for x,y,r in ((203,182,47),(298,147,45),(396,124,60),(360,212,46)):
            dot(x,y+23,r+11,WHITE,dark,5);berry(x,y,r)
        for x,y in ((519,212),(77,126),(266,65)):star(x,y,36,other)
    elif idx==13:
        poly([(33,292),(417,147),(559,310),(162,466)],INK,WHITE,8)
        for x,y in ((196,262),(345,209),(270,364),(420,305)):
            rect(x-82,y-38,162,84,WHITE,dark,6,38)
            for j in range(12):
                a,b=x+rng.randint(-64,64),y+rng.randint(0,33)
                oval(a,b,6,3,"#eab989")
            # Salmon and its diagonal stripes.
            poly(bez((x-95,y-19),(x-89,y-109),(x+90,y-114),(x+93,y-34),
                     (x+18,y-24),(x-39,y-12),(x-95,y-19)),"#ff6439",dark,6)
            for j in range(-60,44,30):
                line([(x+j,y-62+abs(j)*.31),(x+j+23,y-31)],WHITE,8)
        line([(209,512),(566,367)],GOLD,10)
        line([(247,542),(568,387)],GOLD,10)
    elif idx==14:
        steam(264,139)
        oval(298,435,245,75,light,dark,8)
        oval(290,428,191,42,accent)
        arc(430,292,104,99,-117,105,light,35)
        poly(bez((90,218),(95,534),(417,535),(442,218)),light,INK,9)
        arc(253,218,152,210,47,154,accent,18)
        oval(266,216,179,71,WHITE,INK,7);oval(266,216,157,57,"#6d2f27")
        for i in range(6):
            r=58-i*8
            arc(259,216+i*7,r*2,r,5,175,"#ffce82",6)
        line([(259,172),(259,253)],WHITE,7)
        for x,y in ((412,476),(481,423)):
            oval(x,y,38,24,dark,accent,6)
            line(bez((x-28,y),(x-5,y-26),(x,y+25),(x+27,y)),accent,5)
    else:
        leaf(259,210,LEAF);leaf(318,180,other,-1)
        dot(253,281,160,accent,dark,9)
        dot(217,245,84,"#ffca44")
        dot(385,346,147,accent,dark,8)
        dot(385,346,126,light);dot(385,346,111,"#ff6d2c")
        rays(385,346,0,119,9,light,9);dot(385,346,20,light)
        for x,y in ((181,397),(131,308),(266,437)):berry(x,y,63)
    return page

def fascia(i,s,food):
    name,en,prod,sub,tag,bg,fg,ink,alt=s
    w,h=1536,384
    if i in (0,2,6,7,13):
        # Traditional painted characters, wavy rockers and a pair of auspicious seals.
        a,b=(bg,mix(bg,ink,.73)) if i!=2 else (bg,"#009caa")
        panel(w,h,b,a)
        for x in range(0,w+1,116):
            for j in range(4):
                arc(x+58*(j%2),h+20-j*19,54,28,180,360,mix(bg,fg,.42),5)
        for j in range(2):
            rect(28+9*j,16+9*j,w-56-18*j,h-32-18*j,None,fg,8-5*j)
        sprite(food,198,187,338)
        text(889,198,name,1050,228,INK,serif if i%2 else kai,edge=INK,sw=6)
        text(884,188,name,1050,228,fg,serif if i%2 else kai,edge=fg,sw=5)
        rect(1433,79,60,204,fg,r=8)
        for j,ch in enumerate(["夜市","港口","手作","名物","鲜制"][i%5]):
            text(1463,136+j*88,ch,48,67,bg,serif)
    elif i in (1,3,9,11):
        # Streetwear lettering and cut vinyl.
        panel(w,h,bg,mix(ink,bg,.9))
        poly([(0,0),(425,0),(307,h),(0,h)],ink)
        for x in range(1200,1620,74):
            poly([(x+140,0),(x+178,0),(x+38,h),(x,h)],mix(ink,bg,.63))
        sprite(food,194,189,408,-4)
        text(894,152,name,944,204,ink,bold,edge=INK,sw=5)
        text(878,139,name,944,204,fg,bold)
        line([(420,321),(1119,321)],ink,21)
        text(1284,316,en,318,56,fg,italic)
        for x in range(450,601,44):line([(x,299),(x-19,337)],bg,12)
    elif i in (4,8,14):
        # Forest-green pharmacy and teahouse channel letters.
        panel(w,h,bg,mix(bg,INK,.38))
        for y in (22,362):line([(28,y),(1510,y)],ink,11)
        for x in (204,1331):
            dot(x,192,133,ink if x>250 else bg,ink,7)
        sprite(food,207,184,320)
        text(766,157,name,746,176,fg,serif if i==14 else bold)
        text(766,293,"  ".join(en),566,44,ink,roman)
        if i==8:
            rect(1306,99,50,186,bg);rect(1238,167,186,50,bg)
        else:
            text(1331,192,"茶" if i==4 else "珈",153,161,bg,serif)
    else:
        panel(w,h,fg)
        for x in range(-60,1650,96):
            line([(x,0),(x-400,h)],mix(fg,ink,.17),37)
        rect(0,10,w,14,alt)
        rect(0,h-46,w,29,ink)
        rect(0,h-18,w,18,bg)
        rect(57,50,271,250,bg,r=48)
        sprite(food,194,169,305)
        text(827,175,name,860,185,bg,bold)
        rect(1300,48,164,253,bg,r=13)
        for j,ch in enumerate({5:"通宵",10:"自助",12:"手作",15:"直送"}[i]):
            text(1383,118+j*113,ch,111,96,fg)
    finish(i)

def shop_poster(i,s,food):
    name,en,prod,sub,tag,bg,fg,accent,other=s
    variant=i%4
    width=492 if len(prod)==4 else 401
    if variant==0:
        panel(600,900,mix(bg,accent,.74),bg)
        for a in range(0,360,15):
            angle=a*PI/180
            def ray(b):
                return (300+760*math.cos(b),426+760*math.sin(b))
            poly([(300,426),ray(angle),ray(angle+.12)],mix(bg,accent,.56))
        dot(300,408,236,bg)
        sprite(food,294,431,501,-5,True)
        text(300,104,prod,width,111,fg,serif,edge=bg,sw=6)
        rect(43,720,514,123,bg,fg,4)
        text(198,758,name,242,43,fg)
        text(195,803,en,217,25,accent,roman)
        text(425,780,tag,171,87,fg,condensed)
        text(302,682,sub,412,39,fg)
    elif variant==1:
        panel(600,900,accent,bg)
        for k in range(7):
            poly([(-30,228+k*83),(618,81+k*83),(617,105+k*83),(-30,242+k*83)],mix(bg,accent,.33))
        text(289,238,tag,476,296,mix(bg,accent,.49),condensed,8,edge=fg,sw=4)
        sprite(food,299,433,542,6,True)
        poly([(0,700),(600,599),(600,901),(0,901)],bg)
        text(297,716,prod,width,104,fg,bold,8)
        text(311,832,sub,415,36,other)
        text(295,57,en,400,40,fg,italic)
    elif variant==2:
        panel(600,900,fg,mix(fg,other,.5))
        for x in range(-50,750,90):
            for j in range(12):
                arc(x+(j%2)*45,243+39*j,41,36,180,358,mix(accent,fg,.65),4)
        rect(18,16,563,868,None,bg,6)
        poly([(22,18),(213,18),(213,656),(115,721),(22,656)],bg)
        for j,ch in enumerate(prod):text(116,127+143*j,ch,129,115,fg,serif)
        sprite(food,382,456,443,0,True)
        text(393,146,tag,260,126,bg,condensed)
        text(389,663,sub,322,32,bg)
        rect(36,742,527,121,bg)
        text(300,808,name,361,73,fg)
    else:
        panel(600,900,bg,INK)
        for y in range(184,670,40):
            w=math.sqrt(max(0,248**2-(y-425)**2))
            line([(300-w,y),(300+w,y)],accent if y<440 else other,22)
        for x,y in ((77,195),(534,516),(141,612)):star(x,y,43,fg)
        sprite(food,310,422,515,-6,True)
        text(300,98,prod,width,98,fg,bold)
        text(300,693,sub,432,48,fg)
        rect(0,768,601,133,other)
        text(197,836,name,273,66,bg)
        text(457,834,tag,154,85,bg,condensed)
    finish(16+i)

def shop_square(i,s,food):
    name,en,prod,sub,tag,bg,fg,accent,other=s
    if i in [1,5,8,11,14]:
        panel(600,600,bg,mix(bg,INK,.52))
        dot(300,286,237,None,accent,8)
        rays(300,286,228,210,53,other,4)
        sprite(food,300,282,467)
        rect(80,482,440,82,fg,r=12)
        text(300,523,name,328,62,bg)
    elif i%2==0:
        panel(600,600,mix(bg,accent,.33),bg)
        rect(21,20,558,562,None,fg,9,40)
        for index,(x,y) in enumerate(((89,88),(509,88),(89,500),(509,500))):
            star(x,y,34,other)
        sprite(food,302,288,540)
    else:
        panel(600,600,fg)
        dot(299,299,278,bg)
        dot(299,299,259,None,other,5)
        sprite(food,299,279,473)
        text(300,482,en,252,42,fg,condensed)
    finish(32+i)

def light(x,y,r,col,amount=.8):
    # Elliptical softbox used for studio product lighting.
    a=np.asarray(page,dtype=np.float32)
    yy,xx=np.ogrid[:H,:W]
    f=amount*np.exp(-((xx-x)**2+(yy-y)**2)/(r*r))
    setpage(Image.fromarray((a*(1-f[:,:,None])+np.array(rgb(col))*f[:,:,None]).clip(0,255).astype('uint8')))

def gradient(x,y,w,h,colors):
    for n in range(w):
        q=n/(w-1)*(len(colors)-1)
        j=min(len(colors)-2,int(q))
        line([(x+n,y),(x+n,y+h)],mix(colors[j],colors[j+1],q-j),1)

def skyline(y,h,bg,fg,lamps):
    x=-5
    while x<720:
        w=rng.randint(15,62)
        top=y-rng.randint(25,h)
        rect(x,top,w,y-top,bg)
        if rng.random()<.42:rect(x+.2*w,top-10,w*.52,15,bg)
        if rng.random()<.18:
            line([(x+w/2,top),(x+w/2,top-50)],bg,4)
            dot(x+w/2,top-50,3,lamps)
        for j in range(top+7,y-10,11):
            for xx in range(x+6,x+w-4,9):
                if rng.random()<.49:rect(xx,j,5,5,rng.choice([fg,lamps]))
        x+=w+2

def profile(a,b,c,hair,stylish):
    # Musician in profile. Face and nose are picked out against a lightbox.
    poly(bez((44,905),(29,824),(201,759),(226,675),
        (253,569),(34,544),(18,323),
        (-3,51),(364,22),(491,161),
        (553,220),(552,304),(543,350),
        (549,406),(618,435),(582,451),
        (548,455),(540,470),(556,490),
        (563,508),(528,501),(541,524),
        (554,547),(519,540),(521,560),
        (524,655),(410,579),(381,626),
        (354,734),(514,737),(632,906)),a)
    poly(bez((69,260),(109,174),(520,83),(493,307),
        (463,409),(312,403),(359,482),
        (442,549),(462,600),(503,607),
        (384,588),(372,588),(389,693),
        (356,788),(283,734),(118,836),
        (335,580),(108,615),(69,260)),b)
    poly(bez((-15,809),(126,648),(126,573),(52,468),
        (-188,73),(476,-126),(551,253),
        (459,117),(450,288),(367,345),
        (226,374),(383,508),(259,660),
        (337,519),(201,594),(167,808)),hair)
    # Feathered fringe, two cold specular bands and a warm hairline.
    for i in range(8):
        k=i*16
        line(bez((22+k,272),(158+k,72+k),(378,293-k),(444-k*.45,68+k*.53)),
             mix(hair,c,.54 if i%3==0 else .2),9)
    line(bez((107,782),(300,467),(-39,425),(137,255)),c,7)
    line(bez((376,374),(395,357),(413,270),(541,241)),hair,25)
    line(bez((413,353),(493,256),(497,242),(521,172)),hair,9)
    poly([(440,346),(494,308),(535,310),(502,315)],hair)
    poly([(438,365),(521,363),(566,337),(520,379),(493,397)],hair)
    poly([(451,365),(505,367),(479,376)],WHITE)
    dot(512,371,6,c)
    line([(469,351),(506,339),(530,344)],hair,4)
    line([(564,441),(541,438),(517,449)],b,7)
    poly([(493,489),(540,477),(554,491),(510,497),(544,509),(519,525)],hair)
    line([(510,491),(551,491)],c,5)
    oval(335,447,36,51,b,hair,11);arc(331,444,29,36,246,25,a,9)
    line([(350,486),(350,579)],c,8)
    star(350,584,36,WHITE,.22,4)
    poly([(29,894),(81,743),(166,693),(373,651),(456,662),(472,742),(717,850),(743,967)],hair)
    line([(121,719),(451,672),(476,755),(691,842)],c,13)
    if stylish:
        # Mirror-polished glasses and the edge of a stylized ear monitor.
        poly([(304,359),(477,330),(566,333),(545,401),(437,420),(407,380),(313,381)],hair,c,6)
        poly([(420,359),(456,348),(529,349),(453,387)],c)
        poly([(442,391),(535,353),(478,398)],WHITE)
        arc(246,275,209,212,181,319,hair,64)
        arc(246,275,209,212,181,319,c,12)
        dot(241,418,116,hair,c,13);dot(241,418,94,c);dot(241,418,76,hair)
        for k in (-1,0,1):
            poly([(187+25*k,451),(225+25*k,375),(249+25*k,375),(211+25*k,451)],a)
    else:
        # Matte folding stage fan behind her hair.
        for i in range(12):
            t=3.27+i*.114
            x=222+232*math.cos(t)
            y=308+232*math.sin(t)
            line([(195,316),(x,y)],c,5)
            dot(x,y,6,WHITE)
        poly(bez((26,789),(156,473),(91,446),(48,322),
                 (52,386),(224,512),(166,617),
                 (201,445),(164,463),(158,432),
                 (240,542),(213,684),(161,750)),hair)
        for i in range(4):
            line(bez((11,588+i*23),(64,602+i*19),(117,515),(80,283)),c,4)

def editorial(i):
    # 4:5 portrait-format screens include two illustration campaigns for the
    # same singer. Other clients have independent palettes and type treatments.
    w,h=720,900
    if i==0:
        panel(w,h,"#f43442","#591045")
        dot(429,314,337,"#ffbb59")
        for y in range(110,720,45):line([(87,y),(718,y)],"#f56531",6)
        profile("#ffe1b2","#ee6956","#f24742","#220d37",False)
        text(665,361,"夜",82,115,"#25092e",serif)
        text(665,498,"莺",82,115,"#25092e",serif)
        text(343,743,"朱 砂",529,163,WHITE,serif,-7)
        text(312,851,"夜莺巡演    雾港站",427,42,"#ffb66f",bold,-6)
    elif i==1:
        # Diver's chronograph.
        navy,brass="#061830","#ffba5d"
        panel(w,h,navy,"#045075")
        light(559,379,331,"#09dbf2")
        for y in range(200,710,62):
            rect(235,y,250,53,navy,brass,3,12)
            rect(275,y+5,170,44,"#253e55",r=6)
        rect(561,404,56,82,brass,navy,7,8)
        for r,col in ((238,navy),(225,brass),(217,navy),(207,"#255173"),(194,navy)):
            dot(360,451,r,col)
        rays(360,451,186,179,60,WHITE,4);rays(360,451,188,156,12,brass,11)
        for cx in (282,436):
            dot(cx,453,53,"#195069",brass,5)
            rays(cx,453,48,39,10,WHITE,3)
            line([(cx,453),(cx+24,436)],brass,4)
        text(360,363,"ABYSS",110,26,brass,roman)
        text(360,554,"300 M",89,17,WHITE,roman)
        line([(239,399),(361,451),(491,358)],brass,16)
        line([(361,451),(412,595)],"#f04b39",5); dot(360,451,14,WHITE)
        arc(360,451,222,222,183,258,WHITE,6)
        star(538,317,48,WHITE,.14)
        text(360,106,"ABYSS",503,96,WHITE,vogue)
        text(360,794,"深 海 时 计",304,53,WHITE,serif)
        text(360,847,"B U I L T    F O R    T H E    D E E P",332,14,brass,roman)
    elif i==2:
        night="#0a1b47"
        panel(w,h,"#2247a5","#ff794e")
        dot(529,315,187,"#ffc957")
        for j in range(9):line([(0,318+19*j),(720,318+19*j)],"#f6826e",j+1)
        skyline(617,223,"#543467","#f89b65","#ffdd87")
        skyline(702,279,night,"#1b568d",AQUA)
        # The pearl and orange elevated express on the seawall.
        poly([(-4,533),(722,671),(722,705),(-4,641)],night)
        poly(bez((-4,366),(197,442),(359,471),(475,528),
                 (530,560),(598,629),(560,655),
                 (500,693),(174,612),(-10,599)),WHITE)
        poly([(-5,408),(358,507),(429,575),(0,512)],night)
        for j in range(4):
            x=j*92+28
            line([(x,417+x*.27),(x+3,526+x*.23)],WHITE,8)
        poly([(-5,541),(608,660),(2,591)],RED)
        poly([(392,512),(485,549),(528,607),(460,589)],night)
        dot(530,637,15,WHITE);star(534,636,51,WHITE,.08)
        rect(0,682,w,220,night)
        text(320,124,"去看海",518,133,WHITE,serif,-5)
        text(314,233,"乘坐海岸特快，直达日落。",486,39,WHITE,serif,-5)
        text(338,769,"海岸快线",537,84,AQUA)
        text(337,850,"C O A S T    E X P R E S S",411,34,WHITE,roman)
    elif i==3:
        panel(w,h,"#1e0620","#900f40")
        light(399,487,316,"#f87a62")
        for x,y,r in ((97,643,190),(639,338,153),(473,701,134)):
            for k in range(8):
                arc(x,y,r-k*10,r-k*9,200+k*19,470+k*23,"#b31b48",8)
        rect(199,359,334,362,"#73213a",WHITE,3,55)
        gradient(214,401,303,270,["#53132a","#fdb992","#cf416b","#ef3c62","#b42649","#620e2d"])
        rect(260,445,209,181,"#ffdfb3","#6c002a",4)
        text(364,518,"绯",94,87,"#991333",serif)
        text(364,591,"M I R A",137,28,"#7b1c31",vogue)
        gradient(306,286,116,76,["#8f4027","#ffdd82","#fffbdf","#ff9d30","#864027"])
        poly([(233,222),(480,222),(437,296),(296,296)],"#ffb57c",WHITE,5)
        poly([(233,222),(303,264),(408,237),(437,296),(296,296)],"#914254")
        line([(244,413),(244,662)],"#ffebc1",5)
        line([(257,690),(475,690)],"#ef8053",8)
        star(268,217,36,WHITE)
        text(360,113,"MIRA",452,111,"#ffe3a9",vogue)
        text(360,806,"暮色玫瑰",402,81,WHITE,serif)
    elif i==4:
        panel(w,h,"#03ccd3","#071846")
        light(542,180,272,"#d9fff3",.75)
        for j in range(40):
            x,y=rng.randrange(717),rng.randrange(188,760)
            dot(x,y,rng.randrange(1,12),None,"#8feaca",2)
        poly(bez((49,562),(40,484),(325,330),(496,346),
                 (554,353),(554,209),(453,123),
                 (492,124),(571,150),(593,226),
                 (603,164),(661,150),(701,138),
                 (676,243),(614,245),(604,258),
                 (568,393),(576,368),(500,446),
                 (425,525),(218,691),(118,635),
                 (64,613),(54,593),(49,562)),"#0a2259")
        poly(bez((51,566),(145,625),(272,591),(512,433),
                 (347,586),(186,696),(93,621)),WHITE)
        poly(bez((241,520),(345,496),(417,608),(466,629),
                 (399,676),(310,626),(241,520)),"#16296c")
        line(bez((79,503),(247,405),(393,375),(453,368)),"#2873a4",9)
        arc(232,505,38,38,36,173,AQUA,7)
        dot(183,531,8,WHITE)
        for x,y,r in ((158,289,48),(230,258,33),(74,350,27),(547,608,45),(584,522,25)):
            poly([(x-r,y),(x,y-r*.34),(x+r*.58,y),(x+r,y-r*.4),(x+r,y+r*.4),(x+r*.58,y),(x,y+r*.31)],"#f8cc69")
        text(286,136,"遇见鲸",431,131,"#083365",serif)
        text(360,760,"雾港  ·  深蓝水族馆",555,67,WHITE)
        text(360,842,"T H E    D E E P    B L U E",389,31,AQUA,roman)
    elif i==5:
        panel(w,h,"#ed3522","#ffbc24")
        for x in range(-500,1200,60):
            line([(x,0),(x-480,889)],"#fe741f",35)
        text(351,219,"LIME",668,339,WHITE,condensed,6)
        for x,y in ((161,609),(606,421),(492,798)):
            dot(x,y,145,"#63b128",INK,5)
            dot(x,y,125,"#fffcaf");dot(x,y,112,"#d9ed31")
            rays(x,y,16,114,9,WHITE,9)
        prior=page
        setpage(Image.new("RGBA",(380,790)))
        rect(35,50,309,690,"#60bb0c","#074637",9,55)
        gradient(42,108,295,559,["#289221","#d1fa00","#adf42d","#27c515","#107d24"])
        oval(187,68,140,22,"#d5f1ef",INK,6)
        oval(216,68,39,11,INK)
        oval(188,707,139,20,"#1f9922",WHITE,5)
        text(187,314,"青柠",249,124,"#04493c",bold)
        text(189,468,"汽水",238,122,"#04493c",bold)
        text(188,605,"LIME",208,78,"#fffeaf",italic)
        for j in range(70):
            x,y=rng.randrange(51,337),rng.randrange(154,672)
            r=rng.randint(1,8)
            arc(x,y,r,r,121,257,"#d7ff9a",3)
        can=page;setpage(prior)
        sprite(can,348,457,355,-14,True)
        rect(0,773,w,136,"#064538")
        text(352,836,"一口清爽",442,89,WHITE,bold)
    elif i==6:
        panel(w,h,"#132441","#f33135")
        light(275,396,429,"#f45a43",.9)
        for j in range(28):
            line([(116+j*49,0),(-460+j*49,915)],"#ffc840",4 if j%3 else 10)
        text(353,182,"FLY",656,273,WHITE,italic)
        # Racing sole on a mesh sneaker, with individual lace loops and heel tabs.
        poly(bez((43,591),(30,537),(57,489),(196,478),
                 (279,469),(371,373),(425,322),
                 (488,261),(494,408),(580,299),
                 (603,229),(646,285),(661,448),
                 (693,543),(553,500),(460,547),
                 (311,621),(110,649),(43,591)),"#fcfbcd",INK,10)
        poly(bez((42,570),(184,626),(474,529),(647,451),
                 (718,478),(634,538),(540,550),
                 (408,561),(210,694),(55,612)),AQUA,INK,10)
        poly([(77,500),(202,482),(224,532),(371,470),(529,352),(479,476),(260,556),(62,554)],"#224aae")
        poly([(300,482),(446,357),(485,344),(373,488)],INK)
        poly([(535,389),(606,291),(656,437),(546,448)],RED)
        for x in range(262,425,31):
            y=640-x*.63
            dot(x+41,y+21,14,INK)
            line([(x-13,y-19),(x+43,y+21)],WHITE,15)
        line(bez((62,612),(302,653),(359,570),(584,541)),INK,11)
        text(357,769,"飞跃长街",610,135,WHITE,bold,5)
        text(375,867,"N I G H T     R U N N E R",371,29,WHITE,roman)
    elif i==7:
        panel(w,h,"#321645","#16063a")
        for n in range(23):
            r=78+18*n
            arc(355,410,r,r,221+n*5,392+n*6,mix("#f43160","#ffbf59",n/23),13)
        for k in range(3):
            rect(192+k*71,390,25,231,"#ef9136")
            rect(184+k*71,359,41,28,"#ffdf97")
        rect(134,429,304,128,None,"#ffdf97",23,64)
        rect(109,462,397,132,None,"#ee9327",29,60)
        rect(66,432,392,33,"#f7bd54")
        rect(46,417,22,61,"#ffe1a2")
        poly(bez((401,434),(543,431),(531,261),(572,250),
                 (587,285),(583,545),(563,551),
                 (501,441),(430,477),(408,464)),"#ffc536")
        oval(566,403,48,150,"#f43638","#ffdf97",13)
        for x,y,r in ((621,225,69),(123,382,43),(416,600,42)):
            star(x,y,r,WHITE)
        text(312,137,"JAZZ",507,174,"#ffdf97",condensed,6)
        fade_caption(606,794,"#230b37")
        text(359,734,"铜管之夜",521,118,WHITE,serif)
        text(360,836,"雾港剧院   周六晚八点",467,45,"#ffcb4b")
    elif i==8:
        panel(w,h,"#012a81","#6d2cd2")
        for n in range(9):dot(310,443,255+24*n,None,AQUA,5)
        profile("#fdbdc4","#c53591",AQUA,"#170e4d",True)
        text(345,745,"AFTER",632,157,AQUA,italic,3)
        text(329,853,"深夜电台    FM  95.7",498,55,WHITE)
    elif i==9:
        # Racing league helmet, hand-painted specular streaks on a curved visor.
        panel(w,h,"#fd741b","#e02e34")
        for x in range(100,900,60):line([(x,-10),(x-598,911)],"#ea4623",21)
        text(360,151,"RACE",617,197,INK,italic)
        poly(bez((216,694),(102,599),(34,351),(221,254),
                 (345,173),(532,187),(613,341),
                 (637,410),(558,460),(634,584),
                 (648,636),(359,708),(216,694)),WHITE,INK,13)
        poly(bez((117,488),(198,574),(233,499),(297,579),
                 (396,700),(589,588),(643,567),
                 (627,619),(354,718),(208,677)),INK)
        poly(bez((293,432),(286,368),(514,322),(611,344),
                 (670,368),(613,470),(577,479),
                 (514,520),(476,533),(437,519),
                 (349,485),(296,463),(293,432)),INK)
        poly([(350,400),(583,353),(609,364),(451,485),(393,460)],"#007ebe")
        poly([(422,398),(599,363),(463,410),(401,459)],AQUA)
        for k in range(3):line([(335+34*k,400-k*11),(455+39*k,470-k*14)],"#96f5e3",6)
        dot(238,454,75,RED,INK,10);dot(238,454,42,WHITE);dot(238,454,19,INK)
        line(bez((139,405),(161,284),(313,243),(411,241)),RED,27)
        for j in range(5):
            x=466+24*j
            line([(x,555),(x+7,589-j*4)],INK,11)
        text(366,767,"夜航联赛",606,125,WHITE)
        text(360,858,"雾港站   周五开赛",341,35,INK)
    elif i==10:
        blush,off="#fda097","#fff9dc"
        panel(w,h,"#661443","#150c3d")
        light(183,360,267,"#ff7385")
        dot(353,395,265,off)
        for n in range(11):
            arc(353,395,271+n*9,271+n*9,207+n*2,385-n*2,blush,4)
        # A solo dancer in arabesque, ribbons extend into the margin.
        skin="#45173b"
        poly(bez((331,329),(354,347),(422,318),(440,346),
                 (474,381),(373,416),(400,449),
                 (430,479),(421,495),(400,482),
                 (329,429),(317,357),(283,374)),skin)
        poly(bez((302,353),(264,333),(185,294),(171,231),
                 (178,257),(228,290),(258,300),
                 (303,320),(372,338),(333,364)),skin)
        poly(bez((405,340),(491,348),(536,281),(635,262),
                 (597,289),(526,337),(479,342),
                 (437,374),(415,379),(411,360)),skin)
        line([(386,360),(372,305)],skin,27)
        oval(367,269,40,54,skin);dot(395,216,23,skin)
        poly([(332,262),(316,284),(338,285)],skin)
        poly(bez((376,438),(440,447),(425,528),(407,566),
                 (379,618),(432,699),(427,763),
                 (402,693),(370,628),(361,567),
                 (358,518),(342,447),(376,438)),skin)
        poly(bez((369,463),(314,453),(201,425),(95,354),
                 (184,388),(216,387),(278,395),
                 (340,409),(390,436),(398,455)),skin)
        poly(bez((376,385),(247,437),(204,502),(125,501),
                 (176,549),(322,524),(351,517),
                 (395,502),(463,556),(522,513),
                 (491,452),(430,450),(376,385)),"#ef3670")
        for k in range(6):
            line(bez((378,394),(328,444),(301-k*24,503),(201-k*34,526+k*9)),blush,5)
        fade_caption(206,75,"#661443")
        text(360,110,"月光舞会",497,105,off,serif)
        text(325,775,"ELARA",539,99,off,vogue)
        text(345,863,"云顶芭蕾舞团   秋季公演",428,41,blush)
    elif i==11:
        pan="#ffc057"
        panel(w,h,"#080b28","#751a65")
        for k in range(28):
            y=k*24;line([(0,y),(730,y)],"#6e1f57",5)
        for j in range(9):
            a=197-16*j
            oval(366,385,435-j*14,a,None,"#ff4077",7)
        poly(bez((54,385),(251,152),(465,147),(695,385),
                 (489,617),(237,604),(54,385)),pan)
        dot(374,372,171,INK)
        rays(374,372,85,165,72,"#f83782",9)
        rays(374,372,127,144,40,AQUA,5)
        dot(374,372,92,INK,AQUA,6)
        skyline(424,62,"#431f64","#ff9143",AQUA)
        # Reinstate the outer frame over the silhouetted skyline.
        for x in (0,695):rect(x,284,33,148,"#100e33")
        dot(375,369,42,"#ff436d");dot(375,369,19,INK)
        star(465,311,53,WHITE,.16)
        rect(0,0,w,166,INK)
        text(364,86,"幻视电影院",547,101,pan,bold)
        text(351,676,"REPLAY",625,140,"#ff4967",italic,5)
        text(344,815,"午夜重映    双人特惠",496,60,WHITE)
    elif i==12:
        panel(w,h,"#008cb2","#0b244f")
        light(476,390,278,AQUA,.8)
        for n in range(16):
            r=240+n*23
            arc(320,414,r,r,59,188,"#0eaac7",5)
        # Aluminium studio headphones. Control discs and light rings.
        arc(346,413,242,271,162,381,INK,69)
        arc(346,413,238,266,162,381,"#558cae",35)
        arc(346,413,228,265,228,310,"#adf9ff",16)
        for x,y,sign in ((190,499,-1),(499,465,1)):
            oval(x-sign*41,y+34,81,143,INK,"#2a4b6c",15)
            oval(x,y+18,94,156,INK,INK,9)
            oval(x+sign*29,y+18,103,153,"#04446a",INK,9)
            oval(x+sign*29,y+18,80,128,"#012a46",AQUA,9)
            arc(x+sign*29,y+18,70,117,194,296,"#98fff2",8)
            star(x+sign*29,y+18,59,AQUA,.29)
            rect(x+sign*67-18,y-202,36,110,INK,r=10)
            rect(x+sign*67-12,y-192,13,74,"#4883a5",r=5)
        text(360,87,"WAVE",539,91,WHITE,italic)
        fade_caption(630,825,"#0b244f")
        text(355,769,"耳畔无界",555,118,WHITE)
        text(361,857,"沉浸式降噪耳机",366,42,AQUA)
    elif i==13:
        panel(w,h,"#073938","#00a18f")
        light(386,532,313,"#f6e899",.95)
        for k in range(32):
            side=k%2==0
            x=132+rng.randint(12,128) if side else 600-rng.randint(11,91)
            y=rng.randrange(300,774)
            pts=bez((x,y),(x-170,y-115),(x-215,y-128),(x-269,y-145),
                    (x-176,y-8),(x-157,y-8),(x,y))
            if not side:pts=[(2*x-x0,y0) for x0,y0 in pts]
            poly(pts,rng.choice(("#2ab99a","#135e5a","#30856a","#2d978a")))
            line([pts[0],pts[30]],"#d0df7b",3)
        oval(364,714,177,39,"#41725d")
        rect(200,371,320,345,"#f2f9ec",INK,6,61)
        gradient(207,422,307,229,["#80c0ad","#eff9e8","#fffffe","#cfebdd","#82bb9d"])
        gradient(283,306,151,87,["#134047","#4caa93","#1c7669","#0b3f45"])
        gradient(319,239,83,69,["#b08623","#ffecb1","#f9d675","#775623"])
        rect(321,215,197,41,"#fcea9e",r=10)
        text(362,496,"VERA",239,67,"#175752",vogue)
        text(363,581,"青露",116,59,"#175752",serif)
        text(361,100,"青露",245,122,"#fff4c8",serif)
        text(361,798,"海岛植萃系列",438,66,WHITE,serif)
    elif i==14:
        panel(w,h,"#230d31","#a02753")
        light(551,348,278,"#f2762c")
        # Layered handbill for the harbour lantern market.
        for x,y,r in [(108,218,99),(589,219,76),(342,314,127),(39,632,141),(637,599,158),(555,522,81)]:
            line([(x,0),(x,y)],"#ff9863",5)
            a,b=round(r*.92),round(r*1.13)
            rect(x-a*.51,y-b*1.05,a*1.02,b*2.10,INK,r=4)
            oval(x,y,a,b,"#fe5224",INK,8)
            for k in (-.71,-.39,.03,.39,.71):
                yy=y+k*b
                span=a*math.sqrt(1-k*k)
                line([(x-span,yy),(x+span,yy)],"#af1633",6)
            oval(x,y,a*.63,b*.93,None,"#ffb229",9)
            oval(x,y,a*.24,b*.96,None,"#ffb229",7)
            line([(x,y+b+6),(x,y+b+70)],GOLD,7)
        rect(128,73,453,64,INK,r=5)
        text(360,102,"雾港码头   每周末开市",395,39,WHITE)
        rect(78,386,571,347,"#491033",GOLD,6)
        rect(90,398,547,323,None,GOLD,2)
        text(371,560,"灯  市",493,237,GOLD,serif,-6)
        text(363,813,"夜游码头    小吃百味",546,64,WHITE,serif)
    else:
        panel(w,h,"#5a2cc3","#100d3b")
        for k in range(40):
            x=k*54
            line([(x,0),(x-800,911)],"#9b61ff",12)
        dot(331,432,271,"#f74886")
        for x,y in [(237,490),(471,396)]:
            rect(x-151,y-258,302,511,"#05163a","#a87be0",8,55)
            if x<400:
                rect(x-138,y-245,276,484,"#763bda",r=44)
                for r in range(8,128,12):
                    arc(x-9,y+77,r,r*2,150,375,"#ff59a0",6)
                for yy in (-169,-44):
                    dot(x-73,y+yy,61,"#bea3ff",INK,9)
                    dot(x-73,y+yy,40,INK)
                    arc(x-73,y+yy,28,28,219,327,AQUA,5)
                dot(x+9,y-105,16,WHITE)
            else:
                rect(x-139,y-247,278,486,"#102563",r=43)
                for j in range(9):
                    arc(x+92,y-83,177-j*12,287-j*12,103,222,("#ed539c",AQUA)[j%2],12)
                rect(x-48,y-229,94,27,INK,r=12)
                text(x,y,"23  45",218,93,WHITE,condensed)
                text(x,y+89,"雨夜模式",135,34,WHITE)
        text(339,76,"VELA",460,91,WHITE,vogue)
        fade_caption(625,842,"#100d3b")
        text(490,753,"夜拍",315,135,WHITE,bold)
        text(479,846,"全新超感光镜头",379,46,AQUA)
    finish(48+i)

def proof(directory):
    sheet = Image.new('RGB',(1600,1952),INK)
    for k,p in enumerate(previews):
        if k<16:
            w,h=400,100
            xy=((k%4)*400,(k//4)*100)
        elif k<32:
            w,h=200,300
            xy=((k%8)*200,(k//8-2)*300+408)
        elif k<48:
            w,h=200,200
            xy=((k%8)*200,(k//8-4)*200+1016)
        else:
            w,h=200,250
            xy=((k%8)*200,(k//8-6)*250+1424)
        sheet.paste(p.resize((w-2,h-2),R),xy)
    sheet.save(directory/"sheet.jpg",quality=93,subsampling=0)

if __name__=="__main__":
    opts = options("market", fonts=True)
    font_dir = opts.font_dir
    previews=[None]*64
    for i,s in enumerate(shop):
        food=icon(i)
        fascia(i,s,food)
        shop_poster(i,s,food)
        shop_square(i,s,food)
    for i in range(16):
        editorial(i)
    if opts.preview:
        proof(opts.out)
        atlas.save(opts.out / "market_atlas.png")
    else:
        with TemporaryDirectory() as tmp:
            src = Path(tmp) / "market_atlas.png"
            atlas.save(src)
            compress(opts, [src])
