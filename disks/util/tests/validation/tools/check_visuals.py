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


def main():
    p=argparse.ArgumentParser()
    p.add_argument('directory',type=Path)
    args=p.parse_args(); folder=args.directory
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
    native=json.loads((folder/'results.json').read_text())
    result={'prg_sha256':native['prg_sha256'],'palette_matches_requested_rgb':palette_ok,'palette':palette,'geometry':{'origin':[32,35],'size':[640,200],'phase_320':1},'checks':results,'passed':palette_ok and all(r['passed'] for r in results),'manual_visuals':[1,2,6],'note':'Text attributes, 640 cell bitmap and enhanced multicolor require separate visual review; capture existence alone is not a pass.'}
    (folder/'visual-results.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps({'passed':result['passed'],'palette_matches_requested_rgb':palette_ok,'checks':[{'visual':r['visual'],'mismatches':r['mismatches'],'first_mismatches':r['first_mismatches']} for r in results]},indent=2))
    return 0 if result['passed'] else 1


if __name__=='__main__': raise SystemExit(main())
