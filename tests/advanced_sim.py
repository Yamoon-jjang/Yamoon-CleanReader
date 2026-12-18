"""Independent new fictional stories. Fixed/word-wrap plus mixed damage.
Gold is manually paragraph-annotated; no reuse of TEST2 prose."""
import itertools,random,re,subprocess,json,sys,textwrap,pathlib
from multilingual_sim import key,edges
DATA={
'ko':[
["바닷바람에 낡은 등대의 창틀이 덜컹거렸다.","유리에는 밤새 소금기가 내려앉아 뿌옇게 변해 있었다.","윤서는 젖은 천으로 유리를 닦으며 멀리 떠 있는 배의 불빛을 세었다.","예상보다 한 척이 적었다."],
["지하 작업실의 발전기는 일주일 전부터 불규칙한 소리를 냈다.","정비 일지에는 원인을 찾지 못했다는 기록이 남아 있었다."],
["윤서는 계기판을 가만히 내려다보았다.","전압이 서서히 떨어지고 있었다.","그녀는 여분의 배터리를 꺼내 연결했다."],
["그런데 무전기에서 웅웅거리는 잡음이 들려왔다.","윤서는 볼륨을 낮추고 안테나의 각도를 바꾸었다.","잡음 사이로 알아들을 수 없는 말이 섞여 흘러나왔다."],
["기상 관측소에는 전날 밤 도착한 자료가 쌓여 있었다.","자료에는 바람의 방향이 갑자기 바뀐 시간이 표시되어 있었다.","관측원은 그 시간을 지도 위에 옮겨 적었다."],
["서쪽 창고의 문은 반쯤 열린 상태였다."],
["창고 안쪽에는 오래된 밧줄과 기름통이 놓여 있었다.","밧줄의 한쪽 끝은 아직 젖어 있었다.","그 흔적은 사다리 밑에서 끊어졌다."],
["오후가 되자 바다의 색이 조금씩 달라졌다.","회색이었던 파도가 푸른빛을 되찾았다."],
["등대에 돌아온 윤서는 따뜻한 국물을 한 모금 마셨다.","찬바람을 맞은 손이 조금씩 풀렸다.","그녀는 책상에 남겨 둔 기록을 다시 펼쳤다.","기록에는 여전히 설명할 수 없는 빈칸이 있었다."],
["이튿날 구조대가 작은 선착장에 도착했다.","구조대원들은 바닥에 장비를 내려놓고 상황을 물었다."],
["등대지기와 구조대원은 해안선을 따라 걸으며 밤새 남은 흔적을 조사했다.","조수의 높이가 낮아지자 바위 사이에서 작은 금속 조각이 드러났다.","그 조각에는 선박의 번호가 희미하게 새겨져 있었다."],
["모든 기록을 정리한 뒤 윤서는 마지막 페이지에 날짜를 적었다.","그날의 보고서는 평소보다 두 장이나 길었다."]],
'en':[
["The museum's conservator unlocked the narrow workshop shortly before opening time.","A glass case occupied the center of the room, surrounded by carefully labeled tools.","Miriam lifted the protective cloth and examined the wooden compass beneath it."],
["Fine cracks had appeared along the compass lid during the winter.","The wood had absorbed moisture from a faulty storage cabinet.","A technician recorded the measurements before touching the damaged surface.","The microphone picked up every movement."],
["Outside the workshop, a school group gathered beside the staircase.","Their guide handed out illustrated maps and explained the route in a quiet voice."],
["Miriam adjusted the lamp until the painted letters became visible.","She photographed the unfamiliar markings from several angles.","The photographs revealed an inscription that nobody had noticed."],
["The inscription matched a passage in the museum's oldest inventory."],
["In the adjoining office, Dr. Patel opened the bound inventory and turned its fragile pages.","The catalogue listed a donation from Mrs. Allen in 1897.","A penciled note mentioned a second compass that had never arrived."],
["The afternoon light fell across the courtyard.","A gardener collected fallen leaves from the stone paths."],
["Miriam returned to the workshop after lunch.","She compared the catalogue entry with the photographs again.","The initials on the compass appeared to belong to someone else."],
["A courier brought an unexpectedly heavy envelope from the university.","Inside the envelope were copies of letters written by a retired navigator.","The letters described a collection of instruments lost at sea.","One photograph showed a compass with a remarkably similar lid."],
["Miriam copied the photograph into her working notes.","She marked the differences between the two compass designs."],
["Later that evening, the museum director stopped by the workshop.","The director listened to Miriam's explanation without interrupting.","He asked her to prepare a short report for the next meeting."],
["The workshop was silent when Miriam finally turned off the lamp.","She left the compass under its cloth and locked the door."]],
'zh':[
["初秋的山村还笼罩在薄雾之中。","石板路两旁的野草沾着露水，远处传来几声清脆的鸟鸣。","阿兰背着竹筐走向村口的药铺。"],
["药铺的木柜里整齐地摆着几十种药材。","掌柜正在核对账本，发现有几包药材的重量与记录不符。","他拿出旧秤，把可疑的药包重新称了一遍。","结果依然没有改变。"],
["村口的小桥上站着几个赶路的商人。","他们低声讨论着山路被雨水冲坏的消息。"],
["阿兰把竹筐放在柜台边，又从口袋里取出一张写满字的纸。","纸上记录了昨天采药的地点和时间。","掌柜仔细查看那张纸，忽然想起了什么。"],
["后院的水井旁放着一只裂开的陶罐。"],
["陶罐里残留着些许细沙。","细沙中有几片颜色异常的叶子。","阿兰用布包起叶片，打算带去请老先生辨认。"],
["午后的集市渐渐热闹起来。","几个年轻人推着载满蔬菜的木车穿过人群。"],
["老先生的书房里堆着各种草药图谱。","他把叶片放在窗边的桌子上，拿出放大镜反复观察。","图谱里的描述与这些叶片并不完全相同。","他决定第二天亲自去山里看看。"],
["黄昏时分，山间响起了悠长的钟声。","村民陆续收拾门前的摊位。"],
["阿兰回到药铺，把老先生的话转告掌柜。","掌柜听完之后沉默了许久。","他从柜子最深处取出了一本年代久远的手记。"],
["手记里提到一处早已废弃的采药小径。","那条小径的入口隐藏在瀑布旁边。","阿兰在纸上画出了可能的路线，准备明早出发。"],
["夜色越来越浓，药铺的灯火终于熄灭。","街上只剩下风吹过树叶的声音。"]],
'ja':[
["雨上がりの港には潮の匂いが漂っていた。","作業員たちは濡れた桟橋に新しい板を運び、古い板と交換していた。","真理は倉庫の前で修理の進み具合を確認した。"],
["倉庫の奥には祖父が使っていた工具箱が残っていた。","工具箱の底には小さな真鍮の定規が入っていた。","彼女は定規についた汚れを柔らかい布で拭き取った。","目盛りはまだはっきりと読めた。"],
["港の事務所では若い職員が電話を受けていた。","通行止めになった道路について、町役場から連絡が入ったらしい。"],
["真理は事務所の壁に掛かった古い地図に目を向けた。","地図には現在使われていない道が何本も記されていた。","その道の一つが倉庫の裏まで伸びていた。"],
["倉庫の裏口には雑草が茂っていた。"],
["雑草をかき分けると、錆びついた金属の札が見つかった。","札には以前の所有者の名前が刻まれていた。","真理は写真を撮り、事務所の職員に見せた。"],
["昼過ぎになると、海の向こうから白い船が近づいてきた。","船の甲板には荷物が山積みになっていた。"],
["職員は到着した荷物の数を確認した。","伝票に記載された番号を読み上げると、作業員が一つずつ荷物を運んだ。","伝票には見覚えのない会社の名前があった。","職員はその会社に問い合わせることにした。"],
["その夜、真理は祖父の日記を広げた。","日記には港の開発が始まった頃の出来事が細かく書かれていた。"],
["古い写真の中に、倉庫の裏で撮影された一枚があった。","写真には先ほど見つけた札と同じ名前が写っていた。","彼女は写真の撮影日を記録した。"],
["翌朝、町役場から連絡が届いた。","担当者は地図について詳しい資料を用意してくれた。","真理は資料を受け取るために町の中心部へ向かった。"],
["港の風は前日よりもずっと穏やかだった。","作業員たちは修理を終えた桟橋をゆっくりと渡った。"]]}
DIALOG={
'ko':['"지금 3.14라는 숫자가 표시된 거야?" 윤서가 물었다.','"아니, 3.14159야. 아직 안정되지 않았네."','그녀는 계기를 두 번 확인했다. "잠깐, 다시 보자."','“그건 ‘확인 완료’라는 뜻이야.” 구조대원이 말했다.','***','정적.','한 걸음.','또 한 걸음.','아무 소리도 들리지 않았다.','…','[상태창]','체력: 99/100','주소: https://example.org/report.v2','가격: ₩7,500'],
'en':['"Is 007’s notebook here?" Miriam asked.','"No. Dr. Patel took it at 4 p.m.," he replied.','Miriam checked James\' notes. "Don’t touch that 3.14 mm pin."','“She called it ‘a working copy,’” he said.','***','Silence.','One step.','Another step.','Not a sound.','…','[Status]','HP: 99/100','URL: https://example.org/report.v2','Price: $7.50'],
'zh':['“这个数值是3.14吗？”阿兰轻声问道。','“不，这是3.14159。还需要再检查一次。”','掌柜点了点头。“你先把纸拿过来。”','“他说过‘确认完成’。”老先生回答。','***','静。','一步。','又一步。','没有声音。','……','【状态】','生命：99/100','网址：https://example.org/report.v2','价格：￥7.50'],
'ja':['「この数字は3.14なの？」真理が尋ねた。','「いや、3.14159だ。もう一度確認しよう。」','職員は頷いた。「伝票を持ってきてくれ。」','「彼は『確認済み』と言っていた。」','***','静寂。','一歩。','また一歩。','何の音もしない。','……','【状態】','HP：99/100','URL：https://example.org/report.v2','価格：￥7.50']}
def generate():
 for lang,p in DATA.items():
  sp=' ' if lang in ['ko','en'] else ''
  gold='\n\n'.join(sp.join(t) for t in p);flat=list(itertools.chain.from_iterable(p))
  yield lang,'normal',gold,gold
  for sep in ['\n','\n\n']:
   yield lang,'uniform'+str(len(sep)),sep.join(flat),gold
  for width in (17,27,41,64):
   for crlf in (False,True):
    if crlf and width!=27:continue
    s='\n\n'.join('\n'.join(q[i:i+width] for i in range(0,len(q),width)) for q in [sp.join(t) for t in p])
    yield lang,'cut_'+str(width)+('_crlf' if crlf else ''),s.replace('\n','\r\n') if crlf else s,gold.replace('\n','\r\n') if crlf else gold
  if sp:
   for width in (28,47,72):
    s='\n\n'.join('\n'.join(textwrap.wrap(sp.join(t),width=width,break_long_words=False,break_on_hyphens=False)) for t in p)
    yield lang,'wordwrap_'+str(width),s,gold
  yield lang,'flatten',sp.join(flat),gold
  rng=random.Random(312)
  for k in range(10):
   group=[];i=0
   while i<len(flat):
    n=rng.randrange(1,6);group.append(sp.join(flat[i:i+n]));i+=n
   yield lang,'regroup_'+str(k),rng.choice(['\n','\n\n']).join(group),gold
  for k in range(12):
   chunks=[]
   for t in p:
    if rng.random()<0.45: chunks.append(sp.join(t))
    else:chunks.append(rng.choice(['\n','\n\n','\n \n']).join(t))
   yield lang,'mixed_'+str(k),'\n\n'.join(chunks),gold
  d='\n\n'.join(DIALOG[lang])
  yield lang,'dialog_protected',d,d
  yield lang,'dialog_mixed',gold+'\n\n\n'+d+'\n\n\n'+'\n\n'.join(flat),gold+'\n\n\n'+d+'\n\n\n'+gold
  yield lang,'normal_dialog',gold+'\n\n\n'+d,gold+'\n\n\n'+d
  yield lang,'rhythm','\n'.join(DIALOG[lang][5:10]),'\n'.join(DIALOG[lang][5:10])
  # local wrapped region surrounded by untouched paragraphs
  wrap=lambda t: '\n'.join(t[i:i+27] for i in range(0,len(t),27))
  yield lang,'mixed_fixed','\n\n'.join(wrap(sp.join(t)) if 3<=i<9 else sp.join(t) for i,t in enumerate(p)),gold
  # fullwidth space and no-break space, URL, punctuation, mixed language, apostrophes.
  spec=d+'\n\n※ 🧭\u00a0x\u200bY\u200dZ　ＡＢＣ'
  yield lang,'unicode',spec,spec
