"""Generated test corpus; no source-specific repair cases or private input.
Usage: python recovery_diverse_sim.py NORMAL_CLI TEST3_CLI TEST4_CLI OUTPUT_DIR
"""
import collections, json, random, re, subprocess, sys, time
from pathlib import Path
rng=random.Random(82738)
normal,before,after,out=sys.argv[1:]
out=Path(out);out.mkdir(parents=True,exist_ok=True)
# New, independent fictional prose and structured writing.
P=[
"제7장 사라진 열쇠",
"새벽에 창문을 열자 차가운 바람이 밀려왔다.\n미나는 작은 가방에서 손전등을 꺼냈다.\n창고 입구에는 진흙으로 덮인 여행용 가방이 놓여 있었다.\n그녀는 젖은 손잡이를 천천히 들어 올렸다.",
"한편 경비원은 오래된 기록 보관실을 둘러보았다.\n벽에는 낯선 이름이 적힌 노란 종이가 붙어 있었다.\n그는 서랍 속에 남겨진 배터리와 열쇠를 확인했다.\n책상 위의 무전기는 간헐적으로 잡음을 냈다.",
"“어젯밤에 누군가 다녀갔어요. 아직 문을 잠그지는 않았으니 함께 확인해 봐요.”\n미나는 대답 대신 조용히 고개를 끄덕였다.",
"다음 날 시장 근처에는 새로 문을 연 빵집이 있었다.\n주인은 따뜻한 차를 잔에 따랐다.\n유리창에는 하얀 김이 서서히 서렸다.\n아이는 바닥에 떨어진 동전을 주웠다.",
"그날 밤 모두가 작은 거실에 모였다.\n그들은 지도를 펼쳐 산길과 강변의 위치를 살펴보았다.\n어떤 표시도 쉽게 지워지지 않았다.\n바람이 멎자 창밖이 조용해졌다.",
"이것이 기록의 마지막 부분이었다.\n그녀는 오래된 수첩을 닫고 다음 날을 기다렸다."
]
G="\n\n".join(P)+"\n"
H=[ '문서: 북쪽 관측소 장비 운영 안내',
'○ 관측 작업의 순서.',
'자료 담당자: 전날 저녁에 남겨 둔 기록의 날짜를 확인하고 무선 통신기의 상태를 점검한다.\n장비에 이상이 있을 때에는 별도의 기록을 남겨 담당자에게 알린다.',
'기계 담당자: 전압이 불안정해지면 보조배터리를 연결한 뒤 전원을 켜고, 화면에 나타나는 수치를 기준표와 대조한다.\n온도가 높아졌을 때는 장비의 사용을 중단한다.',
'○ 문서 보관 및 안전 절차.',
'기록 보관: 완료된 문서는 날짜와 기록자의 이름을 확인하여 별도의 상자에 넣는다.\n기록된 내용은 변경하지 않고 잘못된 부분은 붉은색 표시로 구별한다.',
'운영 책임자: 정기적인 점검에 앞서 비상용 발전기와 예비 부품의 위치를 확인한다.\n작업을 완료한 뒤에는 전원 장치의 연결 여부를 다시 점검한다.',
'-------------------------------',
'※ 추가 기록은 다음 날 담당자가 다시 확인할 수 있도록 따로 보관한다.',
'보관 목록: 기록지 세 장, 빈 봉투 두 개, 손전등 하나와 오래된 열쇠 한 개.\n정리된 물건은 창고 오른편 선반에 차례대로 올려 둔다.'
]
HG='\n\n'.join(H)+'\n'
def flat(p):return p.replace('\n',' ')
def wrap(t,w,sep='\n',lead=''):
 return sep.join(lead+t[i:i+w] for i in range(0,len(t),w))
def varying(t,lo,hi,sep='\n',lead=''):
 i=0;rows=[]
 while i<len(t):
  j=i+rng.randint(lo,hi);rows.append(lead+t[i:j]);i=j
 return sep.join(rows)
