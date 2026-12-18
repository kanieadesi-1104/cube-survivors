"""Render the original expedition score and effects from oscillators and noise.

Requires Python 3.10+ and NumPy. No samples, external services or soundfonts.
WAV masters are reproducible intermediates in Saved. Import the verified
manifest with ImportExpeditionAudio.py in the editor commandlet.
"""
from __future__ import annotations
import argparse
from dataclasses import dataclass
from functools import lru_cache
import hashlib
import json
from pathlib import Path
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "Saved" / "ExpeditionAudio"
SOURCE = ROOT / "SourceAssets" / "ExpeditionAudio"
RATE = 32000
TAU = 2 * np.pi
RNG = np.random.default_rng(130163)
ENTRIES = []


def timebase(length):
    return np.arange(max(2, round(length * RATE)), dtype=np.float64) / RATE


def noise(n, low=70, high=4500, seed=0):
    """A smooth band-limited noise source, also periodic at the loop boundary."""
    f = np.fft.rfftfreq(n, 1 / RATE)
    gen = np.random.default_rng(seed) if seed else RNG
    spec = np.fft.rfft(gen.standard_normal(n))
    response = 1 / np.sqrt((1 + (low / (f + 1e-5))**6) * (1 + (f / high)**6))
    a = np.fft.irfft(spec * response, n=n)
    return a / max(.0001, a.std())


def env(t, attack=.006, decay=5, release=.05):
    start = np.clip(t / max(attack, .0001), 0, 1)
    end = np.clip((t[-1] - t) / min(release, t[-1] / 2), 0, 1)
    return np.sin(start * np.pi * .5)**2 * np.sin(end * np.pi * .5)**2 * np.exp(-decay * t)


def hz(note):
    return 440 * 2**((note - 69) / 12)


def chirp(t, start, end, rate=15):
    return TAU * (end * t + (start - end) * (-np.expm1(-rate * t)) / rate)


@lru_cache(maxsize=192)
def note(sound, key, length):
    t = timebase(length)
    f = hz(key)
    p = TAU * f * t
    s = np.sin
    if sound == 'bell':
        # Soft mallets against small, inharmonic bronze bars.
        a = sum(w * s(m * p) * np.exp(-d * t) for m, w, d in
                [(1,.91,2.2), (2.005,.29,3.1), (2.99,.14,4), (4.18,.19,8.5), (5.47,.07,10.1), (7.9,.036,12)])
        return a * env(t,.004,0,.26)
    if sound == 'reed':
        v = p + .17*s(TAU*4.8*t)*np.minimum(t*3, 1)
        a = .71*s(v) + .23*s(2*v+.2) + .11*s(3*v+.6) + .018*noise(len(t),850,3600,883)
        return a * env(t,.102,.49,.23) * (.88+.12*s(TAU*3*t))
    if sound == 'bow':
        v = p + .16*s(TAU*4.3*t)
        a = sum(s(v*(1+detune) + .18*s(2*v)) for detune in (-.003,0,.0032))*.31
        a += .17*s(2.001*v+.4)+.09*s(3*v)+.051*s(4.002*v+.8)
        return a * env(t,min(.54,length*.19),.115,min(.91,length*.31))
    if sound == 'bass':
        v = p + .53*s(p)*np.exp(-9*t)
        a = .68*s(v) + .32*s(2*v) + .16*s(3*v) + .1*s(4*v)*np.exp(-5*t)
        return a * env(t,.012,.69,.19)
    if sound == 'pluck':
        v = p + .13*s(p*2.002)*np.exp(-10*t)
        a = s(v) + .38*s(2.003*v) + .27*s(3*v)*np.exp(-6*t) + .18*s(4.01*v)*np.exp(-9*t)
        return (a + .044*noise(len(t),550,6200,940)*np.exp(-70*t)) * env(t,.002,4.6,.16)
    if sound == 'brass':
        a = sum(s(p*i + .5*s(p)*np.exp(-6*t))/i for i in range(1,8))
        return a * env(t,.064,1.15,.13)
    if sound == 'drum':
        v = chirp(t,2.7*f,f,34)
        return (s(v)+.18*s(1.49*v)+.083*noise(len(t),150,1700,118)*np.exp(-13*t))*env(t,.002,8,.12)
    if sound == 'wood':
        return (s(p)+.39*s(2.31*p)+.18*noise(len(t),350,4100,121))*env(t,.001,33)
    if sound == 'snare':
        return (.52*noise(len(t),540,5300,983)+.68*s(p)*np.exp(-9*t))*env(t,.001,17)
    if sound == 'brush':
        return noise(len(t),4900,11000,997)*env(t,.007,29)
    raise KeyError(sound)


