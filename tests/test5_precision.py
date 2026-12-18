"""Independent authored high-confidence repair and protection fixtures."""
import itertools,subprocess,sys,random,json,pathlib,re
from multilingual_sim import key,edges
L={
'ko':('깊은 밤의 기록 1권','어째서 그곳에서 멈췄느냐','그는 돌아갈 곳이 없다고 생각하고','그녀는 작은 책을 천천히 펼쳤다.'),
'en':('Chapter 7 Lost signal','Why did you wait at the gate','He did not want to leave the station','She checked the notebook on the desk.'),
'zh':('第3章 冬日','你为什么还留在那里','他不想独自离开那座小镇','她认真检查了桌上的记录。'),
'ja':('第4章 古い地図','どうしてそこに残ったの','彼は一人でその町を去りたくなかった','彼女は机の上の記録を確かめた。')
}
pairs=[('[',']'),('{','}'),('(',')'),('［','］'),('｛','｝'),('（','）'),('【','】'),('〔','〕'),('〖','〗'),('〘','〙'),('〚','〛'),('〈','〉'),('《','》'),('＜','＞'),('«','»'),('‹','›'),('「','」'),('『','』'),('“','”'),('‘','’'),('[[{','}]]'),('【〔','〕】'),('{{[',']}}')]
def fixtures():
 for lang,(title,x,y,v) in L.items():
  for idx,(a,b) in enumerate(pairs):
   for gap in ('\n','\n\n'):
    o=a+gap+'     '+title+gap+b
    yield lang,'title',o,a+title+b
   for d in (1,2):
    o=a*d+x+' !  '+y+' \n…….'+b*d
    yield lang,'punctuation',o,a*d+x+'! '+y+'…….'+b*d
   for tail in ('…','...','！？'):
    o=a+y+'\n\n'+tail+b
    yield lang,'orphan',o,a+y+tail+b
  for q in ('"', '“', '「'):
   close={'"':'"','“':'”','「':'」'}[q]
   o=q+x+'!\n'+close;yield lang,'closing',o,q+x+'!'+close
  for n in (1,2,3):
   yield lang,'indent',' '*n+v,v
  for x1 in ('{\n    "name": "test",\n    "count": 3\n}', '[\n   item 1\n   item 2\n]', '  ID: 007\n  HP: 92/100','***\n…\n***','[Incorrect pair\n……}}','   column | value','    '+title,'  '+title,'https://example.org/a?x=12', '007’s notebook. Don’t touch it. Dr. A. arrived.', '  '+v+'   |  13'):
   yield lang,'protected',x1,x1
def run(cli,s,mode):
 return subprocess.check_output([cli,mode],input=s.encode()).decode()
def main():
 new,old,out=sys.argv[1:4];rows=[]
 for l,n,s,g in fixtures():
  for mode in ['full','smart']:
   a=run(old,s,mode);b=run(new,s,mode)
   assert key(s)==key(b),(l,n,s,b)
   assert run(new,b,mode)==b,(l,n,s,b)
   rows.append(dict(lang=l,case=n,mode=mode,exact=b==g,old_exact=a==g,protected=n=='protected',input=s,gold=g,result=b))
 pathlib.Path(out).write_text(json.dumps(rows,ensure_ascii=False,indent=2))
 print('precision',len(rows),'old exact',sum(r['old_exact'] for r in rows),'new exact',sum(r['exact'] for r in rows))
 for n in sorted(set(r['case'] for r in rows)):
  a=[r for r in rows if r['case']==n];print(n,len(a),sum(r['old_exact'] for r in a),sum(r['exact'] for r in a))
 for r in [r for r in rows if not r['exact']][:12]: print('miss',r['lang'],r['case'],repr(r['input']),repr(r['result']),repr(r['gold']))
    assert all(r['exact'] for r in rows), 'precision or protection regression'
if __name__=='__main__':main()
