"""Independent paragraph-reconstruction cases. Usage: NORMAL_CLI TEST3_CLI TEST4_CLI OUTPUT_DIR."""
from pathlib import Path
import re,subprocess,json,sys
normal,baseline,current,out=sys.argv[1:]
root=Path(out);root.mkdir(parents=True,exist_ok=True)
p=[
"기록원은 붉은 봉투를 발견했다.\n봉투 안에 낡은 사진이 들어 있었다.",
"한편 항구에서는 배가 출발을 기다렸다.\n항구의 배는 짐을 실은 뒤 불빛을 밝혔다.",
"다음 날 연구소에 담당자가 도착했다.\n담당자는 연구소의 잠긴 문을 열었다."
]
g='\n\n'.join(p)+'\n'
p2=[
"관측소의 온도계는 아침부터 높은 수치를 나타냈다.\n관측소의 온도계를 담당한 민서는 수치를 기록했다.\n그녀는 온도계의 기록을 다시 확인했다.",
"한편 지하 창고에서는 전원 장치가 멈췄다.\n창고의 전원 장치를 맡은 준호는 장비를 확인했다.\n그는 창고의 전원 장치를 새것으로 바꾸었다.",
"그날 밤 마을 회관에는 지도가 걸렸다.\n마을 회관의 지도에 표시된 지점을 살펴보았다.\n그들은 마을 회관의 지도 옆에 메모를 남겼다."
]
g2='\n\n'.join(p2)+'\n'
def damage(t):
 # retain exact non-whitespace chars; artificial cuts and blank gaps
 return '\n\n'.join(t[i:i+9] for i in range(0,len(t),9))
# Construct a streaming pattern destroying each physical sentence internally,
# and also losing any distinction between paragraph & sentence separators.
g3='The harbor records contained the names of arriving vessels.\nThe harbor records were organized by vessel name.\nThe clerk checked the vessel records again.\n\nMeanwhile, the weather station issued a storm advisory.\nThe weather station received fresh observations.\nThe station recorded the storm advisory.\n'
g4='港の古い倉庫には航海日誌が保管されていた。\n倉庫の航海日誌には船の名前が記されていた。\n彼は航海日誌の記録を確かめた。\n\n翌日、研究所では新しい機械が運び込まれた。\n研究所の機械は調整を終えた。\n彼女は研究所の機械を点検した。\n'
C=[('01_short_flat',g,g.replace('\n\n',' ').replace('\n',' ').strip()+'\n'),
('02_every_sentence_blank',g2,g2.replace('\n\n','\n').replace('\n','\n\n')),
('03_single_lines',g2,g2.replace('\n\n','\n')),
('04_torn_local_mixed',g2,'\n\n'.join(damage(l) for l in g2.splitlines() if l)+'\n'),
('05_torn_english',g3,'\n\n'.join(damage(l) for l in g3.splitlines() if l)+'\n'),
('06_torn_japanese',g4,'\n\n'.join(damage(l) for l in g4.splitlines() if l)+'\n'),
('07_intact_mixed_guard',g2,g2),
('08_short_normal_paragraph','첫 번째 기록을 펼쳤다.\n그리고 두 번째 줄을 살펴보았다.\n\n두 번째 장에는 낡은 지도가 있었다.\n','첫 번째 기록을 펼쳤다. 그리고 두 번째 줄을 살펴보았다.\n\n두 번째 장에는 낡은 지도가 있었다.\n')]
def gap(t):
 d={};n=0
 for c in re.findall(r'\s+|\S+',t):
  if c.isspace():d[n]=c
  else:n+=len(c)
 return d
stats=[]
for name,g,d in C:
 a=root/name;a.mkdir(exist_ok=True)
 (a/'gold.txt').write_text(g);(a/'broken.txt').write_text(d);gg=gap(g);pa={k for k,v in gg.items() if v.count('\n')>=2}
 for mode in ['full','smart']:
  m={}
  for v,exe,args in [('normal',normal,[]),('test3',baseline,[mode]),('test4',current,[mode])]:
   s=subprocess.check_output([exe,*args],input=d.encode()).decode()
   (a/f'{v}_{mode}.txt').write_text(s)
   h=gap(s);pb={k for k,v in h.items() if v.count('\n')>=2}
   m[v]={'errors':sum(h.get(k,'')!=gg.get(k,'') for k in h.keys()|gg.keys()),'para_match':len(pa&pb),'para_out':len(pb),'para_gold':len(pa)}
  stats.append(dict(name=name,mode=mode,**m));print(name,mode,m)
(root/'results.json').write_text(json.dumps(stats,ensure_ascii=False,indent=2))
