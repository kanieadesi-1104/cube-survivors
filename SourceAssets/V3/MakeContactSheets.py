"""Compose review plates from studio renders produced by ReviewArmory.py, using Pillow."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont

project=Path(__file__).resolve().parents[2]
qa=project/"Saved"/"V3AssetQA"
output=project/"Media"/"V3"
output.mkdir(parents=True,exist_ok=True)
fonts=Path("C:/Windows/Fonts")

def sheet(filename,title,items):
    columns=3
    width,height=392,340
    margin,gap,top,label=24,12,72,39
    rows=(len(items)+columns-1)//columns
    plate=Image.new("RGB",(2*margin+columns*width+(columns-1)*gap,
                           top+rows*(height+label+gap)+margin-gap),(29,36,43))
    draw=ImageDraw.Draw(plate)
    heading=ImageFont.truetype(str(fonts/"msyhbd.ttc"),27)
    caption=ImageFont.truetype(str(fonts/"msyh.ttc"),19)
    draw.text((margin,17),title,font=heading,fill=(240,243,240))
    for i,(path,name) in enumerate(items):
        x=margin+(i%columns)*(width+gap)
        y=top+(i//columns)*(height+label+gap)
        with Image.open(qa/(path+".png")) as image:
            plate.paste(image.convert("RGB").resize((width,height),Image.Resampling.LANCZOS),(x,y))
        draw.text((x+2,y+height+5),name,font=caption,fill=(223,230,230))
    plate.save(output/filename,optimize=True)

sheet("ChestTiers.png","清房宝箱",[
    ("Copper_01","铜宝箱"),("Silver_01","银宝箱"),("Gold_01","金宝箱")])
sheet("ChestMotion.png","宝箱开合动作",[
    ("Copper_01","合拢"),("Copper_09","开启"),("Copper_18","完全打开"),
    ("Copper_32","保持"),("Copper_45","合盖"),("Copper_53","复位")])
sheet("Armory.png","武器模型",[
    ("SM_Greatsword","大剑 · 145 cm"),("SM_Knife","匕首 · 42 cm"),("SM_Katana","太刀 · 109 cm"),
    ("SM_Pistol","手枪 · 31 cm"),("SM_SMG","冲锋枪 · 60 cm"),("SM_Rifle","步枪 · 84 cm")])
