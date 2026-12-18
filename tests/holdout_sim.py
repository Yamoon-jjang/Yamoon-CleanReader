"""Additional independent prose, dialogue and poetry/list safeguards."""
import sys,json,pathlib,subprocess
from multilingual_sim import key,edges
D={
'ko':[
'나는 문을 밀어 열었다. “여기는 처음입니다.” 뒤따라온 안내인은 손전등을 건네주었다.',
'“계단이 미끄럽습니다. 손잡이를 잡으세요.” 안내인은 앞서 걸으며 천장의 흠집을 살폈다.',
'낮은 천장 아래로 길게 뻗은 복도가 보였다. 나는 호주머니에 있던 수첩을 꺼내 출입구의 위치를 적었다.',
'“지난번에는 여기까지 물이 차올랐어요.” 안내인은 벽에 남은 자국을 가리켰다. 자국은 내 허리 높이까지 이어져 있었다.',
'복도의 마지막 문에는 두꺼운 자물쇠가 걸려 있었다. 표면이 붉게 녹슬어 열쇠 구멍도 잘 보이지 않았다.',
'“열쇠를 찾았나요?” 내가 물었다. 그는 가방 안의 작은 상자를 꺼냈다. “이것이 맞을 겁니다.”',
'나는 문에 귀를 가까이 대었다. 문 너머에서는 물이 떨어지는 소리만 규칙적으로 들려왔다.',
'잠시 뒤 우리는 지상으로 돌아왔다. 바람이 차가웠다. 나는 기록을 마무리하고 돌아갈 준비를 했다.'],
'en':[
'I pushed the door open. “This is my first visit,” I admitted. The guide handed me a flashlight from her backpack.',
'“The steps can be slippery. Hold the railing,” she warned. She examined the marks left on the low ceiling.',
'A narrow passage extended beneath the stairs. I took out my notebook and recorded the distance from the entrance.',
'“The water rose this far last winter,” she explained, pointing at a dark streak on the wall. The streak reached my waist.',
'An iron padlock hung on the last door in the passage. Its surface was so badly corroded that I could barely see the keyhole.',
'“Didn’t you find James’ key?” I asked. She opened a little box taken from her bag. “It’s probably this one.”',
'I leaned close to the door. Only the sound of dripping water reached me from the other side.',
'We climbed back to the surface and felt the cold wind. I completed my notes and prepared to leave.'],
'zh':[
'我推开沉重的木门。“这是我第一次来这里。”向导从背包里拿出手电筒递给我。',
'“楼梯有些滑，请抓紧扶手。”她提醒我，然后抬头检查了天花板上的痕迹。',
'楼梯下面是一条狭长的走廊。我从口袋里取出笔记本，记下入口的位置和大致距离。',
'“去年冬天的水涨到这里。”她指着墙上的一道深色痕迹。那道痕迹差不多有我的腰那么高。',
'走廊尽头的铁门上挂着一把大锁。锁的表面已经严重生锈，几乎看不见钥匙孔。',
'“找到钥匙了吗？”我问道。她打开一个小盒子，取出一把弯曲的旧钥匙。“应该就是这个。”',
'我把耳朵贴近铁门，仔细听了片刻。门的另一边只有水滴落下的声音。',
'我们回到了地面，寒冷的风迎面吹来。我整理好了笔记，准备离开这里。'],
'ja':[
'私は重たい扉を押し開けた。「ここに来るのは初めてです」と言うと、案内人が懐中電灯を手渡してくれた。',
'「階段は滑りやすいので、手すりにつかまってください。」彼女は天井に残った傷を確認した。',
'階段の下には細長い通路が伸びていた。私はノートを取り出し、入口からの距離を書き留めた。',
'「去年の冬にはここまで水が来ました。」彼女は壁に残る黒い跡を指した。その跡は私の腰の高さにあった。',
'通路の突き当たりには鉄の南京錠が掛かっていた。表面が錆びて、鍵穴すらよく見えなかった。',
'「鍵は見つかりましたか？」私が尋ねると、彼女は鞄から小さな箱を取り出した。「おそらくこれです。」',
'私は扉に耳を近づけて、しばらく耳を澄ませた。向こう側からは水滴の落ちる音だけが聞こえた。',
'私たちは地上へ戻った。冷たい風が吹いていた。私は記録をまとめ、帰り支度を始めた。']}
def gen():
 for l,p in D.items():
  g='\n\n'.join(p);yield l,'dialog_normal',g,g
  for w in (23,31,46):
   s='\n\n'.join('\n'.join(t[i:i+w] for i in range(0,len(t),w)) for t in p)
   yield l,'dialog_cut_'+str(w),s,g
  s='\n\n'.join('\n'.join(t[i:i+31] for i in range(0,len(t),31)) if 2<=j<7 else t for j,t in enumerate(p))
  yield l,'dialog_mixed_cut',s,g
  # deliberately aligned text, headings, quoted speakers, unbalanced quotation, punctuation and apostrophe.
  s='\n\n'.join(['[INDEX]','01. '+p[0],'02. '+p[1],'***','https://example.org/test.1','007’s / Dr. A. / 3.14','\t'+p[2],'\u3000'+p[3],'“'+p[4],p[5],p[6]])
  yield l,'protected_structure',s,s
  # quote blocks and short intentional narrative are not candidates merely because single-line.
  s='\n\n'.join([p[0],p[2],p[4],p[6],p[7]])
  yield l,'normal_short',s,s
 # cross-language scenes: explicit separators only, exact offsets
 q=[ '\n\n'.join(p) for p in D.values()]
 yield 'multi','scene_mixed','\n\n\n'.join(q),'\n\n\n'.join(q)
def run(cli,s,m):return subprocess.run([cli,m],input=s.encode(),stdout=subprocess.PIPE,check=True).stdout.decode()
def main():
 rows=[]
 for l,n,s,g in gen():
  for m in ['full','smart']:
   o=run(sys.argv[1],s,m);a,b=edges(o),edges(g)
   rows.append(dict(lang=l,case=n,mode=m,exact=o==g,integrity=key(o)==key(s),stable=run(sys.argv[1],o,m)==o,extra=len(a-b),missing=len(b-a)))
 pathlib.Path(sys.argv[2]).write_text(json.dumps(rows,ensure_ascii=False,indent=2))
 print('all',len(rows),'exact',sum(r['exact'] for r in rows),'stable',sum(r['stable'] for r in rows),'integrity',sum(r['integrity'] for r in rows))
 for l in D:
  a=[r for r in rows if r['lang']==l and 'cut' in r['case']]
  print(l,'quote wrap',sum(r['exact'] for r in a),'/',len(a))
 for r in rows:
  if 'cut' not in r['case'] and not r['exact']:print('protect failure',r)
if __name__=='__main__':main()