def stamp(dst, sig, at, gain, pan=0, loop=True):
    first = round(at*RATE)
    if loop:
        first %= len(dst)
    if first < 0 or first>=len(dst):
        return
    if dst.ndim == 2:
        a = sig[:,None] * gain * np.sqrt([.5-.5*pan,.5+.5*pan])
    else:
        a = sig*gain
    n = min(len(a),len(dst)-first)
    dst[first:first+n] += a[:n]
    if n<len(a) and loop:
        dst[:len(a)-n] += a[n:]


def room(a, amount, tempo):
    """Periodized stereo early reflections. All stems share one bar clock."""
    wet = np.zeros_like(a)
    for i,(delay,weight) in enumerate(((.041,.45),(.083,.38),(.142,.28),(.216,.24),(.378,.16),(.613,.14),(tempo*.75,.25),(tempo*1.5,.15))):
        shifted = np.roll(a,round(RATE*delay),axis=0)
        wet += weight * (shifted[:,::-1] if i%2 else shifted)
    return a + wet*amount


def write(name, data, level, label, loop=False, **info):
    data = np.asarray(data, dtype=np.float64)
    data -= data.mean(axis=0)
    if not np.isfinite(data).all() or not np.any(data):
        raise ValueError(name)
    data *= min(level/np.sqrt(np.mean(data**2)), 1.65/np.max(np.abs(data)))
    data = np.tanh(data*.89)*.94
    pcm = np.rint(data*32767).astype('<i2')
    path = OUT / (name+'.wav')
    with wave.open(str(path),'wb') as out:
        out.setparams((1 if pcm.ndim == 1 else pcm.shape[1],2,RATE,0,'NONE','not compressed'))
        out.writeframes(pcm.tobytes())
    entry = dict(name=name, title=label, looping=loop, samples=len(data), channels=1 if data.ndim==1 else 2,
                 peak=round(float(np.abs(data).max()),5), rms=round(float(np.sqrt(np.mean(data**2))),5),
                 sha256=hashlib.sha256(path.read_bytes()).hexdigest(), **info)
    ENTRIES.append(entry)
    print(f"{name:28} {len(data)/RATE:7.3f}s  {entry['rms']:.4f}", flush=True)


@dataclass
class Piece:
    title: str
    bpm: int
    base: int
    scale: tuple
    roots: tuple
    motif: tuple
    voice: str


# Scale degrees, including negative/up-octave degrees. Motifs use a long call and
# a shorter answer. The camp figure returns in the end credits in a major mode.
DORIAN = (0,2,3,5,7,9,10)
MINOR = (0,2,3,5,7,8,10)
MAJOR = (0,2,4,5,7,9,11)
LYDIAN = (0,2,4,6,7,9,11)
PHRYGIAN = (0,1,3,5,7,8,10)
SCORE = {
    'Camp': Piece('桥灯未眠',80,50,DORIAN,(0,3,6,0,5,3,1,4),(4,7,8,9,7,5,4,1,0,4,5,7,8,5,4,0),'bell'),
    'Gate': Piece('石门后的名字',100,48,DORIAN,(0,6,3,0,2,3,6,4),(0,2,4,5,4,2,1,0,4,7,6,4,5,2,3,1),'reed'),
    'Tide': Piece('逆流的铜屑',96,53,LYDIAN,(0,4,2,1,5,2,1,4),(7,6,4,2,1,3,4,7,8,9,6,4,3,1,2,4),'pluck'),
    'Furnace': Piece('铸火回声',120,45,PHRYGIAN,(0,1,0,5,3,2,1,0),(0,0,1,4,3,2,0,-1,0,4,5,4,2,3,1,0),'brass'),
    'Sentinel': Piece('守门人的誓言',128,50,MINOR,(0,5,3,4,0,2,5,4),(4,0,2,4,5,3,0,-1,4,7,5,4,1,2,1,-1),'brass'),
    'Axis': Piece('归零之前',144,47,PHRYGIAN,(0,1,3,2,5,4,1,0),(7,0,4,1,7,4,2,1,0,1,2,4,5,7,4,0),'bell'),
    'Dawn': Piece('把世界留给明天',80,50,MAJOR,(0,4,5,3,0,1,4,0),(4,7,8,9,7,5,4,2,0,4,5,7,8,6,7,7),'reed'),
}


