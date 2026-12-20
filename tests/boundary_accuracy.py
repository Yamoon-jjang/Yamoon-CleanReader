#!/usr/bin/env python3
"""Ground-truth accuracy, separate from same-mode repeat stability.
Every test paragraph is one original sentence. Synthetic damage changes only
whitespace; a real sentence break is any newline, not a prescribed count.
Compare every character boundary, including undamaged ones, to catch regressions.
"""
import argparse
import collections
import itertools
import json
import random
import re
import subprocess
from pathlib import Path
from advanced_sim import DATA


def boundary_map(text):
    p = 0
    out = {}
    chars = []
    for piece in re.findall(r"\s+|[^\s]+", text):
        if piece.isspace():
            out[p] = "N" if "\n" in piece else "S"
        else:
            chars.append(piece)
            p += len(piece)
    out.pop(0, None)
    out.pop(p, None)
    return "".join(chars), out


def damage(sentences, width, padding, mixed=False, trailing=False):
    rng = random.Random(2519)
    rows = []
    for sent in sentences:
        if mixed and rng.randrange(4) == 0:
            rows.append(sent)
            continue
        chunks = []
        k = 0
        while k < len(sent):
            w = rng.randrange(7, width + 1) if mixed else width
            chunks.append(sent[k:k+w])
            k += w
        gap = "\n\n" if padding else "\n"
        rows.append(gap.join((" " if padding else "") + x + ("   " if trailing and i+1<len(chunks) else "")
                             for i,x in enumerate(chunks)))
    return "\n\n".join(rows)


def cases():
    for lang, p in DATA.items():
        sentences = list(itertools.chain.from_iterable(p))
        gold = "\n\n".join(sentences)
        yield lang, "clean", gold, gold
        for width in (11, 19, 27):
            for padding in (False, True):
                yield lang, f"cut{width}_{int(padding)}", damage(sentences,width,padding),gold
        yield lang, "mixed", damage(sentences,26,True,True),gold
        # Irregular damage in a recurring passage: intact witnesses are actual
        # source rows, never entries in a test-specific spelling dictionary.
        recurrent = sentences * 4
        yield lang, "witness", gold + "\n\n" + gold + "\n\n" + gold + "\n\n" + damage(sentences,26,True,True), "\n\n".join(recurrent)
        yield lang, "witness_padded", gold + "\n\n" + gold + "\n\n" + gold + "\n\n" + damage(sentences,26,True,True,True), "\n\n".join(recurrent)
    # Cross-script scenes, separate languages without a document-wide veto.
    sentences = [s for group in zip(*(list(itertools.chain.from_iterable(DATA[l])) for l in DATA))
                 for s in group]
    gold = "\n\n".join(sentences)
    yield "multi", "mixed", damage(sentences,26,True,True),gold


def evaluate(raw, gold, output):
    t, r = boundary_map(raw)
    u, g = boundary_map(gold)
    v, o = boundary_map(output)
    if t != u or v != u:
        return {"integrity": False}
    c=collections.Counter()
    for k in r.keys() | g.keys() | o.keys():
        a,b,d=(m.get(k,"J") for m in (r,g,o))
        if a != b:
            c["damaged"] += 1
            c["repaired" if d==b else "remaining"] += 1
        elif d!=b:
            c["regression"] += 1
        if d!=b:
            c["error_"+b+"_"+d] += 1
    return {"integrity": True, **c}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--tidy",required=True,type=Path)
    p.add_argument("--restore",required=True,type=Path)
    p.add_argument("--json",type=Path)
    p.add_argument("--reference",type=Path,help="Previous JSON: fail on any case with more missed or newly damaged boundaries")
    a=p.parse_args()
    rows=[]
    for lang, name, raw, gold in cases():
        commands=[(f"tidy:{s}/{b}",[str(a.tidy.resolve()),*({0:["--split0"],1:[],2:["--preserve"]}[s]),*([f"--blank{b}"] if b else []),"--mapcheck"]) for s in range(3) for b in range(3)]
        commands += [(f"restore:{m}",[str(a.restore.resolve()),m]) for m in ("full","smart")]
        for mode,command in commands:
            res=subprocess.run(command,input=raw.encode(),capture_output=True,timeout=120)
            data=evaluate(raw,gold,res.stdout.decode()) if res.returncode==0 else {"integrity":False,"exit":res.returncode}
            rows.append(dict(lang=lang,case=name,mode=mode,**data))
    for l in ("ko","en","zh","ja","multi","all"):
        subset=[r for r in rows if l=="all" or r["lang"]==l]
        print(l,"cases",len(subset),"integrity",sum(r["integrity"] for r in subset),
              *(f"{key}={sum(r.get(key,0) for r in subset)}" for key in ("damaged","repaired","remaining","regression")))
    if a.json:a.json.write_text(json.dumps(rows,ensure_ascii=False,indent=2))
    if a.reference:
        before={(r["lang"],r["case"],r["mode"]):r for r in json.loads(a.reference.read_text())}
        failures=[]
        for r in rows:
            key=(r["lang"],r["case"],r["mode"])
            b=before.pop(key,None)
            if not b or not r["integrity"] or any(r.get(k,0)>b.get(k,0) for k in ("remaining","regression")):
                failures.append(key)
        failures.extend(before)
        print("Reference comparison:",len(failures),"worse or missing cases")
        for key in failures:print("FAIL",*key)
        if failures:return 1
    return 0 if all(r["integrity"] for r in rows) else 1
if __name__=="__main__":raise SystemExit(main())
