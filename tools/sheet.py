# contact sheet: python tools/sheet.py out.png a.bmp b.bmp ...
import sys
from PIL import Image, ImageDraw
ims=[Image.open(f).convert('RGB') for f in sys.argv[2:]]
w=max(i.width for i in ims); h=max(i.height for i in ims); cols=min(3,len(ims)); rows=(len(ims)+cols-1)//cols
s=Image.new('RGB',(cols*w,rows*(h+12)),(40,40,40)); d=ImageDraw.Draw(s)
for k,(f,i) in enumerate(zip(sys.argv[2:],ims)):
    x=(k%cols)*w; y=(k//cols)*(h+12); s.paste(i,(x,y+12)); d.text((x+2,y),f.split('/')[-1],fill=(255,255,0))
s.save(sys.argv[1])