def compose(name, item):
    beat = 60/item.bpm
    count = round(beat * RATE * 4 * 16)
    tracks = np.zeros((3,count,2), dtype=np.float32)
    r = np.random.default_rng(8100+len(ENTRIES))

    def degree(n):
        octaves, idx = divmod(n, 7)
        return item.base + octaves*12 + item.scale[idx]

    def add(track, offset, kind, key, gain, duration=1, pan=0):
        if key < 23:
            key += 12
        length = round(beat * duration, 4)
        stamp(tracks[track], note(kind,key,length), offset*beat, gain, pan)

    fierce = name in ('Sentinel','Axis')
    forge = name == 'Furnace'
    quiet = name in ('Camp','Dawn')
    tide = name == 'Tide'
    for bar in range(16):
        start = 4*bar
        root = item.roots[bar%8]
        chord = [degree(root+i) for i in (0,2,4,8)]
        # Close voice leading keeps the sustained strings underneath the melody.
        chord = [k-12 if k>64 else k for k in chord]
        for i, pitch in enumerate(chord):
            add(0,start-.09+i*.029,'bow',pitch,.132 if i<3 else .065,4.83,(i-1.5)*.4)
        add(0,start,'bass',degree(root)-12,.38 if quiet else .5,3.93,-.08)
        if bar%4!=3:
            add(0,start+2.5,'pluck',degree(root+4)-12,.18,1.34,.21)
        if name=='Camp':
            string = [(0,0),(.83,2),(1.5,1),(2.5,2),(3.5,3)]
        elif tide:
            string = [(0,1),(.5,3),(1,2),(1.5,1),(2,0),(2.5,2),(3.25,3)]
        elif forge or fierce:
            string = [(0,0),(.75,0),(1.5,2),(2.5,0),(3,1),(3.75,2)]
        else:
            string = [(0,0),(.5,2),(1.5,3),(2,1),(2.75,2),(3.5,1)]
        for i,(pos,tone) in enumerate(string):
            if bar%4==3 and pos>2.5:
                continue
            add(0,start+pos+r.uniform(-.008,.008),'pluck',chord[tone]+(12 if tone==3 else 0),
                (.19 if i==0 else .113)*r.uniform(.85,1.1),1.56,(-1)**i*.45)
        # Two-bar phrases with breaths between them. Bars 9-16 invert the answer.
        if bar not in (3,7,11,15):
            count_notes = 3 if bar%4==1 else 2
            onsets = (.48,1.5,2.83) if count_notes==3 else (0,2.5)
            if fierce or forge:
                onsets = (0,.75,2,3) if bar%2==0 else (.5,1.5,3)
            for i,pos in enumerate(onsets):
                index = (2*bar+i)%16
                m = item.motif[index]
                if bar>=8 and i:
                    m += 2 if bar%2==0 else -2
                dur = (onsets[i+1]-pos+.24 if i+1<len(onsets) else (4-pos)+(.82 if bar%4==2 else .09))
                add(0,start+pos,item.voice,degree(m)+12,.34 if i==0 else .285,max(dur,1.15),.065)
                if (bar>=8 or name=='Dawn') and i==0:
                    add(0,start+pos+.04,'bell',degree(m+4)+12,.097,2.43,-.47)
        else:
            add(0,start+.25,'bell',degree(root+4)+12,.14,3,.45)
            if name=='Dawn':
                add(0,start+1.5,'reed',degree(root+7),.32,2.6,-.22)
        if quiet:
            if name=='Dawn' and bar>=4:
                add(0,start,'drum',36,.27,1.6)
                add(0,start+2,'brush',60,.075,.57,.43)
            continue

        # Drum kit and low-string ostinato. Fills live in the last bar of a phrase.
        kicks = [0,2.5] if tide else [0,1.5,2.75] if forge else [0,1.75,2.5] if fierce else [0,2]
        for j,pos in enumerate(kicks):
            add(1,start+pos,'drum',34 if not forge else 37,.87 if not j else .48,1.27)
            add(1,start+pos,'bass',degree(root)-12,.37,.69)
        for j,pos in enumerate((1,3)):
            add(1,start+pos,'wood' if name=='Gate' else 'snare',69 if name=='Gate' else 49,.28 if not j else .37,.66,-.24)
        for j in range(8):
            pos=.5*j+r.uniform(-.011,.011)
            add(1,start+pos,'brush',70,(.076 if j%2 else .031)*r.uniform(.7,1.26),.45,.58)
            if j in (0,3,6) or fierce:
                add(1,start+pos,'pluck',degree(root+(4 if j%3 else 0)),.27,.71,-.28)
        if bar%4==3:
            for j in range(4):
                add(1,start+3+j*.25,'drum',45-j*3,.24+j*.05,.8,-.5+.26*j)

        # Elite and second-phase counterline. Avoid layering it with a new melody.
        for j,pos in enumerate((.25,.75,1.5,2.25,2.75,3.5)):
            add(2,start+pos,'brass' if forge or fierce else 'bow',chord[[0,2,1,2,3,2][j]],
                .26 if j%3 else .48,.68,.37)
            if j in (0,2,4):
                add(2,start+pos,'wood',64 if forge else 76,.24,.49,-.7)
        if bar%2==0:
            add(2,start,'drum',46,.63,.98,-.35)
            add(2,start+1.5,'drum',40,.46,.92,.35)
    layers = ['Base'] if quiet else ['Base','Drive','Edge']
    for i, layer in enumerate(layers):
        mix = room(tracks[i],(.34 if quiet or tide else .21) if i==0 else .115,beat)
        write('MUS_'+name+'_'+layer,mix,(.132,.107,.074)[i],item.title,True,
              theme=name, layer=layer, bars=16, bpm=item.bpm)


