"""Synthesise short mechanical sounds and the fire bed for Salt Reach, then import them."""
from array import array
from math import sin, exp, pi, sqrt, tau
from pathlib import Path
from random import Random
import wave

rate=48000
rng=Random(47001)
folder=Path(__file__).resolve().parents[2]/'Saved'/'Foley'
folder.mkdir(exist_ok=True)

def write(name, samples, peak):
    gain=32767*peak/max(abs(s) for s in samples)
    pcm=array('h',(round(s*gain) for s in samples))
    with wave.open(str(folder/(name+'.wav')),'wb') as wav:
        wav.setparams((1,2,rate,0,'NONE','NONE'))
        wav.writeframes(pcm.tobytes())

def contact(track,at,gain,modes):
    start=round(at*rate)
    for pitch,strength,duration in modes:
        for j in range(min(len(track)-start,int(duration*rate*7))):
            t=j/rate
            track[start+j]+=gain*strength*sin(tau*pitch*t)*exp(-t/duration)

def cloth(track,at,length,volume):
    low=high=0.
    i=round(at*rate)
    for j in range(int(length*rate)):
        y=j/(length*rate)
        white=rng.uniform(-1,1)
        low+=.065*(white-low)
        high+=.49*(white-high)
        track[i+j]+=volume*(high-low)*sin(pi*y)**1.5*(.66+.34*sin(29*y+5*sin(34*y)))

def generate():
    brass=[(369,.37,.011),(824,.35,.014),(1571,.31,.018),(2370,.11,.02),(4220,.14,.008)]
    leather=[(115,.62,.019),(246,.33,.017),(470,.19,.008),(806,.12,.007)]
    latch=[0.]*int(rate*.33)
    cloth(latch,0,.108,.22)
    contact(latch,.033,.43,brass)
    contact(latch,.080,.93,leather)
    contact(latch,.082,.70,brass)
    contact(latch,.104,.13,brass)
    cloth(latch,.072,.036,.84)
    write('SW_Latch',latch,.74)

    page=[0.]*int(rate*.43)
    contact(page,.005,.44,leather)
    cloth(page,0,.17,.33)
    cloth(page,.062,.21,.32)
    contact(page,.174,.20,brass)
    contact(page,.19,.42,leather)
    cloth(page,.173,.051,.48)
    write('SW_Fieldbook',page,.69)

    # Slow air, a mid-band hiss and many sparse, short resin pops. Wrap the
    # transients and overlap the noise tails so consecutive cycles meet cleanly.
    n=rate*11
    fade=rate//2
    fire=[]
    low=mid=high=0.
    for i in range(n+fade):
        t=i/rate
        x=rng.uniform(-1,1)
        low+=.013*(x-low)
        mid+=.079*(x-mid)
        high+=.42*(x-high)
        draft=.36+.11*sin(3*t)+.04*sin(6.9*t+sin(4*t))+.04*sin(17*t)
        fire.append(draft*(.7*low+.13*(mid-low)+.039*(high-mid)))
    for i in range(fade):
        w=i/fade
        fire[i]=sqrt(w)*fire[i]+sqrt(1-w)*fire[i+n]
    fire=fire[:n]
    for _ in range(490):
        i=rng.randrange(n)
        strength=.025+.47*rng.random()**7
        pitch=rng.uniform(500,4440)
        decay=rng.uniform(.0005,.0046)
        body=0
        for j in range(int(decay*rate*8)):
            t=j/rate
            body+=.4*(rng.uniform(-1,1)-body)
            fire[(i+j)%n]+=strength*(body+.37*sin(tau*pitch*t))*exp(-t/decay)
    write('SW_Kindling',fire,.89)

def install():
    import unreal as u
    lib=u.EditorAssetLibrary
    for name in ('SW_Fieldbook','SW_Latch','SW_Kindling'):
        path='/Game/Rylra/Audio/'+name
        if not lib.does_asset_exist(path):
            task=u.AssetImportTask()
            task.filename=str(folder/(name+'.wav'))
            task.destination_path='/Game/Rylra/Audio'
            task.automated=True
            task.save=True
            u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        sound=lib.load_asset(path)
        assert isinstance(sound,u.SoundWave),path
        is_fire=name=='SW_Kindling'
        sound.set_editor_property('loading_behavior',u.SoundWaveLoadingBehavior.FORCE_INLINE)
        sound.set_editor_property('looping',is_fire)
        category=lib.load_asset('/Game/Audio/Classes/'+('SFX' if is_fire else 'UI'))
        assert category
        sound.set_editor_property('sound_class_object',category)
        assert lib.save_loaded_asset(sound,False)
        u.log('Salt Reach sound '+sound.get_path_name()+' '+str(sound.get_editor_property('loading_behavior')))

generate()
try:
    import unreal
except ImportError:
    pass
else:
    install()