def wrapdoc(parts,fn):return '\n\n'.join([parts[0]]+[fn(flat(p)) for p in parts[1:]])+'\n'
def hang(p,width):
 t=flat(p);head=t.find(':')
 if head<0:return wrap(t,width,lead=' ')
 # wrap at a display margin; indent continuation to first description
 indent=' '*(head+3);first=t[:width];rest=t[width:];rows=[' '+first]
 while rest:
  n=max(12,width-len(indent));rows.append(indent+rest[:n]);rest=rest[n:]
 return '\n'.join(rows)
C=[]
def add(name,g,d):C.append((name,g,d))
add('01_legacy_hanging_indent',HG,'\n\n'.join(hang(p,38) for p in H)+'\n')
add('02_explanation_variable_indent',HG,'\n\n'.join(varying(flat(p),17,41,lead=' ') for p in H)+'\n')
add('03_explanation_blank_wrap',HG,'\n\n'.join(wrap(flat(p),39,'\n\n',' ') for p in H)+'\n')
add('04_uniform_single_space',G,'\n'.join(' '+l if l else '' for l in G.split('\n')))
add('05_fixed_legacy_one_space',G,wrapdoc(P,lambda t:wrap(t,26,lead=' ')))
add('06_fixed_legacy_two_spaces',G,wrapdoc(P,lambda t:wrap(t,31,lead='  ')))
add('07_irregular_cuts_preserved_paragraphs',G,wrapdoc(P,lambda t:varying(t,10,38)))
add('08_irregular_double_blank_fragment',G,wrapdoc(P,lambda t:varying(t,11,26,'\n\n',' ')))
add('09_mixed_gaps_and_padding',G,wrapdoc(P,lambda t:varying(t,13,31,rng.choice(['\n','\n\n','\n\n\n']),rng.choice(['',' ','  ']))))
add('10_all_paragraphs_lost',G,P[0]+'\n\n'+' '.join(flat(p) for p in P[1:])+'\n')
add('11_every_sentence_blank',G,G.replace('\n','\n\n'))
add('12_only_single_newlines',G,G.replace('\n\n','\n'))
d=G.replace('손전등을','손전\n 등\n을').replace('여행용 가방','여행용\n\n 가방').replace('기록 보관실','기록 보\n관실').replace('배터리와','배\n터리와').replace('간헐적으로','간헐적\n\n으로')
add('13_word_fragments_mixed',G,d)
d=G.replace('다녀갔어요. 아직','다녀갔어\n요. 아직').replace('함께 확인해','함께\n\n 확인해').replace('끄덕였다.','끄덕였\n다.')
add('14_broken_dialogue',G,d)
g='제3장 기록\n\n그는 3.14라는 숫자를 적었다.\n그녀는 조용히 고개를 끄덕였다.\n\n“저는 이미 출발했어요.”\n그는 천천히 돌아섰다.\n\n[상태창]\n이름: 민서\n체력: 40\n\n***\n\n그녀는 조\u200b용히 메시지를 읽었다.\n기호 👩‍💻를 확인했다.\n'
d=g.replace('숫자를','숫자\n를').replace('끄덕였다.','끄덕였\n다.').replace('출발했어요.','출발했\n어요.').replace('상태창','상태\n창').replace('메시지를','메시지\n를')
add('15_brackets_invisible_emoji',g,d)
g='제8장 다음 장소\n\n'+P[1]+'\n'*101+P[2]+'\n\n'+P[3]+'\n'
d=g.replace('여행용 가방','여행용\n 가방').replace('무전기는','무전\n기는')
add('16_deliberate_100_blank_scene',g,d)
g='봄바람이 집 안으로 불어왔다.\n\n오래된 지도는 여전히 책상 위에 있었다.\n'
d='\n'.join(g.replace('\n',''))+'\n'
add('17_character_rows',g,d)
g='Dr. Lee wrote 3.14 in his notebook.\nHe waited by the station.\n\n彼女は庭を歩いていた。\n窓には朝の光が差していた。\n\n他站在窗前，望着遠處的山巒。\n街上的行人逐漸散去了。\n'
d=g.replace('notebook','note\nbook').replace('station','sta\ntion').replace('歩いて','歩い\nて').replace('遠處的山巒','遠處的\n山巒')
add('18_multilingual',g,d)
g='제1장 기록\n\n1. 첫 번째 항목\n2. 두 번째 항목\n\n이름 | 시간 | 값\n민지 | 12:00 | 30\n준호 | 09:00 | 25\n\n사람들은 기록을 읽은 후 출발했다.\n그녀는 뒤돌아보았다.\n'
d=g.replace('출발했다.','출발했\n다.').replace('뒤돌아보았다.','뒤돌아\n보았다.')
add('19_intentional_table_list',g,d)
g='제9장 새로운 날\n\n'+P[1]+'\n\n'+P[2]+'\n\n'+P[4]+'\n'
d=g.replace('\n\n','\n\n').replace('들어 올렸다.','들어 올렸다. ')
# repeated long document and blocks that mix clean/damaged text
g='\n\n'.join('제'+str(k+20)+'장 먼 길\n\n'+'\n\n'.join(P[1:]) for k in range(12))+'\n'
d=g.replace('손전등을','손전\n 등을').replace('배터리와','배터\n리와').replace('노란 종이','노란\n\n 종이')
add('20_long_mixed_document',g,d)
# format-based independent random holdouts
for k in range(8):
 parts=(H if k%2 else P)
 g=HG if k%2 else G
 d='\n\n'.join(p if i%3==k%3 else varying(flat(p),rng.randint(8,16),rng.randint(24,43),rng.choice(['\n','\n\n']),rng.choice(['',' ','   '])) for i,p in enumerate(parts))+'\n'
 add(f'{21+k:02}_random_holdout',g,d)