def ambience():
    t = timebase(16)
    for region, title in enumerate(('桥下夜风','叶落旧墙','回水与空腔','锻炉排气','校准转子')):
        seed = 320+region
        a = np.zeros((len(t),2), dtype=np.float32)
        rand = np.random.default_rng(seed)
        for ch in range(2):
            breath = .6+.28*np.sin(TAU*(3*t/16+.07*ch))+.12*np.cos(TAU*(7*t/16+ch*.17))
            a[:,ch] += noise(len(t),62,330,seed+20*ch)*breath*.31
            if region<=1:
                a[:,ch] += noise(len(t),700,2300,seed+20*ch+30) * (breath**3)*.195
                a[:,ch] += .049*np.sin(TAU*172*t + .65*np.sin(TAU*3*t/16))
            if region==2:
                a[:,ch] += noise(len(t),330,2600,seed+20*ch+40)*(.23+.11*breath)
                a[:,ch] += noise(len(t),2200,6500,seed+20*ch+56)*.09
            if region>=3:
                a[:,ch] += .12*np.sin(TAU*(49+region*4)*t+.25*np.sin(TAU*6*t/16))
                a[:,ch] += .052*np.sin(TAU*(100+region*9)*t+.5*np.sin(TAU*11*t/16))
                a[:,ch] += noise(len(t),180,1020,seed+20*ch+50) * .22 * (.6+.4*np.sin(TAU*t))**5
        if region<=1:
            for _ in range(9):
                k = rand.uniform(0,16)
                f = rand.uniform(1790,2320)
                pan = rand.uniform(-.94,.94)
                for j in range(2 if region else 3):
                    x = timebase(.143)
                    voice = np.sin(chirp(x,f,f*rand.uniform(1.12,1.54),18))*env(x,.036,6.1,.081)
                    stamp(a,voice,k+.245*j,.087,pan)
        elif region==2:
            for _ in range(86):
                x = timebase(.176)
                f = rand.uniform(210,940)
                stamp(a,np.sin(chirp(x,f,1.54*f,34))*env(x,.003,34),rand.uniform(0,16),rand.uniform(.04,.36),rand.uniform(-.92,.92))
        else:
            for i in range(8):
                stamp(a,note('drum',41+region,.7),2*i,.63 if not i%2 else .51,(-1)**i*.68)
                stamp(a,note('wood',63,.38),2*i+.38,.26,-.55)
                steam = timebase(1.61)
                if i%2==1:
                    stamp(a,noise(len(steam),430,4500,seed+i)*env(steam,.08,2.25),2*i+.66,.28,.56)
        write('AMB_'+['Camp','Gate','Tide','Furnace','Axis'][region],room(a,.24,.83),.087,title,True)


