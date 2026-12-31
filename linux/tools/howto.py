"""howto.py IN OUT: online/HOW TO PLAY ONLINE.txt as the Deck's launcher shows it: without the title (the page has it) and without the link, which nobody can copy from that page."""
import sys
t = open(sys.argv[1], encoding='ascii').read()
def cut(a, b):  # from the line that begins with a up to the one that begins with b
    global t
    i = t.index('\n' + a) + 1; t = t[:i] + t[t.index('\n' + b, i) + 1:]
def swap(a, b):
    global t
    assert t.count(a) == 1, a; t = t.replace(a, b)
cut('Another way, with a link.', 'PLAY A MATCH'); swap('server and your name.\n\nPLAY', 'server and your name.\n\n\nPLAY'); cut('  "What you copied is not', '  "No server answers."')
swap('  screen. ADD BY ADDRESS is easier there than the link.\n', '  screen.\n'); swap('userdata\\k2xpc.log', '~/K2XPC/userdata/k2xpc.log')
t = t[t.index('\n') + 1:].lstrip('\n'); assert 'link' not in t and '#join' not in t
open(sys.argv[2], 'w', encoding='ascii', newline='\n').write(t)