def run(cli,s,mode):
 return subprocess.run([cli,mode],input=s.encode(),stdout=subprocess.PIPE,check=True).stdout.decode()
def main():
 rows=[]
 for l,n,s,g in generate():
  assert key(s)==key(g),(l,n)
  for mode in ('full','smart'):
   out=run(sys.argv[1],s,mode);a,b=edges(out),edges(g);o=edges(s)
   rows.append(dict(lang=l,case=n,mode=mode,exact=out==g,stable=run(sys.argv[1],out,mode)==out,integrity=key(out)==key(s),extra=len(a-b),missing=len(b-a),input_error=len(o-b)+len(b-o),space_exact=re.sub(r'[\r\n]+',' ',out).split()==re.sub(r'[\r\n]+',' ',g).split() if l in ('ko','en') else None))
 pathlib.Path(sys.argv[2]).write_text(json.dumps(rows,ensure_ascii=False,indent=2))
 for l in DATA:
  for m in ['full','smart']:
   r=[x for x in rows if x['lang']==l and x['mode']==m]
   fixed=[x for x in r if x['case'].startswith(('cut_','wordwrap','mixed_fixed'))]
   print(l,m,len(r),'errors',sum(x['extra']+x['missing'] for x in r),'exact',sum(x['exact'] for x in r),'fixed exact',sum(x['exact'] for x in fixed),'/',len(fixed),'stable',sum(x['stable'] for x in r))
if __name__=='__main__':main()
