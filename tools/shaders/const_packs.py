# const_packs.py DIR: the fragment modules in DIR (KZ_SPV_DUMP=DIR, RENDERER.md) that hand a driver packHalf2x16 of two constants, as written and after
# spirv-opt has worked out what it can. None may have a first value that is not 0: one driver lost it (STATUS.md, 18 December 2026).
#   KZ_SPV_DUMP=DIR kz2 --prepare-shaders GPU_DIR PROGRAMS.bin 1     every pipeline of the list, one thread
import sys,os,re,subprocess,glob,struct,concurrent.futures as cf
SDK=glob.glob('C:/VulkanSDK/*/Bin')[0]
def half(x):
    import numpy as np; return float(np.float16(x))
def scan(f):
    out=[]
    for opt in (False,True):
        src=f
        if opt:
            src=f+'.opt'; r=subprocess.run([SDK+'/spirv-opt.exe','-O',f,'-o',src],capture_output=True)
            if r.returncode: out.append(('opt failed',[])); continue
        t=subprocess.run([SDK+'/spirv-dis.exe','--raw-id',src],capture_output=True,text=True).stdout
        if opt: os.remove(src)
        k={}; comp={}; cc={}
        for m in re.finditer(r'(%\d+) = OpConstant %\d+ (\S+)',t): k[m[1]]=m[2]
        for m in re.finditer(r'(%\d+) = OpConstantComposite %\d+ (%\d+) (%\d+)\n',t): comp[m[1]]=(m[2],m[3])
        for m in re.finditer(r'(%\d+) = OpCompositeConstruct %\d+ (%\d+) (%\d+)\n',t): cc[m[1]]=(m[2],m[3])
        hits=[]
        for m in re.finditer(r'OpExtInst %\d+ %\d+ PackHalf2x16 (%\d+)',t):
            a=comp.get(m[1]) or cc.get(m[1])
            if a and a[0] in k and a[1] in k: hits.append((k[a[0]],k[a[1]]))
        out.append(hits)
    return os.path.basename(f),out
if __name__=='__main__':
    fs=sorted(glob.glob(sys.argv[1]+'/*.frag.spv')); tot=[0,0]; nz=[0,0]; ex=[]
    with cf.ThreadPoolExecutor(16) as p:
        for name,(a,b) in p.map(scan,fs):
            for i,h in enumerate((a,b)):
                if h and h[0]!='opt failed':
                    tot[i]+=1; z=[x for x in h if float(x[0])!=0]
                    if z: nz[i]+=1; (len(ex)<12 and i==0) and ex.append((name,z[:2]))
    print(sys.argv[1],': %d modules; with a pack of two constants: %d as written, %d after spirv-opt; of those with a first value that is not 0: %d and %d'%(len(fs),tot[0],tot[1],nz[0],nz[1]))
    for e in ex: print('  ',e)
    sys.exit(1 if nz[0] or nz[1] else 0)
