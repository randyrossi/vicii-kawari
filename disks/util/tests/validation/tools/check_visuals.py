"""Pixel checks for the supplied headless PAL renderer configuration.

Calibrate the 16 rendered RGB values from the 320-mode swatch centers, check
they match the requested RGB palette to within two quantization levels, then
compare every active pixel in the three packed modes and the sprite overlay.
This avoids using an unrelated stock VICE palette as an oracle.
"""
import argparse
import json
from pathlib import Path
from PIL import Image


def composite_check(folder,color):
    """Screen 9: 40-column text, 16 bars of reverse spaces, column x has color
    x*16//40, so color 1 fills columns 3-4. Every 8x8 cell must be one solid
    color, matching its bar. In yuv mode color 1 was given luma 48, phase $50,
    amplitude 12, so it must be chromatic and unlike the start-up white seen
    on the summary text. In rgb mode the composite registers are not configurable
    and the start-up palette shows, so color 1 must stay neutral white."""
    im=Image.open(folder/'visual-09.png').convert('RGB')
    summary=Image.open(folder/'summary.png').convert('RGB')
    # Text area starts at the same display window origin, 2 samples/pixel.
    def cell(col,row,dx=4,dy=4): return im.getpixel((32+2*(col*8+dx),35+row*8+dy))
    bars=[cell(col,12) for col in range(40)]
    expected_index=[x*16//40 for x in range(40)]
    colors={}
    uniform=True
    for row in range(25):
        for col in range(40):
            for dx,dy in [(0,0),(7,7),(3,5)]:
                if cell(col,row,dx,dy)!=bars[col]: uniform=False
    consistent=True
    for col,i in enumerate(expected_index):
        if colors.setdefault(i,bars[col])!=bars[col]: consistent=False
    distinct=len(set(colors.values()))==16
    # Summary text is color 1 with the start-up palette; find a lit pixel.
    white=max((summary.getpixel((x,y)) for x in range(32,672,2) for y in range(35,43)),key=sum)
    c1=colors[1]; spread=max(c1)-min(c1)
    if color=='yuv':
        changed=spread>=24 and c1!=white
    else:
        changed=c1==white and spread<=4
    return {'bars':[list(colors[i]) for i in range(16)],'startup_color1':list(white),'color1':list(c1),'color1_chroma_spread':spread,
            'cells_uniform':uniform,'bars_consistent':consistent,'sixteen_distinct':distinct,'color1_as_expected':changed,
            'passed':uniform and consistent and distinct and changed}


def enh_sprite_check(folder,palette,index=10):
    """Screen 10 (only captured when CAP_HI bit 1 is set): 40-column text,
    black background, 8 enhanced sprites. Sprite n at display x 16+64*(n&3),
    y 40 (n<4) or 100 (n>=4, expanded X and Y). Sprite pixel x shows value
    x//3; value 0 is transparent. Uses enh_color from build.py. Screen 11
    (also needs hires): the same sprites over 320x200x16 stripes, colors 6
    and 14, 8 pixels wide, with the 320-mode half-pixel delay."""
    path=folder/f'visual-{index:02}.png'
    caps=json.loads((folder/'results.json').read_text()).get('capabilities',[0,0])
    if not path.is_file() or not caps[1]&2 or (index==11 and not caps[0]&0x80): return None
    import sys
    sys.path.insert(0,str(Path(__file__).resolve().parent))
    from build import enh_color
    im=Image.open(path).convert('RGB')
    expect={}
    for n in range(8):
        scale=2 if n>=4 else 1
        x0,y0=16+64*(n&3),(40 if n<4 else 100)
        for sy in range(21*scale):
            for sx in range(24*scale):
                value=(sx//scale)//3
                if value: expect[(x0+sx,y0+sy)]=enh_color(n,value)
    errors=[]; count=0
    for y in range(200):
        for ox in range(640):
            if index==11:
                x=max(0,(ox-1)//2)
                background=0 if ox==0 else (6 if (x//8)%2==0 else 14)
            else:
                background=0
            expected=palette[expect.get((ox//2,y),background)]
            actual=im.getpixel((32+ox,35+y))
            if actual!=expected:
                count+=1
                if len(errors)<8: errors.append({'x':ox,'y':y,'expected':expected,'actual':actual})
    return {'visual':index,'active_pixels_checked':128000,'mismatches':count,'first_mismatches':errors,'passed':count==0}


def main():
    p=argparse.ArgumentParser()
    p.add_argument('directory',type=Path)
    p.add_argument('--color',choices=['rgb','yuv'],default='rgb',help='-VICIIkawaricolor used for the run (default rgb)')
    args=p.parse_args(); folder=args.directory
    yuv=composite_check(folder,args.color)
    if args.color=='yuv':
        # RGB palette writes are not displayed in YUV mode; only screen 9 applies.
        result={'color':'yuv','yuv_screen':yuv,'passed':yuv['passed'],'note':'RGB pixel oracles (screens 3-5, 7, 8) apply to the rgb run only.'}
        (folder/'visual-results.json').write_text(json.dumps(result,indent=2)+'\n')
        print(json.dumps(result,indent=2))
        return 0 if result['passed'] else 1
    reference=Image.open(folder/'visual-03.png').convert('RGB')
    if reference.size!=(704,272): raise ValueError('Expected 704x272 PAL headless captures')
    palette=[reference.getpixel((33+i*40+20,100)) for i in range(16)]
    target=[((i&3)*85,((i>>2)&3)*85,((i*3)&3)*85) for i in range(16)]
    palette_ok=len(set(palette))==16 and all(abs(a-b)<=2 for rgb,t in zip(palette,target) for a,b in zip(rgb,t))
    results=[]
    for index,width,depth in [(3,320,4),(4,640,2),(5,160,4),(7,320,4),(8,320,4)]:
        im=Image.open(folder/f'visual-{index:02}.png').convert('RGB')
        errors=[]; count=0; mask=(1<<depth)-1; scale=640//width
        for y in range(200):
            for ox in range(640):
                # 1.20 documents a half-legacy-pixel delay in 320x16 mode.
                # All modes share the 640-sample display window at X=32.
                x=max(0,(ox-(1 if width==320 else 0))//scale)
                color=(x//(width//16))&mask if y<184 else ((x&mask) if (y-184)%2==0 else mask-(x&mask))
                if width==320 and ox==0: color=0
                # Sprite: legacy pixel (80,50), 24x21 pixels, double output X.
                if index==7 and 160<=ox<208 and 50<=y<71: color=1
                expected=(255,255,255) if index==8 and color==1 else palette[color]
                actual=im.getpixel((32+ox,35+y))
                if actual!=expected:
                    count+=1
                    if len(errors)<8: errors.append({'x':ox,'y':y,'expected':expected,'actual':actual})
        results.append({'visual':index,'active_pixels_checked':128000,'mismatches':count,'first_mismatches':errors,'passed':count==0})
    enh=enh_sprite_check(folder,palette)
    if enh is not None: results.append(enh)
    enh=enh_sprite_check(folder,palette,11)
    if enh is not None: results.append(enh)
    native=json.loads((folder/'results.json').read_text())
    result={'prg_sha256':native['prg_sha256'],'color':'rgb','palette_matches_requested_rgb':palette_ok,'palette':palette,'geometry':{'origin':[32,35],'size':[640,200],'phase_320':1},'checks':results,'yuv_screen':yuv,'passed':palette_ok and all(r['passed'] for r in results) and yuv['passed'],'manual_visuals':[1,2,6],'note':'Text attributes, 640 cell bitmap and enhanced multicolor require separate visual review; capture existence alone is not a pass.'}
    (folder/'visual-results.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps({'passed':result['passed'],'palette_matches_requested_rgb':palette_ok,'checks':[{'visual':r['visual'],'mismatches':r['mismatches'],'first_mismatches':r['first_mismatches']} for r in results]},indent=2))
    return 0 if result['passed'] else 1


if __name__=='__main__': raise SystemExit(main())
