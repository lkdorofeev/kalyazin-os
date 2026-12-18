#!/usr/bin/env python3
"""Original miniature illustrations, drawn as vectors. Only the RGB565 tiles
at native panel, dock and shelf sizes and 5-bit alpha coverage go on the device."""
import io,math
from pathlib import Path
from PIL import Image,ImageDraw,ImageFilter,ImageChops
import resvg_py
root=Path(__file__).resolve().parents[1]
outdir=root/'out/desktop-art'
outdir.mkdir(parents=True,exist_ok=True)
parts=[];icons={};large={};small={};badge={};defs=[]
def paint(x):
    if x=='none' or x.startswith('url('):return x
    return '#'+x
def stops(values):
    values=values.split()
    pairs=[]
    for i,v in enumerate(values):
        c,_,a=v.partition('/')
        pairs.append('<stop offset="%g" stop-color="#%s" stop-opacity="%s"/>'%(i/(len(values)-1),c,a or 1))
    return ''.join(pairs)
def gradient(values,axis='v'):
    n='p%d'%len(defs)
    s={'h':'1" y2="0','v':'0" y2="1','d':'1" y2="1','back':'0.3" y2="1'}[axis]
    defs.append(f'<linearGradient id="{n}" x2="{s}">{stops(values)}</linearGradient>')
    return f'url(#{n})'
def radial(values,x=.4,y=.32,r=.73):
    n='p%d'%len(defs)
    defs.append(f'<radialGradient id="{n}" cx="{x}" cy="{y}" r="{r}">{stops(values)}</radialGradient>')
    return f'url(#{n})'
def draw(kind,atts,fill,line='none',sw=1,alpha=1):
    parts.append(f'<{kind} {atts} fill="{paint(fill)}" stroke="{paint(line)}" stroke-width="{sw}" opacity="{alpha}" stroke-linejoin="round" stroke-linecap="round"/>')
