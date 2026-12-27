#!/usr/bin/env python3
"""What one picture costs, without a window: GPU time as the kernel counts it, and the program's own time.

    SKULLMONKEYS_BLB=GAME.BLB tools/measure_pictures.py build/skullmonkeys "14 2 0" "14 2 247"

Each argument is a level, a part, and PORT_LAKE (which effects). 2840x1200 unless SC says another window scale.
Needs a driver that counts (Mesa's do). If there are two graphics cards, SDL_HINT_EGL_DEVICE=1 takes the second, and
__EGL_VENDOR_LIBRARY_FILENAMES=.../50_mesa.json (that of the 32-bit driver) keeps another maker's driver out of the way.
Two runs of different length are taken from each other, so that loading does not count.
"""
import os,subprocess,sys,time,glob,tempfile,shutil
def run(exe,l,p,k,frames):
    d=tempfile.mkdtemp(); open(d+'/i','w').write('window_scale = '+os.environ.get('SC','5')+'\n')
    e=dict(os.environ,SDL_VIDEODRIVER='offscreen',PORT_NO_AUDIO='1',PORT_FAST='1',PORT_WATER='1',
      PORT_LAKE=k,PORT_LEVEL=l,PORT_STAGE=p,
      PORT_VIEW='568',PORT_MAX_FRAMES=str(frames+1),PORT_CAPTURE=d+'/%04ld.ppm',PORT_CAPTURE_EVERY=str(frames),PORT_CONFIG=d+'/i',HOME=os.path.abspath(d),XDG_DATA_HOME=os.path.abspath(d),PORT_AUTOINPUT='60-2000:2000')
    a=time.time(); q=subprocess.Popen([exe],env=e,stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.STDOUT,preexec_fn=lambda:os.nice(10))
    gpu=0
    while q.poll() is None:
        best={}
        for f in glob.glob('/proc/%d/fdinfo/*'%q.pid):
            try: t=open(f).read()
            except OSError: continue
            if 'drm-engine-render' in t:
                v=dict(x.split(':',1) for x in t.splitlines() if ':' in x); best[v['drm-client-id']]=int(v['drm-engine-render'].split()[0])
        gpu=max(gpu,sum(best.values())); time.sleep(.01)
        if time.time()-a>90: q.kill()
    shutil.rmtree(d); r=os.times()
    return gpu,(r.children_user+r.children_system)
def cost(exe,l,p,k):
    r=[]
    for n in (150,450):
        t0=os.times(); g,t=run(exe,l,p,k,n); r.append((g,t-t0.children_user-t0.children_system))
    return (r[1][0]-r[0][0])/3e5/1000,(r[1][1]-r[0][1])/300*1000
if __name__=='__main__':
    for a in sys.argv[2:]:
        l,p,k=a.split(); g,c=cost(sys.argv[1],l,p,k); print('%s-%s lake %3s: GPU %5.2f ms  CPU %5.2f ms a picture'%(l,p,k,g,c),flush=True)
