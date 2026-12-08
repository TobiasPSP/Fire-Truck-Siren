"""Generate original 32x16 icon masks for a 2:1 pixel aspect correction."""
from PIL import Image, ImageDraw
from pathlib import Path
import math
out=Path(__file__).resolve().parents[1]/'include/status_icons.h'
icons=[]
# Design in square 32x32 coordinates; compress vertically by two.
for i in range(4):
 im=Image.new('1',(32,32));d=ImageDraw.Draw(im)
 if i==0:
  d.rounded_rectangle((7,10,24,24),radius=6,fill=1)
  d.rectangle((5,25,26,28),fill=1)
  for xy in [(15,2,15,7),(3,7,7,11),(24,7,28,3),(1,17,5,17),(26,17,30,17)]:d.line(xy,fill=1,width=3)
 elif i==1:
  d.ellipse((3,3,28,28),outline=1,width=2)
  d.ellipse((14,14,17,17),fill=1)
  for a in range(0,360,60):
   pts=[]
   for r,t in [(5,a-8),(8,a-24),(10,a+8),(5,a+12)]:
    pts.append((16+r*math.cos(math.radians(t)),16+r*math.sin(math.radians(t))))
   d.polygon(pts,fill=1)
 elif i==2:
  pts=[(x,16-10*math.sin(2*math.pi*(x-2)/27)) for x in range(2,30)]
  d.line(pts,fill=1,width=4,joint='curve')
 elif i==3:
  d.ellipse((1,11,10,20),fill=1)
  # Flared trumpet, with curved bell rather than a speaker cone.
  top=[(x,13-10*((x-12)/17)**3) for x in range(12,30)]
  bottom=[(x,19+10*((x-12)/17)**3) for x in reversed(range(12,30))]
  d.polygon(top+bottom,fill=1);d.rectangle((28,3,30,29),fill=1)
 # OR each vertical pixel pair to avoid losing thin strokes.
 small=Image.new('1',(32,16))
 for y in range(16):
  for x in range(32):small.putpixel((x,y),int(bool(im.getpixel((x,2*y)) or im.getpixel((x,2*y+1)))))
 icons.append(small)
def arr(im):return '{'+','.join(f'0x{sum(int(im.getpixel((x,y)))<<x for x in range(32)):08x}u' for y in range(16))+'}'
out.write_text('#pragma once\n#include <stdint.h>\nnamespace status_art {\nstatic constexpr uint32_t ICONS[4][16]={\n'+',\n'.join(arr(im) for im in icons)+'\n};\n}\n')
