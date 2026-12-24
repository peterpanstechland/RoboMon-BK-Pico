"""Build glyphs for the 320x320 display. Generated data stays in out/.

The 16 px set covers GB2312, so it is stored 1 bit per pixel. A 2 bit copy
does not fit in the AP flash region once the official TLS session is linked.
Titles stay 2 bit; there are only a few of them.
"""
from pathlib import Path
import os, hashlib, sys
from PIL import Image, ImageDraw, ImageFont
root = Path(__file__).resolve().parent
font = Path(os.environ.get('XZ_CJK_FONT', 'C:/Windows/Fonts/NotoSansSC-VF.ttf'))
def generate(dst):
    titles=(root/'panel_draw.h').read_text(encoding='utf8').split('panel_titles[UI_COUNT]=',1)[1].split('};',1)[0]
    stamp = hashlib.sha256(Path(__file__).read_bytes()+font.read_bytes()+titles.encode()).hexdigest()
    if dst.exists() and dst.open(encoding='ascii').readline().strip()=='// '+stamp:
        return
    codes = set(range(32,127))
    codes.update(map(ord, '，。、！：；（）【】《》“”‘’？…—·％℃￥→×＋－／～'))
    for row in range(0xb0,0xf8):
        for col in range(0xa1,0xff):
            codes.update(map(ord,bytes([row,col]).decode('gb2312','ignore')))
    with dst.open('w',encoding='ascii') as out:
        print('// '+stamp,file=out)
        print('// Display bitmaps from Noto Sans SC. See FONT-LICENSE.txt',file=out)
        for name,sz,weight,charset in [('small',16,550,codes),('large',28,750,{ord(c) for c in titles if ord(c)>127})]:
            face=ImageFont.truetype(str(font),sz)
            face.set_variation_by_axes([weight])
            print(f'static const uint16_t {name}_code[]={{',file=out)
            charset=sorted(charset)
            for i in range(0,len(charset),16):
                print(','.join(map(str,charset[i:i+16]))+',',file=out)
            print('};',file=out)
            print(f'static const uint8_t {name}_data[][{sz*sz//8 if name=="small" else sz*sz//4}]={{',file=out)
            for cp in charset:
                im=Image.new('L',(sz,sz))
                draw=ImageDraw.Draw(im)
                draw.text((sz//2,sz//2),chr(cp),anchor='mm',font=face,fill=255)
                a=im.tobytes()
                if name=='small':
                    b=[sum((a[i+k]>=43)<<(k) for k in range(8)) for i in range(0,len(a),8)]
                else:
                    b=[sum(((a[i+k]+42)//85)<<(2*k) for k in range(4)) for i in range(0,len(a),4)]
                print('{'+','.join(map(str,b))+'},',file=out)
            print('};',file=out)
if __name__=='__main__':
    generate(Path(sys.argv[1]))
