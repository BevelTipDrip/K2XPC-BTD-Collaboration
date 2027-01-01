import sys,subprocess
import os; C=os.environ['CODE']; p=C+'/runtime/src/job_tapes.cpp'; S=os.path.dirname(os.path.abspath(__file__))+'/' # CODE: the checkout
subprocess.run(['git','-C',C,'checkout','-q','runtime/src/job_tapes.cpp'],check=True)
if sys.argv[1]=='on':
    s=open(p,encoding='utf-8',newline='').read(); a='int play(int argc, char** argv) {'; assert s.count(a)==1
    s=s.replace(a,'#include "%schain.inc"\n'%S+a+' if (getenv("CHAIN")) return chain(argc, argv);'); s=s.replace('#include <algorithm>','#include <bit>\n#include <random>\n#include <algorithm>',1); open(p,'w',encoding='utf-8',newline='').write(s)