def chars(s):return re.sub(r'[ \r\n\t]','',s)
def gaps(s):
 d={};p=0
 for x in re.finditer(r'[^ \r\n\t]+|[ \r\n\t]+',s):
  if x.group()[0] in ' \r\n\t':d[p]=x.group()
  else:p+=len(x.group())
 return d
def metric(g,s):
 a,b=gaps(g),gaps(s);pa={i for i,v in a.items() if v.count('\n')>=2};pb={i for i,v in b.items() if v.count('\n')>=2}
 return dict(gap_errors=sum(a.get(i,'')!=b.get(i,'') for i in a.keys()|b.keys()),para_match=len(pa&pb),para_gold=len(pa),para_out=len(pb),indent=sum(x.startswith((' ','\t')) for x in s.splitlines() if x.strip()))
def run(exe,opts,s):
 t=time.monotonic();p=subprocess.run([exe,*opts],input=s.encode(),capture_output=True,check=True,timeout=120)
 return p.stdout.decode(),time.monotonic()-t
results=[]
for name,g,d in C:
 assert chars(g)==chars(d),name
 folder=out/name;folder.mkdir(exist_ok=True)
 for tag,s in [('gold',g),('broken',d)]: (folder/(tag+'.txt')).write_text(s)
 n,nt=run(normal,[],d);(folder/'normal.txt').write_text(n)
 for mode in ('full','smart'):
  a,t=run(before,[mode],d);b,u=run(after,[mode],d)
  assert chars(a)==chars(d) and chars(b)==chars(d),(name,mode,'content')
  (folder/f'{mode}_test3.txt').write_text(a);(folder/f'{mode}_test4.txt').write_text(b)
  item=dict(name=name,mode=mode,test3=metric(g,a),test4=metric(g,b),normal=metric(g,n) if chars(g)==chars(n) else None,normal_match=(b==n),test3_seconds=round(t,4),test4_seconds=round(u,4))
  results.append(item);print(name,mode,item['test3']['gap_errors'],item['test4']['gap_errors'],'normal_match',b==n,flush=True)
(out/'results.json').write_text(json.dumps(results,ensure_ascii=False,indent=2))
