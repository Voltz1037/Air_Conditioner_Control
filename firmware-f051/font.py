import re
from pathlib import Path
from PIL import Image,ImageFont,ImageDraw
import sys
font=ImageFont.truetype(sys.argv[1] if len(sys.argv)>1 else 'C:/Windows/Fonts/simsun.ttc',13)
chars=sorted(set(chr(i) for i in range(32,127))|set(re.findall(r'[\u3400-\u9fff]',Path('ui.c').read_text(encoding='utf-8'))))
rows=[]
for c in chars:
    im=Image.new('1',(13,16));ImageDraw.Draw(im).text((0,0),c,font=font,fill=1)
    b=[sum(im.getpixel((x,y+k*8))<<y for y in range(8)) for k in range(2) for x in range(13)]
    rows.append('{%d,{%s}}'%(ord(c),','.join(map(str,b))))
Path('glyphs.h').write_text('static const struct {unsigned short code;unsigned char data[26];} glyph[]={\n'+',\n'.join(rows)+'\n};\n#define GLYPHS (sizeof glyph/sizeof glyph[0])\n')
