# mk.py NAME [cov]: exe/NAME/K2XPC.exe from the checkout's objects, with those files of src/NAME compiled anew in place of the checkout's. Run with env.sh sourced, in build/svc
import sys, re, subprocess, os
S = '<scratch>'; name = sys.argv[1]; cov = 'cov' in sys.argv; L = open(S + '/cmds.txt').read().split('\n'); k = [l for l in L if l.strip()][-1]
i = k.index('lld-link.exe') + len('lld-link.exe'); args = k[i:]; args = args[:args.rindex('&&')] if '&&' in args else args; rsp = open(S + '/kz2.rsp').read(); D = S + '/exe/' + name; os.makedirs(D, exist_ok=True); os.makedirs(S + '/obj/' + name, exist_ok=True)
for f in os.listdir(S + '/src/' + name):
    n = f[:-4]; 
    if not f.endswith('.cpp'): continue
    c = [l for l in L if re.search(r'runtime\\src\\%s\.cpp"?\s*$' % n, l) and ' -c ' in l][0]; o = S + '/obj/' + name + '/' + n + '.obj'; src = S + '/src/' + name + '/' + f
    a = 'CMakeFiles\\kz2.dir\\runtime\\src\\' + n + '.cpp.obj'; assert a in rsp, n; rsp = rsp.replace(a, '"' + o + '"')
    if os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(src) and not cov: continue
    c = re.sub(r'/Fo\S*%s\.cpp\.obj' % n, lambda m: '/Fo"' + o + '"', c); c = re.sub(r'/Fd\S+', '', c); c = re.sub(r'"?\S*(?:Killzone II PC)?[^"]*runtime\\src\\%s\.cpp"?\s*$' % n, lambda m: '"' + src + '"', c)
    c = c.replace('/nologo', '/nologo /clang:-iquote"<workspace>/spu-work/animation/runtime/src"', 1); c = c.replace(' -- ', (' -fprofile-instr-generate -fcoverage-mapping -- ' if cov and n == 'visibility' else ' -Z7 -- '), 1); r = subprocess.run(c, capture_output=True, text=True); print(n, r.returncode, '\n'.join(x for x in r.stderr.split('\n') if 'error' in x)[:3000] if r.returncode else '')
    if r.returncode: print(c[-600:]); sys.exit(1)
args = re.sub(r'/out:\S+', '/out:"' + D + '/K2XPC.exe"', args); args = re.sub(r'/implib:\S+', '/implib:"' + D + '/x.lib"', args); args = re.sub(r'/pdb:\S+', '/pdb:"' + D + '/x.pdb"', args)
if cov: args += ' "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/lib/clang/19/lib/windows/clang_rt.profile-x86_64.lib" /include:__llvm_profile_runtime'
open(D + '/k.rsp', 'w').write(rsp); args = re.sub(r'@\S+kz2\.rsp', lambda m: '@"' + D + '/k.rsp"', args)
r = subprocess.run('lld-link.exe ' + args, capture_output=True, text=True, shell=True); print('link', r.returncode, (r.stdout + r.stderr)[-1500:])
