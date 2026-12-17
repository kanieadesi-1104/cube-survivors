"""In-progress expedition score and effects, with oscillator and noise models.

Requires Python 3.10+ and NumPy. No samples, external services or soundfonts.
Composition functions only. See the handoff in deliver-cube-survivors before using.
Output masters are intended for Saved and imported SoundWave assets for Content.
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
