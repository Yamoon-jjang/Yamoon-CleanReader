"""Cross-engine and heavily mixed damage fixtures; never treat legacy output as gold."""
import itertools,subprocess,sys,random,json,pathlib,re
from multilingual_sim import key,edges
from test5_precision import L
STORIES={
'ko':[
["소방서의 오래된 전화기가 새벽에 울렸다.","그 전화기는 수화기를 내려놓아도 계속 울렸다.","담당자는 전화기의 전선을 확인했다."],
["한편 산 너머의 기상대에서는 바람이 거세지고 있었다.","기상대 직원들은 풍속계의 기록을 확인했다.","그들은 기록을 본부로 전송했다."],
["이튿날 소방서 직원은 전화기의 부품을 교체했다.","그는 전선을 다시 정리하고 수화기를 들었다."],
["그날 밤 기상대의 전산기가 갑자기 멈췄다.","기상대 직원은 전산기의 전원 장치를 점검했다.","그녀는 예비 장치를 작동시켰다."],
["며칠 뒤 두 기관의 직원들이 함께 회의를 열었다.","회의에서는 오래된 장비의 교체 계획을 논의했다.","그들은 모든 장비의 목록을 만들었다."],
["한편 동쪽 마을에서는 새로운 안내판이 설치되었다.","안내판에는 비상 연락처와 대피소가 표시되어 있었다."]],
'en':[
["The old telephone in the fire station rang before dawn.","The telephone continued ringing after the receiver was replaced.","A technician inspected the telephone cable."],
["Meanwhile, the mountain weather station reported stronger winds.","The station staff checked the wind gauge.","They sent the measurements to headquarters."],
["The next day, the technician replaced the telephone's faulty switch.","He arranged the cable and tested the receiver."],
["That night, the weather station's computer suddenly stopped.","The station manager inspected the computer's power supply.","She connected a spare battery."],
["Days later, employees from both offices met in the town hall.","They discussed replacing the old equipment.","The meeting ended with a written inventory."],
["Meanwhile, new emergency signs appeared in the eastern village.","The signs listed telephone numbers and shelters."]],
'zh':[
["消防站的旧电话在黎明前突然响了。","这部电话放下听筒后仍然响个不停。","维修员仔细检查电话线。"],
["与此同时，山上的气象站报告风力正在增强。","气象站的工作人员检查了风速仪。","他们把测量结果发送到总部。"],
["第二天，维修员更换了电话的开关。","他整理电线并重新拿起听筒。"],
["那天晚上，气象站的电脑突然停止工作。","气象站的工作人员检查电脑电源。","她连接了一块备用电池。"],
["几天后，两家机构的员工在市政厅开会。","他们讨论更换旧设备的计划。","会议结束后留下了一份设备清单。"],
["与此同时，东边的村庄装上了新的紧急指示牌。","指示牌记录了联系方式和避难场所。"]],
'ja':[
["消防署の古い電話が夜明け前に鳴った。","その電話は受話器を置いても鳴り続けた。","技術者は電話の配線を調べた。"],
["一方、山の気象台では風が強くなっていた。","気象台の職員は風速計を確認した。","彼らは記録を本部に送った。"],
["翌日、技術者は電話の部品を交換した。","彼は配線を整え、受話器を取った。"],
["その夜、気象台のコンピューターが突然止まった。","気象台の職員は電源を確認した。","彼女は予備の電池を接続した。"],
["数日後、二つの施設の職員が町役場に集まった。","彼らは古い装置の交換について話し合った。","会議の後、設備の一覧が作られた。"],
["一方、東の村には新しい案内板が設置された。","案内板には連絡先と避難所が記されていた。"]]}
def run(cli,s,*o):return subprocess.check_output([cli,*o],input=s.encode()).decode()
def gen():
 for lang,p in STORIES.items():
  sep=' ' if lang in ('ko','en') else ''
  gold='\n\n'.join(sep.join(x) for x in p)
  flat=list(itertools.chain.from_iterable(p))
  yield lang,'normal',gold,gold
  for gap in ('\n','\n\n'):
   yield lang,'uniform',gap.join(flat),gold
  for n in (2,3,4):yield lang,'regroup'+str(n),'\n\n'.join(sep.join(flat[i:i+n]) for i in range(0,len(flat),n)),gold
  for seed in range(5):
   r=random.Random(seed)
   s='\n\n'.join(r.choice(['\n','\n\n',sep]).join(x) for x in p)
   yield lang,'mixed'+str(seed),s,gold
  title,x,y,v=L[lang]
  badtitle='{{\n       '+title+'\n}}';goodtitle='{{'+title+'}}'
  baddialog='[[ '+x+' !  '+y+'\n……]]';gooddialog='[['+x+'! '+y+'……]]'
  # The inner leading space in the bracket is deliberately retained, not
  # a paragraph indent. Semantic tests use boundary error, not arbitrary glyph conversion.
  gooddialog='[[ '+x+'! '+y+'……]]'
  for gap in ('\n','\n\n'):
   s=badtitle+'\n\n'+gap.join(flat[:8])+'\n\n'+baddialog+'\n\n'+gap.join(flat[8:])+'\n\n***\n\n'+v
   g=goodtitle+'\n\n'+'\n\n'.join(sep.join(x) for x in p[:3])+'\n\n'+gooddialog+'\n\n'+'\n\n'.join(sep.join(x) for x in p[3:])+'\n\n***\n\n'+v
   assert key(s)==key(g)
   yield lang,'combined',s,g
def main():
 new,old,tidy,oldtidy,dest=sys.argv[1:6]
 rows=[]
 for lang,case,s,g in gen():
  for mode in ('full','smart'):
   a=run(old,s,mode);b=run(new,s,mode)
   assert key(s)==key(b) and run(new,b,mode)==b
   rows.append(dict(lang=lang,case=case,mode=mode,old_error=len(edges(a)^edges(g)),new_error=len(edges(b)^edges(g)),old_exact=a==g,new_exact=b==g))
  # Ordinary -> restore -> restore, and restore -> ordinary. Compare ordinary
  # engine output to TEST4 except where preserve-wrapper change is intended.
  for opt in ((),('--preserve',),('--split0',),('--join1',),('--parasep1',),('--quote3',)):
   a=run(tidy,s,'--mapcheck',*opt);a0=run(oldtidy,s,'--mapcheck',*opt)
   if opt!=('--preserve',):assert a==a0,(lang,case,opt)
   for mode in ('full','smart'):
    b=run(new,a,mode);prior=run(old,a,mode);assert key(b)==key(a) and run(new,b,mode)==b
    r=run(new,s,mode);c=run(tidy,r,'--mapcheck',*opt)
    rows.append(dict(lang=lang,case=case,mode=mode,options=list(opt),cross=True,ordinary_error=len(edges(a)^edges(g)),old_error=len(edges(prior)^edges(g)),new_error=len(edges(b)^edges(g)),reverse_changes=c!=r,old_exact=prior==g,new_exact=b==g))
 pathlib.Path(dest).write_text(json.dumps(rows,indent=2))
 for k in [False,True]:
  z=[r for r in rows if bool(r.get('cross'))==k]
  print('cross' if k else 'direct',len(z),'old exact',sum(r['old_exact'] for r in z),'new exact',sum(r['new_exact'] for r in z),'boundary errors',sum(r['old_error'] for r in z),sum(r['new_error'] for r in z))
    for k in [False,True]:
        z=[r for r in rows if bool(r.get('cross'))==k]
        assert sum(r['new_error'] for r in z)<=sum(r['old_error'] for r in z)
if __name__=='__main__':main()
