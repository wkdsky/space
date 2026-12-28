"""Contact sheets from the unscaled OptiX passes, run with Python and Pillow."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import sys
root=Path(__file__).resolve().parent
out=root.parents[2]/'Saved/MenuRedesign/Round1_5_ShipR4'
ink='#142230';fog='#edf2f5';blue='#87e1ed';grey='#8396a7';orange='#ff782e'
def label(x,y,body,sz=31,c=fog,font='bahnschrift'):
    d.text((x,y),body,font=ImageFont.truetype('C:/Windows/Fonts/'+font+'.ttf',sz),fill=c,anchor='lm')
def mount(i,x,y):
    im=Image.open(root/'proofs'/(name+'_'+str(i)+'.png'))
    plate.paste(im,(x,y),im if im.mode=='RGBA' else None)
def tick(x,y,w=44):d.rectangle((x,y,x+w,y+6),fill=orange)
for shot in sys.argv[1:] or ['2','3','7']:
    if shot=='2':
        name='02_r2_r3_r4_comparison'
        plate=Image.new('RGB',(4344,1130),ink);d=ImageDraw.Draw(plate)
        for i in range(3):
            x=1452*i;mount(i+2,x,130)
            label(x+54,68,'R'+str(i+2),69,blue if i==2 else fog)
            label(x+195,68,'T W I N F O R K     /     '+['REFIT','EXPEDITION','STREAMLINE'][i],31,grey if i<2 else fog)
            if i==2:tick(x+1340,63,54)
    elif shot=='3':
        name='03_ortho_front_side_top_rear'
        plate=Image.new('RGB',(3550,1970),fog);d=ImageDraw.Draw(plate)
        label(60,61,'T W I N F O R K     /     R 4',43,ink)
        label(2856,61,'ORTHOGRAPHIC     /     CM',33,ink,'consola')
        d.line((55,116,3495,116),'#a8bcc8',3)
        for i,s in enumerate(['FRONT','STARBOARD','REAR']):
            y=124+610*i;mount(i,0,y);label(59,y+45,'0'+str(i+1)+'   '+s,26,ink,'consolab')
            if i:d.line((55,y,1690,y),'#bcd0d9',2)
        mount(3,1740,124);label(1780,169,'04   PLAN',26,ink,'consolab')
        d.line((1720,151,1720,1918),'#bcd0d9',2)
    else:
        name='07_modules_and_weapons_fit'
        plate=Image.new('RGB',(3260,1988),ink);d=ImageDraw.Draw(plate)
        label(50,64,'T W I N F O R K     /     R 4',43)
        label(2530,62,'INTEGRATION     /     DEPLOYED',31,blue,'consola')
        mount(0,36,124)
        for i,s in enumerate(['VENTRAL    /    AXIAL CANNON','STARBOARD    /    ARMAMENT','PORT    /    MATTER']):
            y=124+i*616;mount(i+1,1982,y)
            d.rectangle((1982,y,2524,y+51),ink);label(2000,y+25,s,24,blue,'consolab')
        tick(89,1519,85)
        label(85,1608,'EXTERNAL LOADOUT',63)
        label(87,1713,'05   DORSAL       /       02   BOW       /       01   VENTRAL',36,blue,'consolab')
        label(87,1821,'Two service stations on opposite flanks.     Central terminal at X +308 cm.',32,fog)
        label(87,1883,'Independent saddles     /     Ground plane Z -192 cm',29,grey)
    plate.save(out/(name+'.png'))
    print(name,plate.size)
