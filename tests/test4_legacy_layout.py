"""Original authored Korean fixture, simulates 1990s display-column wrapping."""
import subprocess,sys,unicodedata
from advanced_sim import DATA
from multilingual_sim import key,edges
def width(c):return 2 if unicodedata.east_asian_width(c) in 'WF' else 1
def wrap(p,limit):
    ls=[];r='';w=0
    for c in p:
        n=width(c)
        if w+n>limit:ls.append(r);r='';w=0
        r+=c;w+=n
    if r:ls.append(r)
    return '\n'.join(ls)
def run(cli,s,m):return subprocess.check_output([cli,m],input=s.encode()).decode()
a,b=sys.argv[1:3]
# Alternate authored texts with varied sentence lengths and explicitly retained
# first-line indentation or blank paragraph boundaries.
paras=[' '.join(p) for p in DATA['ko']]*6
for ind in (True,False):
    p=['  '+x if ind else x for x in paras]
    gold='\n\n'.join(p)
    src=('\n' if ind else '\n\n').join(wrap(x,66 if ind else 78) for x in p)
    for mode in ('full','smart'):
        old=run(b,src,mode);new=run(a,src,mode)
        assert key(src)==key(new) and run(a,new,mode)==new
        before=len(edges(old)^edges(gold));after=len(edges(new)^edges(gold))
        print('indent' if ind else 'blank',mode,'boundary errors',before,after)
        assert after<=before and (not ind or after<before),(ind,mode,before,after)
