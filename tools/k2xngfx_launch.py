"""Started by Nsight Graphics in place of the game (k2xauto.py with K2X_NGFX): Nsight cuts --args at every space, and our paths have some. Copied to a folder without spaces; spec.json beside it says what to run."""
import json, os, subprocess, sys
s = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'spec.json'), encoding='utf-8'))
with open(s['err'], 'wb') as e:
    sys.exit(subprocess.run(s['run'], cwd=s['cwd'], stdout=subprocess.DEVNULL, stderr=e).returncode)
