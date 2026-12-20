"""Paired exact-boundary regression: flag any previously correct edge that becomes wrong."""
import argparse,subprocess,json,concurrent.futures
from boundary_accuracy import cases,boundary_map,evaluate
from regional_accuracy import regions,commands
from pathlib import Path
def run(job):
 l,n,raw,gold,mode,cmd1,cmd2=job
 outputs=[]
 for cmd in [cmd1,cmd2]:
  r=subprocess.run(cmd,input=raw.encode(),capture_output=True,timeout=120)
  if r.returncode:return dict(lang=l,case=n,mode=mode,integrity=False,exit=r.returncode)
  outputs.append(r.stdout.decode())
 solid,g=boundary_map(gold);s,a=boundary_map(outputs[0]);t,b=boundary_map(outputs[1])
 if solid!=s or s!=t:return dict(lang=l,case=n,mode=mode,integrity=False)
 bad=[];good=[]
 for k in a.keys()|b.keys()|g.keys():
  d,x,y=(m.get(k,'J') for m in [g,a,b])
  if x==d and y!=d:bad.append((k,d,x,y,solid[k-8:k]+'|'+solid[k:k+8]))
  if x!=d and y==d:good.append(k)
 return dict(lang=l,case=n,mode=mode,integrity=True,new_wrong=bad,corrected=len(good),before=evaluate(raw,gold,outputs[0]),after=evaluate(raw,gold,outputs[1]))
if __name__=='__main__':
 p=argparse.ArgumentParser(description=__doc__)
 p.add_argument('--previous-tidy',required=True,type=Path);p.add_argument('--previous-restore',required=True,type=Path)
 p.add_argument('--tidy',required=True,type=Path);p.add_argument('--restore',required=True,type=Path)
 p.add_argument('--json',type=Path);a=p.parse_args();jobs=[]
 for l,n,r,g in list(cases())+[(l,'regional',f,fg) for l,r,g,f,fg,o in regions()]:
  for (m,p),(mm,q) in zip(commands(a.previous_tidy,a.previous_restore),commands(a.tidy,a.restore)):jobs.append((l,n,r,g,m,p,q))
 with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:out=list(pool.map(run,jobs))
 print('cases',len(out),'integrity',sum(r['integrity'] for r in out),'new_wrong',sum(len(r.get('new_wrong',[])) for r in out),'corrected',sum(r.get('corrected',0) for r in out))
 for r in out:
  if not r['integrity'] or r.get('new_wrong'):print(r['lang'],r['case'],r['mode'],r.get('new_wrong',[])[:4])
 if a.json:a.json.write_text(json.dumps(out,ensure_ascii=False,indent=2))
 raise SystemExit(1 if any(not r['integrity'] or r.get('new_wrong') for r in out) else 0)