def rect(x,y,w,h,r,*p):draw('rect',f'x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}"',*p)
def oval(x,y,rx,ry,*p):draw('ellipse',f'cx="{x}" cy="{y}" rx="{rx}" ry="{ry}"',*p)
def disc(x,y,r,*p):oval(x,y,r,r,*p)
def path(d,*p):draw('path',f'd="{d}"',*p)
def line(d,c='202327',w=2,a=1):path(d,'none',c,w,a)
def group(t):parts.append(f'<g transform="{t}">')
def end():parts.append('</g>')
def flush(name):
    svg='<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128" width="384" height="384"><defs>'+''.join(defs)+'</defs>'+''.join(parts)+'</svg>'
    a=Image.open(io.BytesIO(resvg_py.svg_to_bytes(svg_string=svg,skip_system_fonts=True))).convert('RGBA')
    a=a.resize((112,112),Image.Resampling.LANCZOS)
    shadow=Image.new('RGBA',a.size,(0,0,0,0))
    for off,blur,k in ((4,2.1,115),(3,1,83)):
        mask=a.getchannel('A').filter(ImageFilter.GaussianBlur(blur)).point(lambda p:p*k//255)
        layer=Image.new('RGBA',a.size,(12,19,26,0));layer.putalpha(mask)
        shadow.alpha_composite(layer,(0,off))
    shadow.alpha_composite(a)
    icons[name]=shadow.resize((56,56),Image.Resampling.LANCZOS)
    small[name]=shadow.resize((20,20),Image.Resampling.LANCZOS)
    if name=='dish':
        badge[name]=shadow.resize((24,24),Image.Resampling.LANCZOS)
    if len(icons)<=11 or name=='laptop':
        large[name]=shadow.resize((80,80),Image.Resampling.LANCZOS)
    parts.clear();defs.clear()
def silver(axis='d'):
    return gradient('ffffff a4aab4 50565f f2f8ff bdc1c9 69707b e2e8ed',axis)
def paper(x,y,w,h):
    rect(x,y+3,w,h,3,'a6a6a6','545e66',1)
    rect(x,y,w,h,3,gradient('ffffff fdfdfd e3e7eb','d'),'9099a2',1.3)
def folder(color='blue'):
    base,top,high=('175376','3997d8','a0e5ff') if color=='blue' else ('76431a','f1a941','ffec9c')
    path('M12 106L6 33Q5 25 12 25H44L55 34H112Q119 34 118 42L115 106Z',gradient(high+' '+top+' '+base),base,2)
    line('M9 31L11 28H43L54 37H114','ffffff',2,.7)
    for i in range(3):
        rect(13+i*2,41+i*3,100-i,48,2,'e6f0fa' if i==0 else 'ffffff','939699',1)
    path('M12 106L9 53Q8 48 14 48H117Q123 48 122 55L115 106Q114 110 109 110H18Q13 110 12 106Z',gradient(high+' 78c9f3 '+top+' 3486ba'),base,2)
    line('M12 95L11 54Q11 51 15 51H116Q120 51 119 55L114 103','c1edff',2)
    for i in range(13):line('M16 %dH114'%(54+i*4),'f4ffff',.6,.17)
    path('M13 54H117L115 66Q72 82 15 75Z','ffffff','none',0,.13)
folder()
flush('folder')
def lens(cx,cy,r,inside):
    disc(cx,cy,r+1,'3b4148','373e47',2)
    disc(cx,cy,r,silver(),'f5f9fc',1)
    disc(cx,cy,r-5,'333f48','646d72',1)
    disc(cx,cy,r-7,inside,'e2eaf2',1)
def shine(x,y,k):
    group('translate(%g %g) scale(%g)'%(x,y,k))
    path('M-43 -6C-34 -57 34 -57 43 -6C10 -25 -18 8 -43 -6Z',gradient('ffffff/0.72 ffffff/0.16'))
    line('M-29 31Q0 52 26 32','ffffff',2,.52)
    end()
def brass(axis='h'):
    return gradient('614325 cf9448 ffeabb d1923d 855022 f2cb72 62441f',axis)
def globe():
    oval(65,111,34,7,'573b22')
    oval(65,109,34,7,brass(),'6d4d23',1.4)
    oval(65,107,30,6,radial('f6de92 995b29'))
    path('M55 93L55 99Q54 103 44 107Q62 114 85 107L71 100V90Z',brass(),'6e4c27',1)
    group('rotate(19 64 52)')
    line('M64 4V105','735233',4)
    disc(64,52,43,radial('8eeefa 3198e3 205bb5 062458 010e26'),'07264b',2)
    path('M28 35L33 25L42 18L48 17L51 21L59 20L60 29L43 37L40 43L48 46L46 53L57 57L65 56L69 63L75 66L71 71L62 75L58 84L53 86L54 72L48 68L47 59L42 55L34 53L29 44L24 44ZM60 12L75 12L70 19L62 24L59 21ZM69 36L76 24L83 21L90 23L98 30L103 40L95 52L90 50L86 57L84 63L80 66L76 57L71 54L70 47L81 43L78 38Z',gradient('d5f179 6ab758 347e42 366733'),'19573e',.8)
    for w in (16,32):oval(64,52,w,42,'none','c9f9ff',1,.43)
    for v in (-33,-18,0,18,33):
        w=int(math.sqrt(42*42-v*v))
        line(f'M{64-w} {52+v}q{w} 10 {w*2} 0','ecfaff',1,.43)
    shine(64,52,.91)
    line('M64 5C-1 6 0 99 64 99','65452c',7)
    line('M64 5C-1 6 0 99 64 99',brass(),4.6)
    line('M64 4C6 4 1 91 60 97','fff3b8',1.4,.74)
    for y in (5,99):disc(64,y,4,brass(),'695331',1)
    end()
globe();flush('web')
def legalpad():
    group('rotate(-5 64 64)')
    rect(18,15,93,99,5,'a47328','573914',2)
    rect(19,13,91,98,4,gradient('fff08c fff9b9 ffea79'),'e3aa36',1.2)
    for i in range(8):line('M21 %dH108'%(45+8*i),'66a4b9',1.4,.62)
    line('M34 30V110M37 30V110','dc7c62',1.4,.72)
    rect(17,12,95,22,3,gradient('bda281 705438 533726 3e241b'),'482815',1.6)
    for j in range(20):line('M%d 29h2'%(21+j*4.4),'fde2aa',1,.8)
    line('M21 16H108','f6e2bc',1,.65)
    path('M111 86Q108 108 73 111L82 107Q98 101 111 86Z','c09b32')
    path('M111 86Q104 99 95 102Q86 104 74 111Q91 105 89 88Q103 93 111 86Z',gradient('fffbcc cfb540 fffff0','d'),'be9f34',1)
    end()
legalpad();flush('notes')
def pen(cx,cy,angle,body='24416c'):
    group(f'translate({cx} {cy}) rotate({angle})')
    rect(-8,-54,16,70,5,gradient('161a22 '+body+' 92a7bf '+body+' 0c1b32','h'),'171b22',1.5)
    for yy in (-49,-24,10):rect(-8,yy,16,4,1,silver('h'))
    rect(-4,-52,3,29,1,'fbf0b6','a57924',.8)
    path('M-7 14L-5 23L-10 31L0 51L10 31L5 23L7 14Z',gradient('7a551b ffe98d fffedf d9a451 694706','h'),'674313',1.2)
    line('M0 34V48','321922',1.3);disc(0,33,2,'3d3024');end()
group('rotate(-8 60 66)');paper(18,12,79,99)
for j in range(9):rect(26,25+8*j,57 if j%3 else 42,2,1,'757a84')
path('M28 101q7 -12 11 -5t12 -4t11 0','none','1b438d',2.6)
end();pen(88,66,31);flush('write')
def chart():
    group('rotate(-7 60 60)');paper(14,10,78,96)
    for i in range(7):line('M19 %dH86'%(27+i*10),'87948f',1)
    for i in range(4):line('M%d 20V95'%(23+i*18),'87948f',1)
    end()
    for i,(a,b,c,h) in enumerate([('a3e247','469414','2a5d1b',39),('63e1cf','19885e','0d5c54',63),('72b5ff','1971c8','103b7f',88)]):
        x=32+i*25
        rect(x,114-h,19,h,1,gradient(a+' '+b,'h'),c,1.3)
        path(f'M{x} {114-h}l6 -6h19l-6 6Z',a,c,1)
        path(f'M{x+19} {114-h}l6 -6v{h}l-6 6Z',c)
        line('M%d %dV111'%(x+2,116-h),'ffffff',2,.43)
chart();flush('sheet')
def calculator():
    rect(23,8,82,108,9,gradient('697784 2d353f 1c2025'),'242e35',2)
    rect(25,9,78,103,7,gradient('a9b3bd 646b71 41464c'),'9699a2',1.5)
    rect(30,16,68,27,4,gradient('384835 bbc49c ebf3c4 9faa86'),'2b343e',2)
    for i,bits in enumerate((0x5b,0x66,0x7f)):
        for n,d in enumerate(('M0 0H7','M7 1V6','M7 9V14','M0 15H7','M0 9V14','M0 1V6','M0 7H7')):
            if bits&(1<<n):group(f'translate({61+i*11} 22)');line(d,'334531',1.8);end()
    for j in range(4):
        for i in range(4):
            x,y=30+i*17,48+j*15
            rect(x,y+2,15,12,3,'191d20')
            rect(x,y,15,12,3,gradient('ffd882 f47f0b' if i==3 else 'ffffff b7c5d2' if j else 'aebbc5 4c545b'),'303d49',.9)
            if i==3:
                line(f'M{x+4} {y+6}h7','5e3516',1.3)
                if j==2:line(f'M{x+7} {y+3}v6','5e3516',1.3)
                if j==3:line(f'M{x+4} {y+9}h7','5e3516',1.3)
            else:rect(x+5,y+4,5,4,1,'58616c' if j else 'f2f2ed')
calculator();flush('calc')
def dial(x,y,pos):
    disc(x,y+2,12,'191d24')
    disc(x,y,12,silver(),'132026',1.5)
    disc(x,y,9,radial('eceff3 b5c2cc 637284'),'454f5d',1)
    group(f'rotate({pos} {x} {y})')
    line(f'M{x} {y-11}v6','243340',3)
    end()
def receiver():
    rect(9,18,110,95,10,gradient('6c7780 303941 131921'),'171e28',2)
    rect(10,13,108,96,10,silver(),'444951',1.5)
    rect(14,17,100,88,7,gradient('f3f5f7 aeb5be 65747e'),'f0fbff',1)
    for j in range(24):
        line(f'M19 {21+j*3.45}h90','ffffff',.6,.42)
    rect(19,23,90,42,5,gradient('151e2a 454c51'),'29333b',2)
    rect(23,27,82,29,3,gradient('b68f4e f0dfb3 fef4cd'),'171f2a',2)
    for j in range(15):
        xx=29+j*5
        line(f'M{xx} {37+abs(j-7)**2/13}v{-3-6*(j%3==1)}','d53a1a' if j>10 else '523c2c',2)
    line('M64 56L84 32','bb2414',2.5)
    path('M52 56Q64 42 76 56Z','523a20')
    path('M24 29H104V32L24 45Z','ffffff','none',0,.33)
    for x,p in ((33,-38),(64,17),(95,55)):dial(x,84,p)
    for x in (18,110):
        for y in (21,101):disc(x,y,2.3,'5f6a6f');line(f'M{x-1} {y+1}l2 -2','eef6ff',.8)
receiver();flush('settings')
def pine(x,y,r):
    group(f'translate({x} {y}) scale({r})')
    rect(-2,-15,4,22,0,'613d22')
    for j in range(3):
        w=19-j*4
        path(f'M0 {-33-j*11}L{-w} {-6-j*13}L0 {-j*13}L{w} {-6-j*13}Z',gradient('48a771 036148 004431','h'),'16513a',1)
        line(f'M{-w+3} {-9-j*13}l10 2l5 1','bae2bb',2)
    end()
def block():
    path('M10 54L64 78V118L11 91Z',gradient('774c2e a37545 5d3926','d'),'522e15',2)
    path('M64 78L117 54V92L64 118Z',gradient('5c3720 301e15 845a3d'),'402710',2)
    for i in range(14):
        x=14+(i*17)%94;y=63+min(x-10,118-x)//2+i*33%28
        oval(x,y,3+(i%4),1.8,'3d2a1b' if i%2 else 'efd3a6','none',1,.44)
    path('M9 48L64 74L118 48V62L107 68L104 77L98 73L83 81L79 90L73 86L64 92L42 81L36 83L31 75L10 65Z',gradient('82ad27 6f9327 195921 14521a','h'),'324818',2)
    path('M8 48L65 26L119 48L64 76Z',gradient('d5ee82 81bf2d 4b9a22','d'),'44772c',1.7)
    for x in (32,55,86):
        for i in range(4):line(f'M{x+i*3} {48+i+min(x-19,105-x)//3}l{-4+i*3} {-9+i}','aeda57' if i%2 else '538b29',1.6)
    pine(74,49,.8);pine(52,43,.56)
block();flush('mine')
def case():
    dark='3c2118'
    line('M44 40V21Q44 14 53 14H76Q85 14 85 21V40',dark,10)
    line('M44 40V21Q44 14 53 14H76Q85 14 85 21V40','966043',6)
    line('M47 18Q47 12 79 15','ecc6a0',2)
    rect(8,31,112,81,7,gradient('965538 573224 422116'),dark,2)
    for j in range(3):
        rect(13,40+5*j,102,45,4,gradient('fdf9df ced9e0'),'916641',1.2)
    for x,y,c,turn in ((26,29,'dee6ed',-22),(67,38,'303f59',27)):
        pen(x+11,y+25,turn,c)
    group('rotate(11 88 39)')
    rect(81,19,18,63,1,gradient('ffed9b d39230','h'),'765724',1.7)
    for y in range(23,72,6):line(f'M82 {y}h{8 if y%12==11 else 4}','704b23',1.6)
    end()
    rect(8,54,112,56,6,gradient('ce8e60 a15432 623220'),'512e1d',2)
    rect(12,58,104,47,4,'none','dcab79',1.4)
    for x in range(15,114,5):line(f'M{x} 61h2M{x} 102h2','f8e3ae',1.2)
    for x in (26,92):
        rect(x-4,54,14,56,2,gradient('934725 70351e'),'452415',1)
        rect(x-6,71,18,15,2,brass(),'472715',1)
        rect(x-3,75,12,7,1,'5e3119','b88237',1)
        line(f'M{x+3} 72v7','ffd781',2)
    rect(50,68,28,19,2,brass(),'532912',1)
    disc(64,77,3,'402716');line('M64 78V82','402716',2)
case();flush('apps')
def envelope():
    path('M8 49L56 14Q65 7 73 14L120 49V107H8Z',gradient('96c1da cfe4ee 416681'),'466882',2)
    group('rotate(-8 65 51)')
    paper(23,20,82,73)
    for j in range(5):line(f'M34 {37+j*7}h{32 if j==0 else 50 if j==4 else 59}','81929c',2)
    end()
    path('M8 49L63 80L120 49V106Q120 110 116 110H12Q8 110 8 106Z',gradient('fcfdff b3c3d5','d'),'506779',1.7)
    path('M10 108L57 73Q64 67 71 73L118 108Z',gradient('ffffff f6f8fa d5dfec'),'617887',1.3)
    for x in range(13,113,10):line(f'M{x} 105l3 -4','bd3530' if x%20==13 else '114888',4)
    disc(64,77,15,'772c1b')
    disc(64,75,15,radial('ff936e d42a23 820c07'),'972e1d',1)
    disc(64,75,11,gradient('bd3121 eb5539'),'751a17',1.8)
    line('M58 76L63 80L71 70','ffbea4',3)
envelope();flush('mail')
def bin_icon():
    path('M23 23L33 107Q62 123 95 107L105 23Z',gradient('d0d7de/0.65 879099/0.75 f3f9fc/0.65 68747f/0.7','h'),'71767c',1.8)
    oval(64,23,41,13,gradient('515960 a9b3bd 7e8b91','h'),'5d6770',2)
    for i in range(21):
        x=25+i*3.9
        y=23+12*math.sin(i*math.pi/20)
        u=33+i*3.1
        line(f'M{x} {y}L{u} {107+7*math.sin(i*math.pi/20)}','435258',1,.8)
        line(f'M{x+1} {y}L{u+1} {107+7*math.sin(i*math.pi/20)}','ffffff',.8,.9)
    for i in range(16):
        x=25+i*.5
        line(f'M{x} {26+i*5.1} Q64 {47+i*4.8} {128-x} {26+i*5.1}','46515a',1.3,.75)
    oval(64,23,41,13,'none',silver('h'),5);oval(64,23,40,12,'none','ffffff',1)
    line('M32 106Q64 122 96 106',silver('h'),6)
bin_icon();flush('trash')
def drive():
    path('M15 87L27 16Q28 11 35 11H93Q99 11 101 16L113 87V102Q113 108 107 108H21Q15 108 15 102Z',gradient('656b72 858b94 2b3137'),'384049',2)
    path('M15 87L27 16Q28 11 35 11H93Q99 11 101 16L113 87Z',gradient('ebf0f6 a1a8b2 f7fbff','d'),'636b71',1.4)
    rect(19,88,90,16,3,gradient('8f99a0 3b4149 727883'))
    rect(27,92,53,6,2,'1e242c','b6c6cd',1)
    disc(98,96,3,'befe57','3f623f',1.2)
    for x,y in ((32,18),(95,18),(24,78),(104,78)):
        disc(x,y,3,'6e7986','e3e7ea',1);line('M%d %dl3 -3'%(x-1,y+1),'21262c',1)
    rect(38,28,52,32,2,'e6eef5','888d91',1)
    rect(40,30,48,5,1,'5096c4')
    for i in range(13):rect(44+i*3,41,1+i%2,11,0,'5d696d')
drive();flush('drive')
# Preference pane illustrations
def desktop_mini(x,y,w,h):
    group(f'translate({x} {y}) scale({w/100} {h/60})')
    rect(0,0,100,60,1,gradient('54849d cadcea f7eddc'))
    # The same water, trees and telescope as the full-size illustration.
    path('M0 31Q24 21 49 32Q66 19 100 26V40H0Z','347581')
    path('M0 35L17 30L43 36L60 28L98 33V43H0Z','134755')
    path('M0 43Q43 36 100 41V60H0Z',gradient('d1e1ea ffffff'))
    path('M65 21H75L78 36H64Z','4b5965')
    path('M49 6Q71 9 68 30L57 34Z',gradient('a5b8c1 677781 2c444c'),'354a54',1)
    group('rotate(-17 52 20)')
    oval(52,20,9,16,gradient('204049 637782 122833','h'),'c1d3d5',1.4)
    line('M52 5L35 18L52 35M35 18H54','c8e1ef',1.5)
    end()
    for xx,yy in ((28,51),(15,45),(88,47)):path(f'M{xx} {yy-14}l-5 13h10Z','165869')
    path('M1 0H99V5L1 34Z',gradient('ffffff/0.48 ffffff/0.05'))
    end()
def monitor():
    # A cast-plastic, swivelling 4:3 monitor, with a curved glass insert,
    # inset controls, a dark rocker switch and a ventilation grille.
    oval(64,110,38,7,'414247')
    rect(25,101,78,10,4,gradient('e9e7dd aca799 8a8a84'),'5a5751',1.5)
    oval(64,99,34,7,'55575b')
    rect(36,87,56,14,4,gradient('636360 c9c5bb 6a6b66','h'),'4b4942',1.5)
    path('M11 28L25 13Q27 10 36 10H103L116 26Z',gradient('f2f1e6 9f9989'),'5b574b',1.8)
    for i in range(13):line(f'M{37+4*i} 14l-2 5','65665f',1.7)
    rect(10,22,108,78,8,gradient('efece0 d2cdbd a19f91'),'58584f',2)
    rect(15,27,98,58,8,gradient('666861 bcb6a6 fefdee'),'8b8d82',1)
    rect(19,31,89,50,6,gradient('222a32 46515a'),'33393b',1.6)
    rect(23,34,81,44,6,radial('6ad1da 16718e 192f3b'))
    path('M27 65Q38 66 42 52Q47 42 53 57Q57 73 62 48Q67 31 73 52Q79 69 85 54Q93 47 101 51','none','dcfff8',2.9)
    path('M24 54V39Q24 34 36 34H97Q103 34 102 41L24 58Z',gradient('ffffff/0.6 ffffff/0.05'))
    for i in range(6):line(f'M{24+i*3} 89v5','636058',1.5)
    for j in range(2):rect(65+10*j,89,7,5,1,'e4e3d5','66655c',1.1)
    rect(94,87,13,8,2,gradient('45463f 202623'),'ebe9dd',1.6)
    disc(89,91,2.5,'60ff2e','406729',1)
monitor();flush('screen')
def smartbook():
    # Pearl hinged lid, oval bump stops, black island keyboard, inset
    # touchpad and a deeply tapered front edge, like the Sylvania.
    rect(12,9,104,76,6,gradient('fffdf5 d9d6c8 a4a49c'),'46463e',1.7)
    rect(20,17,88,54,2,'222728','87877c',1.5)
    desktop_mini(22,19,84,50)
    for x in (17,100):
        for y in (12,74):rect(x,y,10,3.2,1.6,'393934')
    rect(54,74,20,3,1,'595b57')
    path('M12 81H116L124 106Q125 114 118 115H9Q3 114 4 106Z',gradient('858173 f1eee4 c7c5b7 737569'),'494c46',1.8)
    path('M16 86H112L116 101H12Z',gradient('101619 393a37'),'363933',1.3)
    for j in range(4):
        for k in range(12):rect(17+7.9*k-j*.7,87+j*3.7,6.4,2.45,.4,gradient('606362 161817'))
    for x in (21,93):
        rect(x,79,15,7,2,gradient('86867a fffef3 9b9c96'),'848079',1)
    rect(50,103,27,7,1,gradient('a5a497 e2dfd1'),'77776b',.8)
    line('M50 109H77','75736a',1)
    line('M11 111H116','fefeff',1.6);disc(103,106,1.7,'46be31');disc(109,106,1.7,'459fd2')
smartbook();flush('laptop')
rect(10,14,108,90,5,gradient('ffffff e1e3e8'),'596578',2)
rect(10,14,108,15,4,gradient('fafafb 9c9ea9'),'6f7b84',1)
for i in range(3):rect(14+i*9,18,7,7,1,gradient('ffffff 8a949f'),'465264',1)
rect(16,33,34,65,1,'c4d4e3');rect(16,47,34,10,0,gradient('5993df 215ea9'))
for i in range(5):
    rect(21,37+i*12,5,6,1,'6a95bd')
    line('M29 %dh16'%(40+i*12),'ffffff' if i==1 else '4e5b6b',1.6)
rect(58,39,47,12,5,gradient('e1f5ff 529aff 8ad1ff'),'4278b2',1)
for i in range(3):
    rect(58,58+i*12,8,8,1,gradient('b2d7f8 256ac5' if i!=1 else 'e4eaee ffffff'),'697281',1)
    if i!=1:line('M59 %dl2 3l6 -7'%(61+i*12),'112434',1.5)
    line('M70 %dh33'%(62+i*12),'707a88',1.5)
flush('general')
def speaker():
    path('M13 48Q11 44 21 39L43 39L84 14V110L42 84H20Q13 82 13 76Z',gradient('36434d 939daa 48545c 17202b'),'132631',2)
    path('M25 42V82L42 83V41Z',gradient('b0b6ba 6d7984 19202b'))
    oval(82,62,27,49,silver(),'353f49',2)
    oval(82,62,22,44,gradient('101416 38404e 798592'),'030405',2)
    oval(73,62,12,19,radial('dee9fb 76828f 142131'),'0c161f',1)
    for i in range(3):
        group('translate(%d 0)'%(11*i))
        line('M89 %dQ%d 62 89 %d'%(47-7*i,99+i*7,77+7*i),'163c66',5)
        line('M89 %dQ%d 62 89 %d'%(47-7*i,99+i*7,77+7*i),'7ad7ff',2.7)
        end()
speaker();flush('speaker')
group('rotate(-9 65 65)')
path('M13 36H111L121 92Q120 101 114 101H13Q7 101 6 94Z',gradient('f8fcfe e6e9ed bdc3cc 8c96a4'),'56606a',2)
for j in range(5):
    for i in range(11):
        if j==4 and 3<=i<=7:continue
        x=17-j*1.35+i*(8+j*.24);y=41+j*10
        rect(x,y,7 if j!=4 else 7.8,8.5,1,gradient('4b525a 10171c'),'3d4245',1)
        line(f'M{x+2} {y+3}h2','e3e7eb',.9)
rect(39,81,43,8,1,gradient('414852 14181b'),'40474f',1)
end();flush('keyboard')
group('rotate(28 64 62)')
rect(31,8,66,107,32,gradient('848f9e eeeff5 9fa6b1 68727a','h'),'6b757f',1.6)
rect(33,6,62,102,31,radial('ffffff fefeff e0e4ea bac3ce',.58,.3,.84),'929eab',1)
line('M64 8V46M36 44Q64 51 92 44','a5adb2',1.6)
rect(59,17,10,23,5,gradient('75818d 5d6872 dbe4ee'),'58616a',1)
for i in range(5):line('M60 %dh7'%(21+3*i),'929ba2',1)
end();flush('mouse')
lens(64,62,54,radial('a2def8 348edf 00579e 0a2548'))
for j in range(3):
    r=32-j*11
    line(f'M{64-r} {52+j*11}q{r} {-r*.84} {2*r} 0','082e56',10)
    line(f'M{64-r} {51+j*11}q{r} {-r*.84} {2*r} 0','ffffff',7.5)
disc(64,86,6,'ffffff');shine(64,62,1)
flush('wifi')
group('rotate(18 64 65)')
rect(49,81,30,32,10,gradient('464952 fdfdfd 656d73 464d52','h'),'39424c',2)
for yy in (91,97,103):rect(47,yy,34,5,2,silver('h'),'404a52',1)
path('M48 86C48 67 25 69 25 43C25 -3 103 -3 103 43C103 69 80 67 80 86Z',radial('ffffff fffedf ffe370 f5ac22 d18b17'),'ba7f12',2)
line('M59 84L54 47L60 51L65 46L70 51L75 47L69 84','a5630e',1.7)
line('M35 49Q31 28 52 20','ffffff',6,.82)
end();flush('power')

# Desktop accessories. Materials repeat across applications, while each
# object has a different silhouette even at a small size.
def palette():
    path('M43 18C10 24 -4 69 17 97C36 121 90 118 83 94C79 77 85 64 106 63C135 57 111 4 43 18Z',gradient('c36f30 ffc777 b56a2d 7c3813','d'),'672e16',2)
    path('M43 15C10 21 -4 66 17 94C36 118 90 115 83 91C79 74 85 61 106 60C135 54 111 1 43 15Z',radial('ffe5b0 f6c574 ca8347'),'8c4f18',1.7)
    for x,y,c in ((88,35,'9232ac'),(60,28,'e32921'),(35,39,'faad09'),(23,63,'5fc11d'),(33,86,'0e8ed7'),(55,96,'0036a3')):
        disc(x,y+2,9,'894d20')
        disc(x,y,9,radial('ffffff '+c+' '+c+' 3d2f29',.27,.24,.89))
        oval(x-2,y-4,4,1.2,'ffffff','none',0,.75)
    oval(61,56,10,13,gradient('73451a 8c5e38 b37f3f'),'ffe1b2',1.5)
    group('translate(86 68) rotate(34)')
    path('M-8 16Q-7 -30 -3 -63Q0 -75 3 -63Q7 -30 8 16Z',gradient('031323 1765a4 8bbeee 164572 020911','h'),'233448',1)
    rect(-8,5,16,20,2,silver('h'),'46484c',1.5)
    path('M-7 25C-14 40 0 39 -10 55Q16 48 7 25Z',gradient('2c160d 6b391b d28548 411b0f','h'),'3b2010',1.2)
    path('M-9 54Q6 50 10 37L0 40Z',gradient('fb5346 b3101e'))
    end()
palette();flush('paint')
def book():
    path('M6 30Q31 20 64 35Q87 20 122 30L122 106Q87 98 64 113Q31 98 6 106Z',gradient('ca713e 8c3726 642720'),'4a2821',2)
    for off in (10,6,3,0):
        group(f'translate(0 {off})')
        for side in range(2):
            if side:group('translate(128 0) scale(-1 1)')
            path('M12 19Q42 9 64 28V98Q44 82 12 92Z',gradient('b6aa92 fff3c9 fff8df ebd6ab 957950','h'),'a69372',1.5)
            if side:end()
        end()
    for x in (20,72):
        for j in range(9):
            line(f'M{x} {32+j*5.5}q15 -3 27 {4 if x<64 else -2}','674531',1.6,.93)
    path('M91 18L104 16V75L98 69L91 77Z',gradient('d0221e db2920 712820','h'),'982415')
book();flush('story')
def help_book():
    group('rotate(-8 64 64)')
    rect(21,13,87,101,6,'144370','032c50',2)
    rect(25,20,81,90,4,gradient('b3aa87 fffff2 a19e88'),'726a5b',1)
    rect(19,10,86,94,6,gradient('052451 0c4c91 2077cf 1456ae','h'),'102e53',2)
    rect(34,16,65,81,3,'none','ffdd86',1.7)
    line('M28 14V101','7dbdfa',2,.6)
    for j in (25,31,80,86):line(f'M21 {j}h9','f2d590',2.5)
    line('M50 45C50 21 90 27 79 49C75 55 65 54 65 66','152c63',10)
    line('M50 43C50 19 90 25 79 47C75 53 65 52 65 64','fffdf5',9)
    disc(65,79,5.5,'fffdf5')
    end()
help_book();flush('guide')
def film():
    rect(13,40,104,69,4,gradient('32343b 161822 353942'),'141823',2)
    rect(18,55,94,48,2,gradient('802328 e33d2b 9a140e'),'050e17',1.4)
    path('M55 62L83 79L55 96Z',gradient('ffffff e1e9ed'),'722b24',1.6)
    path('M18 56H112L112 68Q69 83 18 72Z','ffffff','none',1,.22)
    for j in range(2):
        if j:group('rotate(-14 14 38)')
        top=37-j*19
        rect(12,top,106,17,2,gradient('5d6372 181b22'),'171c26',2)
        for k in range(4):
            x=27+23*k
            path(f'M{x} {top+1}l-9 15h11l9 -15Z',gradient('ffffff c4d3e2'))
        if j:end()
    disc(19,36,6,silver(),'191d25',2)
film();flush('video')
def bubbles():
    path('M12 84C-4 47 60 25 83 59C92 75 84 102 55 102L30 115L32 99Q16 94 12 84Z',radial('ffffff d7edfc 9babb9'),'49535c',1.6)
    path('M40 64C11 17 95 -3 117 37C127 56 112 72 100 77L105 95L81 81Q56 85 40 64Z',radial('73e7ff 24a6ec 0f579f'),'0d5384',1.9)
    path('M38 44C38 8 108 11 117 44Q83 33 65 43Q49 48 38 44Z',gradient('ffffff/0.95 ffffff/0.14'))
    for x in (57,76,95):
        disc(x,54,6.5,'13456e');disc(x,52,6.4,'ffffff')
bubbles();flush('message')
def megaphone():
    group('rotate(-15 64 62)')
    path('M29 65L46 64L54 103Q46 111 36 107Z',gradient('263850 45566f 151f28','h'),'0e2030',2)
    rect(7,42,41,34,9,gradient('ff7052 f7441e 98240c'),'712210',2)
    for i in range(3):line(f'M{13+5*i} 51v15','762815',2)
    path('M31 41Q60 38 95 18V101Q65 79 31 76Z',gradient('9aabbb fffeff eaf4ff 76879b'),'2e455e',1.6)
    oval(96,59,21,44,gradient('ff7553 982310'),'801b18',1.4)
    oval(96,59,15,38,gradient('0e141c 6d8190','d'),'630e08',1.3)
    oval(88,59,7,15,gradient('fafafa 80858b'),'071322',1)
    end()
megaphone();flush('channels')
def server():
    for i in (2,1,0):
        y=34+24*i
        path(f'M16 {y}l15 -18h64l16 18Z',gradient('b7c6d6 f2f6fb'),'465666',1.6)
        rect(15,y,97,26,4,gradient('eef6ff a8b4c3 838b95'),'3c4651',2)
        rect(21,y+6,84,14,3,gradient('0f1820 283845'),'4f606e',1)
        for j in range(12):line(f'M{27+j*4} {y+9}v8','607181',1.8)
        disc(88,y+12,3,radial('fff2b0 ff9a00 7d3a08'))
        disc(98,y+12,3,radial('faffca 6aff00 175916'))
server();flush('host')
def link_icon():
    group('rotate(36 64 62)')
    for y in (6,55):
        rect(42,y,44,62,17,'none','37465a',14)
        rect(42,y,44,62,17,'none',silver('d') if y==6 else brass('d'),11)
        rect(40,y-2,44,62,17,'none','ffffff',1.3,.8)
    line('M64 49v25','243344',16)
    rect(58,44,12,35,6,silver('h'),'273847',1)
    end()
link_icon();flush('link')

def harbor():
    lens(64,63,54,gradient('123d6f 628ac3 bfc3df ffcd78 2469a8 054078'))
    disc(90,65,13,radial('fffee3 fff47e ffad3f'))
    for a in range(4):
        y=87+5*a
        line(f'M{25+a*5} {y}q9 -3 18 0t18 0t18 0t18 0','ffffff' if a%2==0 else '96b3da',2,.75)
    path('M36 96L44 41H63L71 96Q54 100 36 96Z',gradient('bbbbb7 fffff2 e3d5bd bba994 6d605c','h'),'4b3741',1.8)
    path('M42 56H65L67 74H39Z',gradient('d14128 fe6846 ac231a 651b1a','h'))
    rect(37,38,33,6,2,'102438')
    rect(43,22,21,16,2,radial('ffffee ffea50 f08210'),'1f3243',2)
    path('M38 22L53 9L69 22Z',gradient('f27753 8d2d19 5a2816','h'),'263441',2)
    path('M60 26L110 39L106 70L61 35Z',gradient('fff894/0.85 ffffdf/0','d'))
    rect(49,80,8,16,3,'33343c')
    shine(64,63,1)
harbor();flush('harbor')
def rivet():
    for x in (13,91):rect(x,73,23,34,6,gradient('050809 202326 17181a','h'),'161617',1.8)
    r=gradient('ff8367 ee2f1a 962719')
    for x in (6,102):rect(x,49,20,10,4,r,'6d100a',1.5)
    path('M10 82V63L24 51L36 29Q64 22 92 29L104 51L118 63V83L110 96H18Z',gradient('ffaca0 cc1915 8d150c ed3720 b41712 4d1110'),'4e1d19',2)
    path('M29 52L39 32Q64 28 89 32L99 52Z',gradient('acc2ca 466282 121e2e'),'241a23',2)
    path('M34 49L41 33L72 32L49 49Z','ffffff','none',0,.3)
    path('M23 58Q62 48 105 58L89 65H39Z',gradient('ffc2af fd361d'))
    for n in (0,1):
        if n:group('translate(128 0) scale(-1 1)')
        path('M14 63L38 69L34 78L16 74Z',gradient('ffffff e9faff 82949a'),'8b332d',2)
        disc(25,71,5,radial('ffffff eaffff d1c491'))
        rect(16,83,17,5,2,'171720')
        if n:end()
    path('M38 73H90L84 88H44Z',gradient('161d27 2a3039'),'5f1308',2)
    for x in range(45,84,6):line(f'M{x} 76v8','747982',1.4)
    line('M18 94H109','d0dbe7',2)
rivet();flush('rivet')
def stadium():
    group('rotate(-11 64 64)')
    rect(14,15,100,94,6,gradient('4a2712 aa6d33 552a0e'),'412319',2)
    rect(15,11,98,91,6,gradient('baf09a 23763d'),'164f24',1.7)
    for i in range(5):rect(21+18*i,17,9,79,0,'26793b','none',0,.32)
    rect(21,18,85,77,1,'none','f6ffdc',2)
    disc(64,56,18,'none','fcfffd',2)
    line('M64 18V95M21 37H36V75H21M106 37H91V75H106','fcfffd',2)
    for x,y,c in ((42,30,'1079ff'),(54,66,'1079ff'),(81,78,'ff401d'),(80,47,'ff401d')):
        disc(x,y+2,11,'182b18','none',0,.55)
        disc(x,y,10,radial('ffffff '+c+' 131b26'),'ffffff',1)
    end()
stadium();flush('tag')
def relay():
    rect(13,13,102,99,8,gradient('395244 023126'),'1f251d',2)
    rect(17,16,94,92,5,gradient('508b77 12554c 113839','d'),'82ab98',1.4)
    for i in range(4):
        line(f'M{24+i*5} 105V79L{31+i*5} 72V48L{25+i*5} 42V21','bad0a4',1.7,.75)
        line(f'M{86+i*5} 21V39L{75+i*5} 50V78L{81+i*5} 84V105','9ddcad',1.4,.68)
    line('M36 38H64V86H92','141c23',13)
    line('M36 38H64V86H92',brass('d'),9)
    for x,y,c in ((36,38,'ff8b24'),(64,62,'93ff65'),(92,86,'47bdff')):
        disc(x,y,16,silver(),'162322',2)
        disc(x,y,12,radial('ffffff '+c+' 123746',.35,.27,.83),'1d2120',1)
        oval(x-2,y-6,7,2,'ffffff','none',0,.69)
relay();flush('relay')
def sail():
    lens(64,63,54,gradient('094982 4cb8e5 e1fdff 027494 09244a'))
    path('M23 82Q64 90 108 75L94 90L40 96Z',gradient('975936 5c2716'),'46311b',1.5)
    line('M26 84L100 80','ffe9d1',2)
    line('M65 10V85','403b38',3)
    path('M62 15L61 77L24 79Q51 57 62 15Z',gradient('ffffff fffcf8 d3dce9','h'),'6b7a86',1.2)
    path('M69 24Q91 39 101 70L69 76Z',gradient('ed4727 ffbb42 ef452b','h'),'9e3621',1)
    for i in range(3):
        y=95+i*4
        line(f'M{34+i*5} {y}q6 -6 15 -1t15 -1t14 -1t12 -1','c7eeff' if i else 'ffffff',2)
    shine(64,63,1)
sail();flush('sail')
def signal():
    lens(64,61,54,radial('0a6265 123135 0b1318'))
    for r in range(12,48,11):disc(64,61,r,'none','75deac',1.4,.7)
    for axis in range(0,180,45):
        group(f'rotate({axis} 64 61)');line('M64 15V106','68d89c',1.2,.58);end()
    path('M64 61L66 15Q98 16 106 44Z',gradient('70ffbf/0 74ffd0','d'))
    line('M64 61L106 44','caffde',2)
    for x,y in ((46,37),(79,48),(67,85)):
        disc(x,y,9,radial('aaffc6 00e480/0'));disc(x,y,4,'e5ffb1')
    shine(64,61,1)
signal();flush('signal')
def pier():
    group('rotate(11 64 61)')
    rect(11,33,106,59,22,gradient('f26d51 891b1e 4c1118'),'5a1416',2)
    rect(12,26,104,60,21,gradient('ff6644 ec3226 9c1519'),'781911',1.7)
    line('M18 47Q21 30 38 30H93','ffcfb8',3,.77)
    for x,y in ((76,61),(94,49)):
        disc(x,y,9,'451917');disc(x,y-3,7,radial('fff8c9 f69f0d 933d0b'),'d27113',1)
    path('M22 49H33V38H46V49H57V62H46V73H33V62H22Z',gradient('777680 1d1f24 393e43'),'161519',1.6)
    disc(40,55,5,'292a31')
    end()
pier();flush('pier')
# Illustrate the activity itself without tracing a game's art.
def boot():
    path('M35 11L88 23L81 55Q80 66 105 77Q119 84 117 99L111 108L18 104L12 94L25 58Z',gradient('74c1ff 1b629e 0c2948 294065'),'182334',2)
    path('M18 79L42 74Q61 66 73 76L98 74L113 85L113 97L13 95Z',gradient('b65d1e f8a73d a4480c'),'6a3008',1.4)
    path('M12 90Q70 99 117 92V106Q57 111 12 103Z',gradient('383b41 1e2125 384455'),'15181c',2)
    for i in range(10):line(f'M{18+i*10} {102+(i>2)*2}v6','232831',5)
    for j in range(3):
        group(f'translate({75+j*j} {32+15*j}) rotate({13+j*10})')
        rect(-23,0,33,8,3,gradient('fff7f2 c0dced'),'27354a',1.6)
        rect(-21,0,6,8,1,'f19218')
        end()
    path('M28 19L31 9L93 19L91 30Z',gradient('ffffff c1d3e0'),'344861',1.7)
    disc(38,57,11,silver(),'182740',1.8);disc(38,57,6,'178ad7')
    line('M8 113L110 111','effaff',3)
boot();flush('boot')
def downhill():
    lens(64,62,54,gradient('034c9a 73bbec f0faff dceef1 81b3e1'))
    path('M17 57L48 25L63 48L74 32L108 61Q62 64 27 89Z','f8fdff')
    path('M48 25L63 48L50 53L43 66L30 72L45 45L38 48Z','86a5c9')
    path('M26 73Q47 55 112 53Q107 94 73 106L40 100Z',gradient('ffffff d5edfa 76a4cc','d'))
    path('M34 97Q84 78 83 58Q108 75 57 106Z','ffffff')
    for x,y,s in ((85,31,.62),(32,43,1)):
        group(f'translate({x} {y})scale({s})')
        line('M4 0L12 50','485a6e',4)
        path('M5 1L38 8L8 21Z',gradient('ff6850 c21709'),'8b2d1b',1)
        end()
    shine(64,62,1)
downhill();flush('slope')
def wheels():
    disc(63,63,52,gradient('5d626d 17181b 0d0c0e 48494f'),'131721',2)
    for i in range(28):
        group(f'rotate({i*360/28} 63 63)');line('M59 14l6 7','77797c',3,.63);end()
    disc(63,63,35,silver(),'060508',2)
    disc(63,63,29,'16242e','798c95',3)
    for a in range(0,360,60):
        group(f'rotate({a} 63 63)')
        path('M54 37L60 63H66L71 37Z',silver('h'))
        end()
    disc(63,63,10,brass(),'4b3623',2)
    group('rotate(19 90 66)')
    line('M80 9V101','0b1316',5)
    for j in range(4):
        for k in range(4):
            rect(80+9*k,11+9*j,9.1,9.1,0,'ffffff' if (k+j)%2 else '202328')
    line('M80 9V100','f1f5f9',1.7)
    end()
wheels();flush('wheel')

# A low-angle RT-64 silhouette for a dark nameplate. At 24 pixels the
# feed, the white rim and the pedestal need separate negative spaces.
def telescope():
    group('translate(2 8) scale(.94 .89)')
    deep='152c3b'
    steel=gradient('e6f9ff abc5d3 526c7d 284457','h')
    path('M50 110L61 66H85L100 110Z',steel,deep,4)
    path('M63 103L71 79L82 103Z',deep)
    rect(40,104,70,10,3,gradient('ffffff a7c0d0 5d7b94'),deep,3)
    disc(79,70,17,silver(),deep,3)
    disc(79,70,10,gradient('516b78 142932'),'e0f5ff',2.5)
    path('M12 62Q52 110 87 71Q116 41 85 10Z',gradient('f6fbff dbe9ef a1b5c8 7a94a3 42596a','d'),deep,3)
    line('M22 72Q69 92 91 55M72 23Q97 56 79 72M39 47Q45 74 79 74','516b7e',3)
    group('rotate(-36 49 37)')
    oval(49,37,49,16,gradient('6c8796 315267 072a46'),'132f44',5)
    oval(49,37,48,16,'none','f6ffff',4.8)
    line('M12 45Q42 57 83 46','c4f1ff',3.1)
    end()
    line('M18 58L24 11L82 15M24 11L51 40',deep,7)
    line('M18 58L24 11L82 15M24 11L51 40','eaf7ff',3.8)
    rect(15,5,20,15,3,gradient('fff4a0 f2a541'),'422f1f',2.5)
    line('M42 107H106','ffffff',2.5)
    end()
telescope();flush('dish')
def spyglass():
    group('rotate(-44 62 56)')
    rect(53,78,18,58,6,gradient('1c2832 7990aa 233142 0b1728','h'),'202b39',3)
    rect(50,89,24,10,3,brass(),'493a21',2)
    disc(62,52,42,silver(),'233542',5)
    disc(62,52,34,radial('eafcff 87dfff 298cbc 194960'),'213747',4)
    oval(65,38,23,12,gradient('ffffff ffffff/0.15'))
    end()
spyglass();flush('magnifier')
def pair():
    for x,y in ((6,14),(35,42)):
        rect(x,y,84,65,7,gradient('fcffff d4dce4 8295a5'),'1b3550',5)
        rect(x+6,y+17,72,42,1,gradient('005986 50b2e1 a3e4ff'),'0e4b76',2)
        disc(x+74,y+9,4,'b72610')
        line(f'M{x+7} {y+9}h27','546988',3)
pair();flush('windows')
def monitor_icon():
    rect(7,15,114,96,9,silver('d'),'203140',4)
    rect(14,22,100,82,6,gradient('091c28 285267 0a232b'),'20313e',4)
    for z in range(29,103,17):
        line(f'M{z} 25V98M18 {z}H108','a9d6e6',1.6,.33)
    line('M19 70H37L48 44L58 87L74 31L85 72L92 60H109','a3ff82',6)
    path('M15 25H112V43L15 64Z',gradient('ffffff/0.42 ffffff/0'))
monitor_icon();flush('trace')
def volume(on):
    path('M11 42L33 42L70 14V112L33 84H11Z',gradient('232d3e 8eafc2 324656 132636'),'0a2235',4)
    rect(9,41,31,45,4,gradient('dbeefc 6d889e 234460'),'223341',3)
    line('M18 45V80M26 45V80','385060',3)
    line('M68 18V106','a0c3d9',4)
    if on:
        for i in (0,1):
            a,b=82+14*i,20+12*i
            line(f'M{a} {63-b}q{b} {b} 0 {b*2}','185d87',8)
    else:
        line('M81 43L115 79M81 79L115 43','ffffff',16)
        line('M81 43L115 79M81 79L115 43','c1382c',11)
volume(True);flush('audio')
volume(False);flush('quiet')
def chatpad():
    # A little enamel conversation bubble and an ivory gamepad. The
    # two indigo sticks remain distinct in the 20-pixel task strip.
    shape='M9 56C9 27 34 12 64 12C97 12 119 30 119 56C119 84 94 100 69 100L37 116L42 96C23 90 9 75 9 56Z'
    group('translate(0 3)')
    path(shape,gradient('8996c1 18204a'),'141c44',2)
    end()
    path(shape,radial('9bacff 5b65ed 343eac',.40,.20,.74),'283075',2)
    line('M12 53C16 11 83 -1 110 34','c4d9ff',2.4,.81)
    line('M44 109L68 97Q105 95 114 67','6f88fc',2,.94)
    path('M15 49C22 9 98 0 114 48Q98 40 66 47Q29 55 15 49Z',gradient('ffffff/0.79 ffffff/0.04'))
    pad='M29 70Q32 45 43 39Q51 35 58 41H71Q81 34 89 41Q99 48 101 73Q100 89 87 81L77 71Q64 75 52 71L41 82Q26 88 29 70Z'
    group('translate(0 4)')
    path(pad,'878fae','24296c',3)
    end()
    path(pad,gradient('ffffff f4f7ff c8d2ea'),'434e93',1.7)
    line('M34 59Q40 35 56 44H72Q90 35 96 62','ffffff',2.5)
    for x in (48,81):
        disc(x,57,9,'ffffff')
        disc(x,56,8.4,'34396e')
        disc(x,56,6.6,radial('9ea9ff 4851aa 222d68'))
        oval(x-1.7,53.1,3.1,1.5,'e8f0ff','none',1,.75)
    line('M60 64Q64 67 69 64','7f89ab',2.4)
chatpad();flush('discord')
# Kalyazin shell. A smoke-glass console in a nickel frame, with an
# ivory prompt and a lit amber cursor. No OS or product logo.
def terminal():
    rect(6,16,116,94,10,gradient('bac4ce 44545e 1e2e34 8996a0'),'202e38',2.7)
    rect(6,14,116,92,9,gradient('eef5fb 93a4af 5c6873 d7e0e6','d'),'344654',2)
    rect(8,16,112,88,7,'none','ffffff',1.6,.86)
    rect(12,20,104,80,5,gradient('040e12 586772'),'293841',2)
    rect(15,23,98,74,4,radial('184454 102735 06181f',.37,.32,.76),'06151c',1)
    for y in range(29,95,4):
        line(f'M19 {y}H109','64bdba',.8,.14)
    path('M16 26Q16 24 20 24H109Q112 24 112 27V40Q91 57 16 61Z',
         gradient('d9f9ff/0.28 a9d9f7/0.05'))
    for color,stroke,alpha in [('57ffd2',14,.12),('94ffe8',10,.28),('e1fff7',7.6,1)]:
        line('M33 41L54 56L33 71',color,stroke,alpha)
    rect(59,67,32,10,2,'ffa63a','ffd06b',5,.17)
    rect(60,68,30,8,1,gradient('fff4b7 ffb541'),'ffc95c',1)
    line('M20 98H108','f0ffff',1,.6)
    line('M18 108H110','182837',1.8,.8)
terminal();flush('terminal')
# All drawing happens on the build host. Store only the drawn span of each
# row. Coordinates are in pixels, coverage uses five bits (+32 for solid).
ids=[];spans=[];colors=[];coverage=[]
for name,icon in list(icons.items())+list(large.items())+list(small.items())+list(badge.items()):
    if icon.width==56:ids.append('ART_'+name.upper())
    pic=icon.load()
    for j in range(icon.height):
        active=[i for i in range(icon.width) if pic[i,j][3]>=5]
        x,y=(min(active),max(active)+1) if active else (0,0)
        spans.append((len(colors),x,y))
        for i in range(x,y):
            r,g,b,a=pic[i,j]
            colors.append(((r*31+127)//255)<<11|((g*63+127)//255)<<5|((b*31+127)//255))
            coverage.append((a*32+127)//255)
lines=['/* Generated by art/desktop_icons.py. */','#ifndef SMART_GLASS_ART','#define SMART_GLASS_ART','enum GlassArt {']
lines.extend('    '+a+',' for a in ids)
lines.extend(['    ART_COUNT','};','#endif'])
(root/'src/ui/glass-art.h').write_text('\n'.join(lines)+'\n')
pack=['/* Generated by art/desktop_icons.py. */','static const ArtSpan art_rows[]={']
for j in range(0,len(spans),7):pack.append(''.join('{%d,%d,%d},'%t for t in spans[j:j+7]))
for dtype,key,arr in [('Pixel','art_color',colors),('uint8_t','art_opacity',coverage)]:
    pack.append('};\nstatic const '+dtype+' '+key+'[]={')
    for i in range(0,len(arr),28):pack.append(','.join(map(str,arr[i:i+28]))+',')
pack.append('};')
(root/'src/ui/glass-art.inc').write_text('\n'.join(pack)+'\n')
proof=Image.new('RGB',(8*84,88*((len(icons)+7)//8)),(201,214,224))
d=ImageDraw.Draw(proof)
for j,(name,icon) in enumerate(icons.items()):
    x,y=j%8*84,j//8*88
    proof.paste(icon,(x+14,y+3),icon)
    d.text((x+42,y+67),name,anchor='mm',fill=(35,47,52))
proof.save(outdir/'icons.png')
print('%d originals, %d bytes'%(len(ids),len(colors)*3+len(spans)*8))
