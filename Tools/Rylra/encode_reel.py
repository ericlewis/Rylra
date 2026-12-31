"""Validate a fixed-timestep Unreal capture and encode the complete viewport."""
import json,struct,subprocess,sys
from pathlib import Path
src=Path(sys.argv[1])
out=Path(sys.argv[2])
route=src.parent.parent/'Checks'/src.name/'route.json'
if route.exists():
    report=json.loads(route.read_text())
    assert report['status']=='pass' and report['metres']>100
    stops=report['stops']
    assert stops[0]['frame']==0 and stops[-1]['step']=='Save living camp'
    assert not set(stops[0]['pack']).intersection(('Timber','Scrap','Components','Stone'))
    shots=[dict(label=s['step'],frame=s['frame']) for s in stops]
else:
    report=json.loads((src/'result.json').read_text())
    assert not report['error'],report
    shots=json.loads((src/'shots.json').read_text())
    assert shots[0]['walk_cm']>800
    assert all(s.get('yield',1)>0 for s in shots)
images=sorted(src.glob('*.png'))
assert len(images)==report['frames'] and images
dimensions=set()
for i,frame in enumerate(images):
    assert frame.stem==('%05d'%i),frame
    with frame.open('rb') as f:
        dimensions.add(struct.unpack('>II', f.read(24)[16:24]))
assert len(dimensions)==1 and dimensions.issubset({(1600,900),(1600,920)}),dimensions
ends=[s['frame'] for s in shots[1:]]+[len(images)]
metadata=src/'chapters.txt'
with metadata.open('w') as f:
    f.write(';FFMETADATA1\ntitle=Rylra • Salt Reach | UE 5.9 development capture\n')
    for item,end in zip(shots,ends):
        f.write(f"[CHAPTER]\nTIMEBASE=1/30\nSTART={item['frame']}\nEND={end}\ntitle={item['label']}\n")
cmd=['ffmpeg','-v','error','-n','-framerate','30','-i',str(src/'%05d.png'),'-i',str(metadata)]
audio=route.exists() or report.get('mix_start') is not None
if audio:
    # Both movies use the original UE master mix. The continuous take has no cuts.
    sound=src.parent.parent/'BouncedWavFiles'/(src.name+'.wav')
    info=json.loads(subprocess.check_output(['ffprobe','-v','error','-select_streams','a:0',
                    '-show_entries','stream=duration,sample_rate,channels','-of','json',str(sound)]))['streams'][0]
    cmd+=['-i',str(sound)]
    if route.exists():
        assert abs(float(info['duration'])-len(images)/30)<.15, (info,len(images))
    else:
        # Drop the matching intervals between review shots and fade only at cuts.
        filters=[]
        for i,(shot,end) in enumerate(zip(shots,ends)):
            start=shot['time']-report['mix_start']
            length=(end-shot['frame'])/30
            assert abs(length-shot['duration'])<.045,(shot,length)
            assert 0<=start and start+length<=float(info['duration'])+.06
            # The mixer finishes on a buffer boundary. Fade the last available
            # samples before padding any fraction of a frame at the end.
            available=min(length,float(info['duration'])-start)
            assert available>=.024
            filters.append(f'[2:a]atrim=start={start:.6f}:duration={length:.6f},asetpts=PTS-STARTPTS,'
                           f'afade=t=in:d=0.012,afade=t=out:st={available-.012:.6f}:d=0.012,'
                           f'apad=whole_dur={length:.6f}[a{i}]')
        # Leave headroom for intersample peaks and AAC overshoot on blasts.
        filters.append(''.join(f'[a{i}]' for i in range(len(shots)))+f'concat=n={len(shots)}:v=0:a=1,volume=-3dB[mix]')
        cmd+=['-filter_complex',';'.join(filters)]
cmd+=['-map','0:v']
if audio:
    cmd+=['-map','2:a:0' if route.exists() else '[mix]','-c:a','aac','-b:a','224k']
# The Mac viewport can be 920 pixels high. Its compass uses the top ten pixels.
cmd+=['-map_metadata','1','-map_chapters','1','-vf','scale=out_color_matrix=bt709,format=yuv420p',
     '-colorspace','bt709','-color_primaries','bt709','-color_trc','bt709','-c:v','libx264','-preset','fast','-crf','16',
     '-movflags','+faststart',str(out)]
subprocess.run(cmd,check=True)
subprocess.run(['ffmpeg','-v','error','-xerror','-i',str(out),'-f','null','-'],check=True)
if route.exists():
    # A local file URL cannot fetch JSON in many browsers. Export the measured
    # checkpoints alongside the movie so the viewer needs no HTTP service.
    labels={'Craft Fire':'Craft a stone hearth','Craft Locker':'Craft a camp locker',
            'Gather Timber':'Cut timber','Gather Stone':'Mine stone','Gather Scrap':'Salvage scrap',
            'Save living camp':'Save the camp','Stoke hearth':'Light the hearth',
            'Claim camp locker':'Claim the locker','Mark stone on the chart':'Pin a deposit'}
    data=dict(frames=len(images),stops=[
        dict(step=labels.get(s['step'],s['step']),frame=s['frame'],metres=s['metres'],pack=s['pack'])
        for s in stops])
    # The checked-in viewer can show each exact checkpoint without the movie.
    frames=out.parent/'Frames'
    frames.mkdir(exist_ok=True)
    selection='+'.join(f"eq(n,{s['frame']})" for s in stops)
    subprocess.run(['ffmpeg','-v','error','-n','-i',str(out),'-vf',f"select='{selection}'",
                    '-fps_mode','passthrough','-frame_pts','1','-q:v','3','-an',
                    str(frames/'%05d.jpg')],check=True)
    for stop in stops:
        assert (frames/f"{stop['frame']:05d}.jpg").stat().st_size
    (out.parent/'checkpoints.js').write_text('const saltReachRecording = '+json.dumps(data,indent=2)+';\n')
print('Verified',len(images),'frames and',len(shots),'chapters')
