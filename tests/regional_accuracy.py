#!/usr/bin/env python3
"""Compare damaged regions on their own and embedded in heterogeneous prose.
Gold boundaries are known. Never assume all snippet decisions are correct."""
import argparse
import itertools
import subprocess
from collections import Counter
from pathlib import Path
from boundary_accuracy import DATA, damage, boundary_map, evaluate

def regions():
    original={l:list(itertools.chain.from_iterable(p)) for l,p in DATA.items()}
    for lang, sentences in original.items():
        distractor="\n\n".join(s for l,p in original.items() if l!=lang for s in p)
        # Two intact prose regions obscure the globally dominant physical width.
        width=19 if lang=="en" else 11
        raw=damage(sentences,width,True)
        gold="\n\n".join(sentences)
        yield lang,raw,gold,distractor+"\n\n"+raw+"\n\n"+distractor,distractor+"\n\n"+gold+"\n\n"+distractor,len(boundary_map(distractor)[0])

def commands(tidy,restore):
    for s in range(3):
        for b in range(3):
            yield f"tidy:{s}/{b}",[str(tidy.resolve()),*({0:["--split0"],1:[],2:["--preserve"]}[s]),*([f"--blank{b}"] if b else []),"--mapcheck"]
    for m in ("full","smart"):yield f"restore:{m}",[str(restore.resolve()),m]

def output(command,raw):
    p=subprocess.run(command,input=raw.encode(),capture_output=True,timeout=120,check=True)
    return p.stdout.decode()

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--tidy",required=True,type=Path);p.add_argument("--restore",required=True,type=Path)
    a=p.parse_args();total=Counter()
    for lang,raw,gold,full,full_gold,offset in regions():
        solid,g=boundary_map(gold)
        for mode,cmd in commands(a.tidy,a.restore):
            local=output(cmd,raw);embedded=output(cmd,full)
            ls,l=boundary_map(local);fs,f=boundary_map(embedded)
            if ls!=solid or fs!=boundary_map(full_gold)[0]:raise RuntimeError((lang,mode,"content"))
            misses=0;worse=0
            for i in range(1,len(solid)):
                desired=g.get(i,"J");a0=l.get(i,"J");b=f.get(offset+i,"J")
                if a0==desired and b!=desired:misses+=1
                elif a0!=desired and b==desired:worse+=1
            stats=evaluate(full,full_gold,embedded)
            total.update(cases=1,local_only_correct=misses,full_only_correct=worse,remaining=stats.get("remaining",0),regression=stats.get("regression",0))
            print(lang,mode,misses,worse,stats.get("remaining",0),stats.get("regression",0))
    print("TOTAL",dict(total))
    # A short, exactly sliced CJK prose run inside a different-language
    # document. Internal sentence breaks prove prose, not a decorative list.
    lines=["雨上がりの港には潮の匂いが漂っていた。作",
           "業員たちは濡れた桟橋に新しい板を運び、古",
           "い板と交換していた。真理は倉庫の前で修理",
           "の進み具合を確認した。"]
    outside="\n\n".join(itertools.chain.from_iterable(DATA["ko"]))
    raw="\n".join(lines)
    text=outside+"\n\n"+raw+"\n\n"+outside
    off=len(boundary_map(outside)[0]);cuts=list(itertools.accumulate(map(len,lines)))[:-1]
    errors=0
    for mode,cmd in commands(a.tidy,a.restore):
        for context,source,start in [("part",raw,0),("whole",text,off)]:
            got=output(cmd,source);solid,edges=boundary_map(got)
            if solid!=boundary_map(source)[0]:raise RuntimeError((mode,context,"content"))
            errors+=sum(edges.get(start+i,"J")!="J" for i in cuts)
    print("Short CJK region:",66,"known cut edges,",errors,"missed")
    return 1 if errors else 0
if __name__=="__main__":raise SystemExit(main())
