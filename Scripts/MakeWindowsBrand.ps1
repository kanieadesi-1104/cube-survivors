[CmdletBinding()]
param(
    [string]$OutputRoot = (Split-Path -Parent $PSScriptRoot),
    [switch]$Check
)
$ErrorActionPreference='Stop'
# Draw at a fixed pixel grid, using the same solid strokes as the Slate title.
# No font, template, external image or network dependency.
$source = Join-Path (Split-Path -Parent $PSScriptRoot) 'Source/TP_ThirdPerson/RogueliteSurveyStamps.h'
$text = [IO.File]::ReadAllText($source)
$table = [regex]::Match($text,'(?s)FStroke Strokes\[\]\s*=\s*\{(.*?)\};')
if (!$table.Success) { throw 'Slate wordmark not found' }
$strokes = [int[]]@([regex]::Matches($table.Groups[1].Value,'\d+') | ForEach-Object { [int]$_.Value })
if ($strokes.Count -lt 200 -or $strokes.Count % 4) { throw 'Invalid Slate stroke list' }

if (!('SurveyWindowsArt' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Collections.Generic;

public sealed class SurveyWindowsArt
{
    const int W=560, H=315;
    readonly int[,] pixel=new int[H,W];
    int seed=441;
    int Next(int upper)
    {
        seed=(int)((48271L*seed)%2147483647);
        return seed%upper;
    }
    static int Mix(int a,int b,double t)
    {
        int value=0;
        for (int i=0;i<3;++i) {
            int u=(a>>(8*i))&255, v=(b>>(8*i))&255;
            value|=((int)(u+(v-u)*Math.Max(0, Math.Min(1,t))+.5))<<(8*i);
        }
        return value;
    }
    void Rect(int x,int y,int width,int height,int color)
    {
        for (int j=Math.Max(y,0);j<Math.Min(H,y+height);++j)
            for (int i=Math.Max(x,0);i<Math.Min(W,x+width);++i) pixel[j,i]=color;
    }
    void Line(int x,int y,int u,int v,int color,int thickness=1)
    {
        int steps=Math.Max(1,Math.Max(Math.Abs(u-x),Math.Abs(v-y)));
        for (int i=0;i<=steps;++i)
            Rect(x+(u-x)*i/steps,y+(v-y)*i/steps,thickness,thickness,color);
    }
    void Haze(int cx,int cy,int rx,int ry,int color,double strength)
    {
        for (int y=Math.Max(0,cy-ry);y<Math.Min(H,cy+ry);y++)
            for (int x=Math.Max(0,cx-rx);x<Math.Min(W,cx+rx);x++) {
                double a=(x-cx)/(double)rx, b=(y-cy)/(double)ry;
                double f=Math.Max(0, 1-a*a-b*b);
                pixel[y,x]=Mix(pixel[y,x],color,f*f*strength);
            }
    }
    void Gem(int x,int y,int radius,int fill)
    {
        for (int i=-radius;i<=radius;++i) {
            int h=radius-Math.Abs(i);
            Rect(x-h,y+i,2*h+1,1,fill);
        }
    }
    void Cube(int x,int y,int size)
    {
        for (int i=-size;i<size;++i) {
            int h=(Math.Abs(i)*3)/5;
            Rect(x+i,y-size+h,1,2*(size*3/5-h)+1,0xffefad);
            Rect(x+i,y-size+2*(size*3/5)-h+2,1,size-2,i<0?0x53dfc9:0x217c8f);
        }
        Rect(x-1,y+size/5+1,2,size,0x102b3c);
    }
    void Sky()
    {
        for (int y=0;y<H;y++)
            Rect(0,y,W,1,y<201?Mix(0x081628,0x3b6383,y/201.0):Mix(0x5488a3,0x163553,(y-201)/100.0));
        Haze(464,170,265,219,0xff9060,.91);
        Haze(483,64,103,104,0xffda85,.38);
        for (int i=0;i<190;++i) {
            int x=Next(W),y=Next(125);
            if (x<305 && y>75) continue;
            int tint=Next(2)>0?0xffe5a3:0x83cee4;
            Rect(x,y,1,1,Mix(pixel[y,x],tint,(3+Next(7))*.10));
            if (Next(30)==0) {
                Rect(x-2,y,5,1,tint);
                Rect(x,y-2,1,5,tint);
            }
        }
        for (int y=-29;y<=29;++y) {
            int r=(int)Math.Sqrt(30*30-y*y);
            Rect(483-r,64+y,r*2,1,Mix(0xfff8d5,0xffb965,(y+30)/60.0));
        }
        for (int i=0;i<36;++i) {
            int x=Next(W), y=27+Next(160);
            if (x<320 && y>58) continue;
            int c=Mix(pixel[y,x],y>100?0xffb682:0x263b5e,.55);
            int width=15+Next(64);
            Rect(x,y,width,2+Next(4),c);
            Rect(x+9,y-4,width/2,5,c);
        }
        // Broken aqueducts, distant watch towers and descending falls.
        for (int pass=0;pass<3;++pass) {
            int x=-8;
            while (x<W) {
                int w=8+Next(29);
                int y=168+pass*27-Next(pass==0?66:47);
                int c=Mix(0x466580,0x0e2c43,(pass+1)/3.0);
                if (x<316) y=Math.Max(y,181+pass*23);
                Rect(x,y,w,250-y,c);
                if (Next(4)==0) {
                    Rect(x+w/3,y-16,6,17,c);
                    Rect(x+w/3-2,y-16,10,3,c);
                }
                if (pass==2 && Next(4)==0) Rect(x+2,y+5,3,2,0xf7b663);
                x+=w-2;
            }
        }
        Rect(0,202,560,8,0x16324a);
        Rect(0,201,560,2,0x6b7481);
        for (int x=0;x<W;x+=52) {
            Rect(x,208,16,58,0x132e46);
            Rect(x-5,208,26,7,0x132e46);
            Rect(x-10,208,36,3,0x132e46);
        }
        for (int x=321;x<560;x+=193) {
            Rect(x,204,11,104,0x3a7e98);
            Rect(x,207,3,81,0x6fa7b1);
            Rect(x+13,206,2,65,0x408299);
        }
        // The night side keeps the title independent of the background.
        for (int y=0;y<H;y++) for(int x=0;x<356;x++)
            pixel[y,x]=Mix(pixel[y,x],0x071629,.74*Math.Min(1,(356-x)/135.0));
    }
    void Gate()
    {
        // Lanterns, brass bindings and the three empty sockets of the camp gate.
        const int ink=0x0e2034, stone=0x263951, brass=0xce8344, light=0xffd183;
        const int axis=414;
        Rect(356,76,116,142,ink);
        for (int y=113;y<212;y++) Rect(375,y,78,1,Mix(0x0c1e36,0x318697,(y-113)/99.0));
        for (int k=-1;k<2;k++) {
            int y=116+Next(12);
            Rect(axis+18*k,y,1,202-y,0x265067);
            Gem(axis+18*k,185,6,ink);
            Gem(axis+18*k,185,4,light);
        }
        for(int side=-1;side<=1;side+=2) {
            int x=axis+side*54-14;
            Rect(x,74,28,142,ink);
            for (int j=0;j<5;j++) {
                int y=95+j*21;
                Rect(x+2,y,23,19,stone);
                Rect(x+4,y,4,18,0x35506a);
                Rect(x+5,y,1,14,0x47647c);
            }
            Rect(x+10,90,12,117,0x432838);
            Rect(x+13,92,6,113,brass);
            Rect(x+14,107,3,85,light);
            Rect(x-3,201,34,16,ink);
            Rect(x-3,201,34,3,brass);
            Rect(x-6,212,40,6,0x344055);
            Rect(x-5,94,39,10,0x1d2c40);
            Rect(x-4,94,37,2,brass);
            Gem(x+16,100,4,light);
            Rect(x-4,109,37,2,0x1b243b);
            int rail=axis+side*83;
            Rect(rail-14,119,30,5,ink);
            Rect(rail-8,123,15,33,0x823847);
            Rect(rail-8,123,3,34,0xd45b45);
            Rect(rail+5,123,2,29,0xc25a47);
            Gem(rail,135,4,light);
            Gem(rail,135,2,0x883142);
            Rect(rail-6,153,2,7,0xffbb73);
            Rect(rail+2,153,3,5,0xffbb73);
        }
        Rect(342,78,144,14,0x63363b);
        Rect(350,87,128,6,0x382637);
        Rect(332,69,164,13,0x102239);
        Rect(331,68,166,3,0x456077);
        Rect(344,63,140,5,ink);
        Rect(350,61,128,2,0x457387);
        Rect(337,73,154,2,0x38717e);
        Rect(349,82,130,2,brass);
        Rect(364,94,100,2,0xf4ad65);
        for (int k=-3;k<=3;k++) Rect(axis+k*19-2,78,6,5,0xe8a059);
        Haze(axis,80,54,47,0x20bfbe,.44);
        Gem(axis,78,28,ink);
        Gem(axis,78,25,brass);
        Gem(axis,78,23,0x0d293a);
        Cube(axis,77,13);
        Haze(axis,180,63,60,0x61ebd4,.27);
        // Step faces, staggered bridge slabs and the single gold main route.
        for(int j=0;j<4;j++) {
            Rect(337-7*j,207+5*j,154+14*j,6,0x1b273c);
            Rect(337-7*j,207+5*j,154+14*j,2,0x53697b);
        }
        for(int j=227;j<H;j++) {
            int half=100+(j-227)*2;
            Rect(axis-half,j,half*2,1,Mix(0x405268,0x132639,(j-227)/88.0));
        }
        for (int j=0;j<5;j++) {
            int y=228+6*j+3*j*j;
            Rect(axis-102-(y-227)*2,y,204+(y-227)*4,2,ink);
            for(int k=-2;k<=2;k++) {
                int x=axis+k*(48+8*j)+(j%2==1?16:0);
                if (Math.Abs(x-axis)<(y-227)*2+98)
                    Line(x,y,x+k*(4+2*j),y+6+6*j,0x233248,1+j/3);
            }
        }
        Haze(407,225,102,34,0xfeb657,.27);
        for(int side=-1;side<=1;side+=2) {
            Line(axis+side*8,215,axis+side*43,315,0xe5af65,2);
            Line(axis+side*84,228,axis+side*276,315,0x79837e,3);
        }
        for (int j=0;j<3;j++) {
            int y=227+10*j+j*j*6;
            int half=6+4*j;
            Line(axis,y,axis-half,y+3+j*2,light,2+j);
            Line(axis,y,axis+half,y+3+j*2,light,2+j);
        }
        for (int x=335;x<=493;x+=158) {
            Rect(x-7,188,14,19,ink);
            Rect(x-5,190,10,14,0xffbb68);
            Rect(x-3,190,6,14,0xffedab);
            Rect(x-9,185,18,4,stone);
            Rect(x-3,183,6,2,brass);
            Haze(x,198,28,29,0xffaf47,.39);
        }
    }
    void Explorer(int x,int y,bool gun)
    {
        const int outline=0x061327;
        int gear=gun?0x19706d:0x234d82;
        int rim=gun?0x72e3bb:0x77bbf3;
        // Back view. The two packs share the same clasp and have distinct straps.
        Rect(x-23,y-2,48,5,0x0b192a);
        Rect(x-13,y-21,11,20,outline);
        Rect(x+2,y-19,10,18,outline);
        Rect(x-11,y-15,6,10,0x183349);
        Rect(x+4,y-15,7,9,0x183349);
        Rect(x-15,y-6,13,6,0x33273a);
        Rect(x+2,y-5,14,5,0x302736);
        Rect(x+13,y-5,3,3,0xe3a15b);
        Rect(x-16,y-45,31,28,outline);
        Rect(x-14,y-44,26,23,gear);
        Rect(x+11,y-44,4,21,rim);
        Rect(x-21,y-41,8,21,outline);
        Rect(x-20,y-39,7,12,gear);
        Rect(x-19,y-27,5,6,0xac6650);
        Rect(x+13,y-42,10,16,outline);
        Rect(x+14,y-41,8,12,gear);
        Rect(x+15,y-42,7,3,rim);
        Rect(x+16,y-31,7,6,0xffc078);
        Rect(x-14,y-67,27,25,outline);
        Rect(x-12,y-65,24,21,gear);
        Rect(x-12,y-66,25,3,rim);
        Rect(x+11,y-65,4,17,rim);
        Rect(x+13,y-55,3,11,0xffbf76);
        Rect(x-12,y-50,23,5,0x152537);
        Rect(x-7,y-40,15,16,0x251f30);
        Rect(x-5,y-39,12,13,0x935237);
        Rect(x-6,y-38,14,4,0xcd8150);
        Rect(x-1,y-36,4,5,0xffcf79);
        if (gun) {
            Rect(x-12,y-58,25,3,0xce8140);
            Rect(x+5,y-58,10,3,0xffe195);
            Rect(x+18,y-63,6,34,outline);
            Rect(x+22,y-61,2,14,0x9eccc0);
            Rect(x+15,y-60,10,4,0x233e54);
            Rect(x+17,y-51,9,17,0x334a63);
            Rect(x+24,y-50,2,14,0xfbce80);
            Rect(x+16,y-43,7,4,0xcd8544);
        } else {
            Rect(x-17,y-63,4,9,0x1c3553);
            Rect(x-14,y-45,30,5,0xe74635);
            Rect(x-12,y-46,26,2,0xff9465);
            Line(x-11,y-44,x-39,y-39,0xae3237,6);
            Line(x-13,y-44,x-37,y-40,0xff643b,2);
            Rect(x-39,y-43,9,6,0xd83c36);
            Line(x+17,y-31,x+36,y-82,outline,8);
            Line(x+19,y-34,x+37,y-83,0x5db4c4,5);
            Line(x+23,y-36,x+40,y-84,0xf0f6d6,2);
            Line(x+14,y-37,x+28,y-31,0xffc364,4);
        }
    }
    void Lettering(int[] s)
    {
        const int x=32,y=109;
        for (int shadow=2;shadow>=0;--shadow) for(int i=0;i<s.Length;i+=4) {
            bool gold=s[i]<35;
            int c=shadow==2?0x071524:shadow==1?(gold?0xac532f:0x267583):(gold?0xffd082:0xe1fcf0);
            Rect(x+s[i]*3+shadow,y+s[i+1]*3+shadow*2,s[i+2]*3,s[i+3]*3,c);
        }
        string text="CUBE SURVIVORS";
        string code="CUBESRVIO";
        int[][] font={
            new[]{15,16,16,16,16,16,15},new[]{17,17,17,17,17,17,14},new[]{30,17,17,30,17,17,30},
            new[]{31,16,16,30,16,16,31},new[]{15,16,16,14,1,1,30},new[]{30,17,17,30,20,18,17},
            new[]{17,17,17,17,17,10,4},new[]{14,4,4,4,4,4,14},new[]{14,17,17,17,17,17,14}
        };
        int left=34;
        foreach(char ch in text) {
            int index=code.IndexOf(ch);
            if (index<0) { left+=15; continue; }
            for(int j=0;j<7;j++) for(int i=0;i<5;i++)
                if ((font[index][j]&(16>>i))!=0) Rect(left+2*i,177+2*j,2,2,0x7ce3d3);
            left+=18;
        }
        Gem(48,76,17,0x7e6846);
        Gem(48,76,16,0x0c1d30);
        Cube(48,75,10);
        Rect(78,76,213,1,0x476475);
        Rect(78,75,38,2,0xfdc474);
        for(int i=0;i<3;i++) Gem(245+17*i,76,3,0xffcb72);
    }
    public byte[] Screen(int[] strokes)
    {
        Sky();
        Gate();
        // A broken terrace rises from the left and crosses the foreground.
        for(int x=0;x<380;x+=14) {
            int y=228+Math.Min(x/7,31)+Next(7);
            if (x>232) y=259+(x-232)/12;
            Rect(x,y,14,H,0x101f34);
            Rect(x,y,14,3,0x355066);
            Rect(x,y+7,13,22,0x192d43);
        }
        Rect(253,261,97,5,0x324660);
        Rect(249,266,132,12,0x1e2e43);
        Rect(260,266,111,2,0xde9652);
        Rect(362,278,17,12,0x142039);
        for(int x=0;x<225;x+=8+Next(9)) {
            int y=221+Next(23);
            Rect(x,y,7,29,0x102332);
            Rect(x,y,5,3,0x23606a);
            Rect(x+7,y-3,6,20,0x143645);
        }
        Explorer(273,269,true);
        Explorer(344,269,false);
        for (int i=0;i<63;i++) {
            int x=Next(W),y=Next(131)+179;
            if (x>255 && x<396 && y>180 && y<278) continue;
            if (x<308 && y<210) continue;
            int size=1+Next(2);
            Haze(x,y,7,6,0xfda75b,.3);
            Rect(x,y,size,size,i%4==0?0x7de2db:0xffcb70);
        }
        Lettering(strokes);
        // Windows splash loader accepts a plain bottom-up, opaque 24-bit DIB.
        using(var bytes=new MemoryStream()) using(var b=new BinaryWriter(bytes)) {
            int count=W*H*12;
            b.Write((ushort)0x4d42); b.Write(54+count); b.Write(0); b.Write(54);
            b.Write(40); b.Write(W*2); b.Write(H*2); b.Write((ushort)1); b.Write((ushort)24);
            b.Write(0);b.Write(count);b.Write(0);b.Write(0);b.Write(0);b.Write(0);
            for (int y=H*2-1;y>=0;y--) for(int x=0;x<W*2;x++) {
                int c=pixel[y/2,x/2];
                b.Write((byte)c); b.Write((byte)(c>>8)); b.Write((byte)(c>>16));
            }
            return bytes.ToArray();
        }
    }
    static int IconPixel(double x,double y,int size)
    {
        double a=Math.Abs(x);
        double distance=Math.Max(a,Math.Abs(y)*.866+a*.5);
        if(distance>26) return -1;
        if(distance>23) return 0x061628;
        if(distance>21 && size>=32) return 0xf7bf62;
        if(distance>18) return 0x0b1e30;
        double seam=y+a*.577;
        if(Math.Abs(seam-.5)<1.3 || (seam>0 && a<1.2)) return 0x081a2a;
        if(seam<0) return y<-17?0xffefbc:0xffcb63;
        if(x<0) return distance>14 && size>24?0xc76437:0xf19541;
        if (size>=32 && Math.Abs(x-9)*1.25+Math.Abs(y-4)<5.7) return 0xeafff2;
        return distance>14 && size>24?0x1993a2:0x49d7be;
    }
    // Store straight-alpha BGRA and an explicit padded AND mask. Both the
    // UE bootstrap executable and the game resource compiler read this file.
    static byte[] IconLevel(int n)
    {
        using (var file=new MemoryStream()) using (var b=new BinaryWriter(file)) {
            int stride=((n+31)/32)*4;
            byte[] mask=new byte[n*stride];
            b.Write(40); b.Write(n); b.Write(n*2); b.Write((ushort)1); b.Write((ushort)32);
            b.Write(0);b.Write(4*n*n);b.Write(0);b.Write(0);b.Write(0);b.Write(0);
            for(int row=0;row<n;row++) for(int i=0;i<n;i++) {
                int r=0,g=0,blue=0,count=0;
                for(int v=0;v<4;v++) for(int u=0;u<4;u++) {
                    int c=IconPixel((i+(u+.5)/4)*64/n-32,32-(row+(v+.5)/4)*64/n,n);
                    if (c<0) continue;
                    count++; r+=(c>>16)&255;g+=(c>>8)&255;blue+=c&255;
                }
                if(count==0) mask[row*stride+i/8]|=(byte)(128>>(i%8));
                int den=Math.Max(count,1);
                b.Write((byte)(blue/den));b.Write((byte)(g/den));b.Write((byte)(r/den));b.Write((byte)(count*255/16));
            }
            b.Write(mask);
            return file.ToArray();
        }
    }
    public static byte[] Icon()
    {
        int[] sizes={16,20,24,32,40,48,64,96,128,256};
        using(var file=new MemoryStream()) using (var b=new BinaryWriter(file)) {
            b.Write((ushort)0);b.Write((ushort)1);b.Write((ushort)sizes.Length);
            var parts=new List<byte[]>();
            int offset=6+16*sizes.Length;
            foreach(int n in sizes) {
                byte[] part=IconLevel(n);
                parts.Add(part);
                b.Write((byte)(n%256));b.Write((byte)(n%256));b.Write((ushort)0);
                b.Write((ushort)1);b.Write((ushort)32);b.Write(part.Length);b.Write(offset);
                offset+=part.Length;
            }
            foreach(var part in parts) b.Write(part);
            return file.ToArray();
        }
    }
}
'@
}

function Write-SurveyWindowsArt([string]$Name,[byte[]]$Data) {
    $path = [IO.Path]::GetFullPath((Join-Path $OutputRoot $Name))
    if ($Check) {
        if (!(Test-Path -LiteralPath $path -PathType Leaf) -or
            ![Linq.Enumerable]::SequenceEqual([IO.File]::ReadAllBytes($path),$Data)) {
            throw "Outdated game artwork $path"
        }
    } else {
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
        [IO.File]::WriteAllBytes($path,$Data)
    }
    Get-Item -LiteralPath $path | Select-Object FullName,Length
}
Write-SurveyWindowsArt 'Content/Splash/Splash.bmp' ([SurveyWindowsArt]::new().Screen($strokes))
Write-SurveyWindowsArt 'Build/Windows/Application.ico' ([SurveyWindowsArt]::Icon())