def foley():
    """One-shot sources are mono so the runtime mixer can spatialize threats."""
    def cue(name, title, parts, level=.2):
        length = max(at+len(sig)/RATE for at,sig,g in parts)
        a = np.zeros(round((length+.02)*RATE))
        for at,sig,gain in parts:
            stamp(a,sig,at,gain,loop=False)
        write('SFX_'+name, a, level, title)

    def air(sec, lo, hi, attack=.002, decay=18):
        t = timebase(sec)
        return noise(len(t),lo,hi)*env(t,attack,decay)

    def slide(sec, start, end, attack=.003, decay=9, speed=21, rough=.1):
        t = timebase(sec)
        p = chirp(t,start,end,speed)
        return (np.sin(p)+rough*np.sin(2.05*p)+rough*.55*np.sin(4.43*p))*env(t,attack,decay,.096)

    def metal(f, sec):
        t = timebase(sec)
        p = TAU*f*t
        return sum(np.sin(p*r)*w*np.exp(-t*6/sec*r**.35) for r,w in [(1,.7),(1.52,.43),(2.54,.3),(3.7,.14),(5.3,.07)])*env(t,.001,0)

    def clack(f=1350):
        return .49*air(.102,1100,6700,.001,63)+metal(f,.102)

    for i,(label,pitch,length) in enumerate((('大剑破风',151,.49),('小刀挑刃',422,.19),('长刀出鞘',305,.34))):
        t = timebase(length)
        swing = noise(len(t),100+i*140,750+700*i)*np.sin(np.pi*t/length)**2
        cue('Weapon'+str(i),label,[(0,swing,.49),(.01,slide(length,pitch*2,pitch*.46,length*.24,3,5),.48),
            (length*.46,metal(pitch*2.64,.25),.22)],.183)
    for i,(label,pitch,ring) in enumerate((('手枪抛壳',145,.24),('冲锋枪短点',207,.117),('步枪闭锁',88,.37))):
        cue('Weapon'+str(i+3),label,[(0,air(.098,520,9100,.001,35),.63),(0,slide(ring,592,pitch,.001,23,72),1.38),
            (.013,air(ring,92,840,.001,8.1/ring),.75),(.041,clack(1785-i*215),.22),
            (.082,noise(len(timebase(ring)),173,1090)*env(timebase(ring),.001,14),.14)],.19 if i!=1 else .148)
    cue('Reload','退出旧弹匣',[(0,clack(1150),1),(.078,air(.196,421,2150,.023,13),.6),(.21,clack(820),.78)])
    cue('ReloadDone','新匣上膛',[(0,clack(840),1),(.075,clack(1724),.72),(.086,slide(.16,221,440,.002,26),.42)])
    cue('Empty','撞针空击',[(0,clack(1864),.8),(.043,clack(1130),.46)])
    cue('Deflect','刃面消弹',[(0,clack(1354),.48),(0,metal(980,.43),.82),(.02,slide(.23,1920,3280,.001,18),.31)])
    cue('GuardBreak','护盾裂开',[(0,air(.317,851,6010,.001,13),.39),(0,slide(.612,660,105,.002,3.9,6,.4),.77)]+
        [(j*.045,metal(1432+j*146,.25),.27) for j in range(4)])
    cue('Headshot','弱点命中',[(0,clack(1920),1),(.017,metal(1359,.18),.72)])
    cue('React','元素反应',[(0,air(.41,1460,5590,.03,9),.36),(.01,slide(.39,112,876,.007,7,7),.47),(.022,metal(376,.35),.6)])
    cue('Dive','破空俯冲',[(0,slide(.88,2100,235,.135,1.82,2.7,.18),.44),(.06,air(.78,670,4100,.24,2.5),.5)])
    cue('Charge','铠甲冲锋',[(0,air(.94,76,720,.11,1.7),.56),(0,slide(.88,85,422,.16,1.78,2.51,.4),.6)]+
        [(.112*i,clack(511+i*76),.25) for i in range(5)])
    cue('Bow','弩弦绷紧',[(0,slide(.86,360,880,.04,1.61,3,.42),.52),(.037,air(.68,1450,2990,.16,2.4),.18),(.69,clack(1425),.48)])
    cue('Vent','炉门释压',[(0,clack(497),1),(.04,air(.91,1220,5940,.094,1.41),.34),
        (.144,slide(.68,571,337,.06,1.9),.42)])
    cue('Hammer','重锤抬起',[(0,metal(217,.72),.86),(.054,air(.73,210,1350,.158,2.89),.32),(.38,metal(307,.55),.41)])
    cue('Pulse','机枢脉冲',[(0,slide(.92,157,308,.022,2.3,3.4,.51),.74),(.22,slide(.71,386,787,.039,3.5,4),.44)])
    cue('Bell','祭工摇铃',[(0,metal(721,.8),.86),(.135,metal(963,.63),.57),(.317,metal(721,.56),.7)])
    cue('Ripple','潜袭者破水',[(0,air(.72,417,5100,.135,2.6),.75)]+[
        (.033*i,slide(.19,f,f*2.13,.003,16,24),.33) for i,f in enumerate((363,242,304,278,450,375,715))])
    cue('BossPhase','装甲重组',[(0,note('drum',32,.87),1),(0,metal(116,1.7),.61),
        (.12,air(1,173,1850,.25,3.8),.35),(.36,clack(452),.7),(.52,clack(569),.88)])
    cue('Wedge','定界楔锁合',[(0,clack(395),.77),(.06,metal(293.66,1.4),.61),
        (.152,note('bell',69,1.24),.51),(.288,note('bell',74,1.24),.4)])
    cue('Warning','地面机关启动',[(0,clack(810),.5),(.08,slide(.53,270,820,.075,2.5,5,.36),.63),
        (.34,air(.52,780,3130,.1,4),.41)])
    cue('Swap','武器嵌合',[(0,air(.236,370,1520,.047,10),.6),(.065,clack(666),1),(.123,clack(935),.66)],.105)
    cue('ReloadCancel','中断装填',[(0,clack(731),.5),(.026,slide(.162,295,102,.008,12),.76)],.113)
    cue('Skill0','破阵步',[(0,air(.36,180,1880,.042,6),.66),(.035,slide(.35,478,88,.066,5,6),.91),
        (.148,metal(294,.58),.38),(.16,note('drum',40,.56),.68)])
    cue('Skill1','守锋',[(0,clack(554),.87),(.027,metal(435,.77),.58),(.059,metal(654,.74),.4)])
    cue('Skill2','牵制弹',[(0,air(.165,1210,7040,.005,16),.54),(.012,slide(.46,1203,343,.004,7.2,13),.63),
        (.16,note('wood',77,.32),.63),(.26,note('wood',84,.32),.54)])
    cue('Skill3','快装滑步',[(0,air(.46,335,2030,.062,5.8),.67),(.035,slide(.27,71,244,.028,7),.77),
        (.122,clack(1102),.82),(.224,clack(1573),.78)])
    cue('BurstReady','爆发就绪',[(i*.078,note('bell',k,.84),g) for i,(k,g) in
        enumerate(((62,.63),(69,.51),(74,.62),(78,.48)))],.154)
    cue('Burst','职业爆发',[(0,slide(.83,110,478,.151,2.4,4,.6),.37),(.02,air(.9,265,2030,.26,2.1),.35),
        (.33,note('drum',34,.94),1.23),(.34,metal(144,1.3),.6),(.377,metal(216,1.16),.54)])
    cue('BurstEnd','爆发退潮',[(0,slide(.8,511,132,.046,3,4),.43),(.05,air(.7,173,1745,.057,3),.21)],.102)
    cue('Coin','拾取金币',[(0,note('wood',81,.11),.51),(.032,metal(1568,.185),.63)],.115)
    cue('Chest','木箱开锁',[(0,clack(466),1),(.04,air(.424,172,973,.021,8.5),.54),
        (.093,slide(.38,133,364,.034,5,9,.47),.48),(.303,note('bell',74,.76),.37)],.149)
    cue('Trade','收讫',[(0,clack(1550),.81),(.062,clack(1206),1),(.141,note('pluck',76,.55),.41)],.15)
    cue('Heal','生命补给',[(0,note('reed',67,.68),.46),(.118,note('bell',71,.67),.32),
        (.238,note('bell',74,.77),.41)],.142)
    cue('GuardRestore','护盾复位',[(0,slide(.43,262,523,.067,4,6,.2),.5),(.153,metal(784,.37),.31)],.098)
    cue('Stamina','返还体力',[(0,air(.17,428,2700,.029,12),.25),(.052,note('wood',68,.24),.29)],.09)
    cue('Map','摊开地图',[(0,air(.257,650,3760,.07,7),.43),(.08,note('pluck',66,.42),.41)],.084)
    cue('MapPin','标记去向',[(0,clack(874),.29),(.027,note('bell',81,.45),.47)],.096)
    cue('Select','切换焦点',[(0,note('wood',77,.079),.46),(0,air(.07,2600,6010,.003,61),.08)],.082)
    for name,label,notes in (('Confirm','确认',(69,76)),('Back','返回',(69,62)),('Locked','暂不可用',(51,50))):
        cue(name,label,[(i*.052,note('wood' if name=='Locked' else 'pluck',k,.287),.5) for i,k in enumerate(notes)],.113)
    # Voiced nonverbal replies. The formants move between two vowels and
    # the pitches slide independently of the dialogue's subtitle display.
    def vowel(sec, f0, f1, start, end):
        t = timebase(sec)
        k = .5-.5*np.cos(np.pi*t/sec)
        f = (1-k)*f0 + k*f1 + .012*f0*np.sin(31*t)
        p = TAU*np.cumsum(f)/RATE
        sig = np.zeros_like(t)
        for n in range(1,30):
            w = .64/n
            for lo,hi,bw,g in zip(start,end,(92,164,244),(.67,.37,.117)):
                w += g*np.exp(-.5*((n*f-((1-k)*lo+k*hi))/bw)**2)
            sig += w*np.sin(n*p+.074*np.sin(2*p))
        return (sig+.023*noise(len(t),380,4700))*env(t,.042,.35,.11)
    m,u,a,i = (258,1080,2460),(346,831,2414),(672,1320,2580),(318,2160,2960)
    cue('Keeper','记录员应答',[(0,vowel(.22,178,216,m,i),.51),(.237,vowel(.33,201,159,a,m),.55)],.129)
    cue('Guide','领航员应答',[(0,vowel(.33,145,205,u,a),.54),(.291,vowel(.214,192,158,u,m),.46)],.129)
    cue('Mechanic','修理师应答',[(0,vowel(.19,119,127,a,m),.68),(.203,vowel(.29,130,108,a,u),.51)],.129)


    # Additional one-shots are appended after the original bank. Keeping the
    # render order stable keeps the previous masters sample-for-sample intact.
    # Soft heel, toe and a little cloth movement share the contact, with a
    # separate recording for each foot and a heavier two-footed landing.
    def sole(kind, side, land):
        body = (111, 144, 97, 127)[kind]*(1.02 if side else .96)
        length = .204 if not land else .308
        heel = slide(length,body*1.81,body*(.59 if land else .73),.002,24 if land else 34,57,.17)
        parts = [(0,heel,.96),(.003,air(.121,127,468,.002,36),.52),
                 (.029,air(.166,353,1451,.02,23),.21)]
        toe = .046 if side else .034
        if kind==0:    # stone and small loose grit
            parts += [(.001,air(.085,830,4960,.001,67),.40),(toe,air(.117,724,2772,.005,23),.24)]
            for j in range(3):
                parts.append((toe+.013*j,metal(1182+547*j,.039),.09))
        elif kind==1:  # deck plank and a dowel
            parts += [(0,metal(294 if side else 263,.142),.52),
                      (toe,slide(.142,474,398,.002,36,26,.23),.25),
                      (toe+.012,air(.092,500,1651,.002,37),.19)]
        elif kind==2:  # bolted plates
            parts += [(.001,metal(407 if side else 357,.229),.52),
                      (.012,metal(831 if side else 785,.19),.26),
                      (toe,clack(1090+88*side),.20)]
        else:          # shallow water
            parts += [(.004,air(.158,210,962,.008,26),.66),(toe,air(.19,1090,6251,.012,18),.37)]
            for j in range(4):
                p=(241+110*j)*(1+.06*side)
                parts.append((.025+.023*j,slide(.096,p,p*2.31,.004,36,24,.07),.22))
        if land:
            parts += [(.025,slide(.21,142,52,.001,18,31,.38),.82),(.049,air(.153,255,1432,.007,18),.42)]
        return parts

    for i, (key, title) in enumerate((('Stone','石道'), ('Board','栈板'), ('Iron','铁板'), ('Water','浅水'))):
        for s, suffix in enumerate(('L','R')):
            cue('Step'+key+suffix,title+('左步','右步')[s],sole(i,s,False),.071 if i!=3 else .087)
        cue('Land'+key,title+'落地',sole(i,0,True),.12)

    # New takes for each forged weapon. The main strike is one sound event.
    # No delayed fake hits; counters and return strokes belong to gameplay.
    for i,(title,base,sec,band,grind,edge) in enumerate((
            ('回锋大剑',197,.36,1280,.34,624),('断垣大剑',107,.55,682,.78,289),
            ('追影短刃',531,.136,2932,.08,1940),('裂甲短刃',326,.159,2249,.47,1172),
            ('踏风长刀',353,.285,2064,.16,1326),('沉月长刀',217,.401,1312,.46,683))):
        t=timebase(sec)
        blade=noise(len(t),104+base,band)*np.sin(np.pi*t/sec)**2
        scrape=noise(len(t),541,3732)*env(t,.013,19)
        arc=slide(sec,base*2.14,base*.58,sec*.102,1.2/sec,2.5/sec,.13)
        parts=[(0,blade,.66),(.001,scrape,grind),(0,arc,.60),(.009,metal(edge,sec*.82),.44)]
        if i==0: parts += [(.011,metal(edge*1.5,.227),.36)]
        if i==1: parts += [(.014,slide(.32,204,51,.018,12,17,.33),.52)]
        if i==3: parts += [(.015,clack(1482),.32)]
        if i==4: parts += [(.044,air(.217,1063,3683,.063,5),.35)]
        if i==5: parts += [(.059,metal(452,.359),.44)]
        cue(f'Weapon{i//2}V{1+i%2}',title,parts,.131 if i//2==1 else .189)

    for i,(title,body,length,tap,port) in enumerate((
            ('余响手枪',158,.245,1690,7100),('护路手枪',118,.246,1220,4600),
            ('环流冲锋枪',242,.119,1930,6820),('钉阵冲锋枪',169,.147,1190,4360),
            ('穿梁步枪',72,.322,1050,5900),('校准步枪',116,.307,2210,8730))):
        parts=[(0,air(.085,451,port,.001,46),.84),(0,slide(length,645,body,.001,24,81,.31),1.38),
               (.006,air(length,67,758,.002,6.7/length),.73),(.03,clack(tap),.39)]
        if i==0: parts += [(.089,metal(784,.263),.35),(.12,air(.13,807,3920,.008,22),.22)]
        if i==1: parts += [(.009,slide(.146,177,62,.001,16,33,.17),1.04)]
        if i==2: parts += [(.004,air(.111,1870,6223,.019,13),.28)]
        if i==3: parts += [(.062,metal(431,.129),.44)]
        if i==4: parts += [(.02,slide(.262,262,49,.01,12,18,.29),.84),(.075,metal(328,.29),.27)]
        if i==5: parts += [(.036,slide(.192,1382,881,.007,19,13),.34),(.094,clack(892),.36)]
        cue(f'Weapon{3+i//2}V{1+i%2}',title,parts,.147 if i//2==1 else .19)


def validate(manifest):
    names = set()
    tracks = {}
    for item in manifest['sounds']:
        name = item['name']
        if name in names:
            raise ValueError(f'duplicate cue {name}')
        names.add(name)
        path = OUT / (name+'.wav')
        if hashlib.sha256(path.read_bytes()).hexdigest() != item['sha256']:
            raise ValueError(f'master changed for {name}')
        with wave.open(str(path),'rb') as src:
            if (src.getframerate(),src.getsampwidth(),src.getnchannels(),src.getnframes()) != (
                    RATE,2,item['channels'],item['samples']):
                raise ValueError(f'inconsistent PCM format for {name}')
            a = np.frombuffer(src.readframes(src.getnframes()),dtype='<i2').astype(float).reshape(-1,src.getnchannels())/32768
        if np.abs(a).max()>.95 or np.std(a)<.01 or np.max(np.abs(a.mean(axis=0)))>.01:
            raise ValueError(f'level outside headroom for {name}')
        if item['looping']:
            # Reject a join louder than an ordinary transient in the same stem.
            if a.shape[1]!=2 or np.max(np.abs(a[0]-a[-1])) > np.percentile(np.abs(np.diff(a,axis=0)),99.999)+.002:
                raise ValueError(f'loop join for {name}')
        if name.startswith('MUS_'):
            tracks.setdefault(item['theme'],{})[item['layer']] = item['samples']
    if set(tracks)!=set(SCORE):
        raise ValueError('missing score')
    for s in ('Stone','Board','Iron','Water'):
        if not {f'SFX_Step{s}L',f'SFX_Step{s}R',f'SFX_Land{s}'} <= names:
            raise ValueError(f'missing contact sounds on {s}')
    if not {f'SFX_Weapon{w}V{v}' for w in range(6) for v in (1,2)} <= names:
        raise ValueError('incomplete weapon variants')
    for key,part in SCORE.items():
        n = round(64*60*RATE/part.bpm)
        expected = ('Base',) if key in ('Camp','Dawn') else ('Base','Drive','Edge')
        if tracks[key] != {layer:n for layer in expected}:
            raise ValueError(f'unmatched stems for {key}')
    print(f"Validated {len(names)} masters ({len(tracks)} themes) at {RATE} Hz.")


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true',help='read and verify masters without regenerating')
    args = parser.parse_args()
    manifest_path = SOURCE / 'manifest.json'
    if args.check:
        validate(json.loads(manifest_path.read_text(encoding='utf-8')))
    else:
        OUT.mkdir(exist_ok=True,parents=True)
        SOURCE.mkdir(exist_ok=True,parents=True)
        for key,item in SCORE.items():
            compose(key,item)
            note.cache_clear()
        ambience()
        foley()
        manifest = dict(source='Scripts/ExpeditionAudio.py', sampleRate=RATE, seed=130163,
                        origin='原创程序合成。振荡器、滤波噪声和自编曲谱，无外部采样。', sounds=ENTRIES)
        validate(manifest)
        manifest_path.write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+'\n',encoding='utf-8',newline='\n')
