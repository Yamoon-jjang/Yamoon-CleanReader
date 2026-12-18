"""Synthetic original text: no copyrighted samples. Measures actual C++ CLI outputs."""
import argparse, itertools, random, re, subprocess, pathlib, json, collections, time
# Each sublist is one intended paragraph (sentence-level source annotations).
DATA={
'ko':[
["민수는 새벽에 역에 도착했다.","그는 역의 빈 의자에 앉았다.","역 안에는 오래된 시계가 걸려 있었다."],
["정원은 비에 젖어 있었다.","정원의 작은 연못에 물방울이 떨어졌다.","그곳에는 아무도 없었다."],
["한편 지연은 도서관에 도착했다.","그녀는 도서관의 복도를 걸었다.","도서관 창문에는 햇빛이 비쳤다."],
["다음 날 두 사람은 항구로 향했다.","항구에는 작은 배가 묶여 있었다.","그들은 항구의 상인에게 길을 물었다."],
["편지에는 낯선 주소가 적혀 있었다.","그 주소를 살펴보니 산 아래의 마을이었다.","그는 편지를 주머니에 넣었다."],
["그날 밤 마을에는 눈이 내렸다.","마을 사람들은 문을 일찍 닫았다.","그들은 따뜻한 차를 마셨다."],
["소년은 작은 상자를 열었다.","상자 안에는 오래된 열쇠가 있었다.","그 열쇠를 조심스럽게 꺼냈다."],
["며칠 뒤 지연은 다시 역으로 돌아왔다.","그녀는 역 앞에서 친구를 기다렸다.","친구와 함께 시장으로 걸었다."],
["시장은 아침부터 붐볐다.","시장 곳곳에서 과일을 팔았다.","그곳에서 두 사람은 사과를 샀다."],
["그 시각 산 위에는 구름이 모였다.","구름은 빠르게 남쪽으로 흘렀다.","그 때문에 하늘이 어두워졌다."]],
'en':[
["Mara arrived at the station before dawn.","She sat on a bench inside the station.","The station clock was ticking quietly."],
["The garden was wet from the rain.","Water dripped into the garden pond.","It was completely deserted."],
["Meanwhile, Leo reached the library.","He walked along the library corridor.","The library windows caught the sunlight."],
["The next day, they headed to the harbor.","Several boats were moored in the harbor.","They asked a harbor merchant for directions."],
["The letter contained an unfamiliar address.","That address belonged to a village below the mountain.","He folded the letter and put it away."],
["That night, snow fell over the village.","The village residents shut their doors early.","They drank hot tea."],
["A boy opened a little box.","Inside the box lay an old key.","He carefully lifted the key."],
["Days later, Mara returned to the station.","She waited for a friend outside the station.","They walked to the market together."],
["The market was busy from early morning.","Fruit sellers filled the market stalls.","They bought apples there."],
["At the same time, clouds gathered on the mountain.","The clouds moved south quickly.","The sky grew dark."]],
'zh':[
["清晨小林来到了车站。","她在车站的长椅上坐下。","车站墙上的时钟静静地走着。"],
["花园被雨水打湿了。","水滴落进花园里的池塘。","那里一个人也没有。"],
["与此同时小李来到了图书馆。","他慢慢走过图书馆的走廊。","阳光照进图书馆的窗户。"],
["第二天两人去了港口。","港口停着几艘小船。","他们向港口的商人问路。"],
["信上写着一个陌生的地址。","那个地址是山下的村庄。","他把信放进了口袋。"],
["那天晚上村庄下起了雪。","村庄的居民早早关上了门。","他们喝着热茶。"],
["少年打开了一个小盒子。","盒子里面放着一把旧钥匙。","他小心地拿起了钥匙。"],
["几天后小林回到了车站。","她在车站外等待朋友。","两人一起走向市场。"],
["市场一大早就很热闹。","市场各处都在卖水果。","他们在那里买了苹果。"],
["此时山顶聚集了乌云。","乌云迅速向南飘去。","天空逐渐暗了下来。"]],
'ja':[
["明け方に美咲は駅に着いた。","彼女は駅のベンチに腰を下ろした。","駅の時計が静かに時を刻んでいた。"],
["庭は雨で濡れていた。","庭の池に水滴が落ちていた。","そこには誰もいなかった。"],
["一方、健太は図書館に着いた。","彼は図書館の廊下を歩いた。","図書館の窓から日差しが入った。"],
["翌日、二人は港に向かった。","港には小さな船が何隻もあった。","彼らは港の商人に道を聞いた。"],
["手紙には知らない住所が書かれていた。","その住所は山の下の村だった。","彼は手紙をポケットに入れた。"],
["その夜、村に雪が降った。","村の人々は早く戸を閉めた。","彼らは温かいお茶を飲んだ。"],
["少年は小さな箱を開けた。","箱の中には古い鍵があった。","彼は鍵をそっと取り出した。"],
["数日後、美咲は駅に戻った。","彼女は駅の前で友人を待った。","二人で市場へ歩いていった。"],
["市場は朝からにぎわっていた。","市場には果物の店が並んでいた。","そこで二人はりんごを買った。"],
["その頃、山に雲が集まっていた。","雲は南へ速く流れた。","空が暗くなった。"]]}
SPECIAL={
'ko':['제12화 돌아온 사람','“그는 말했다. ‘정말?’”','"007’s 암호는 3.14였다."','[상태창]','이름: 민수','체력: 100/100','***','아무도 없었다.','정적.','탁!','한 걸음.','또 한 걸음.','…','※ 작가의 말','https://example.org/a.b?q=1','가격은 ₩3,000이었다.','그는 조\u200b용했다.'],
'en':['Chapter 12: The Return','“He said, ‘Really?’”','"007’s code was 3.14."',"Don't touch James' book.",'Dr. Lee met Mr. Fox at 4 p.m.','U.S.A. / e.g. / i.e.','[Status]','Name: Mara','HP: 100/100','***','Silence.','One step.','Another step.','…','https://example.org/a.b?q=1','Price: $3.50','Emoji: 🧭'],
'zh':['第十二章 归来','“他说：‘真的？’”','「好的。」','【状态栏】','姓名：小林','生命值：100/100','***','静。','一步。','又一步。','……','※ 作者的话','https://example.org/a.b?q=1','价格：￥3.14','《书名》'],
'ja':['第十二話 帰還','「彼は『本当？』と言った。」','“はい。”','【ステータス】','名前：美咲','HP：100/100','***','静寂。','一歩。','また一歩。','……','※ 作者の言葉','https://example.org/a.b?q=1','価格：￥3.14','（注）']}
def key(s):return re.sub(r'[ \t\r\n]','',s)
def edges(s):
    p=0; r=set()
    for x in re.split(r'(\r?\n(?:[ \t]*\r?\n)+)',s):
        if x and not x.strip() and x.count('\n')>=2:r.add(p)
        else:p+=len(key(x))
    return r
def cases(lang,p):
    sp=' ' if lang in ('ko','en') else ''
    normal='\n\n'.join(sp.join(x) for x in p)
    flat=list(itertools.chain.from_iterable(p))
    # A mix of normal, unmarked and damaged regions (no scene barrier in one case).
    yield 'normal',normal,normal
    yield 'single','\n'.join(flat),normal
    yield 'blank','\n\n'.join(flat),normal
    yield 'double_group','\n\n'.join(sp.join(flat[i:i+2]) for i in range(0,len(flat),2)),normal
    yield 'triple_group','\n'.join(sp.join(flat[i:i+3]) for i in range(0,len(flat),3)),normal
    yield 'random_group','\n\n'.join(sp.join(flat[i:i+n]) for i,n in [(0,1),(1,2),(3,4),(7,1),(8,3),(11,2),(13,5),(18,2),(20,3),(23,7)]),normal
    yield 'mixed', '\n\n'.join(sp.join(x) for x in p[:3])+'\n\n'+'\n\n'.join(flat[9:21])+'\n\n'+'\n\n'.join(sp.join(x) for x in p[7:]),normal
    yield 'short_damage', '\n\n'.join(sp.join(x) for x in p[:4])+'\n\n'+'\n\n'.join(flat[12:18])+'\n\n'+'\n\n'.join(sp.join(x) for x in p[6:]),normal
    yield 'all_one_line',sp.join(flat),normal
    for width in (19,34,53):
        def wrap(t):return '\n'.join(t[i:i+width] for i in range(0,len(t),width))
        yield f'fixed_{width}', '\n\n'.join(wrap(sp.join(x)) for x in p),normal
    import textwrap
    if sp:
        yield 'wordwrap','\n\n'.join('\n'.join(textwrap.wrap(sp.join(x),width=35,break_long_words=False,break_on_hyphens=False)) for x in p),normal
    yield 'irregular_gap',''.join(s+('\n' if i%3==0 else '\n\n' if i%3==1 else '\n \n') for i,s in enumerate(flat)).rstrip(),normal
    special='\n\n'.join(SPECIAL[lang])
    yield 'special',special,special
    yield 'mixed_special',normal+'\n\n\n'+special+'\n\n\n'+'\n\n'.join(flat),normal+'\n\n\n'+special+'\n\n\n'+normal
    yield 'crlf',normal.replace('\n','\r\n'),normal.replace('\n','\r\n')
    yield 'intentional_six','\n\n'.join(SPECIAL[lang][8:14]),'\n\n'.join(SPECIAL[lang][8:14])
    yield 'indented','\n\n'.join('　'+s for s in flat),'\n\n'.join('　'+s for s in flat)
    yield 'symbols','※\n\n★\n\n◆\n\n—\n\n※\n\n\tA\u00a0B\u200dC 🧭','※\n\n★\n\n◆\n\n—\n\n※\n\n\tA\u00a0B\u200dC 🧭'
def random_cases(lang,p):
    sp=' ' if lang in ('ko','en') else ''
    rng=random.Random(709)
    normal='\n\n'.join(sp.join(x) for x in p)
    # Random block lengths and separators, without crossing known structural blocks.
    for k in range(12):
        segments=[]
        for para in p:
            if rng.random()<.55:segments.append(sp.join(para))
            else:segments.append(rng.choice(['\n','\n\n','\n \n']).join(para))
        yield f'random_mixed_{k}', '\n\n'.join(segments),normal
    for k in range(8):
        flat=list(itertools.chain.from_iterable(p))
        groups=[]; i=0
        while i<len(flat):
            n=rng.randint(1,4);groups.append(sp.join(flat[i:i+n]));i+=n
        yield f'random_regroup_{k}',rng.choice(['\n','\n\n']).join(groups),normal
    # No-change reference: deliberately short normal paragraphs, two sentence
    # paragraphs (similar length), lineated notes, dialogue and numbers.
    small=[x[:2] for x in p]
    x='\n\n'.join(sp.join(x) for x in small)
    yield 'normal_two_sentence',x,x
    x='\n\n'.join(SPECIAL[lang][:8])
    yield 'quotes_numbers',x,x
    # Distinct scene blocks, multilingual insert, BOM/zero-width/surrogates.
    x=normal+'\n\n\n'+'\n\n'.join(SPECIAL[lang])+'\n\n\n'+normal
    yield 'normal_around_special',x,x
    x='\ufeff'+normal+'\n\n※ 🧭 \u200b漢字\u00a0A'
    yield 'unicode',x,x
    x='\n\n'.join(SPECIAL[lang][8:14])
    yield 'short_intentional_single',x.replace('\n\n','\n'),x.replace('\n\n','\n')
def run(cli,s,mode):return subprocess.run([cli,mode],input=s.encode(),stdout=subprocess.PIPE,check=True).stdout.decode()
def main():
    ap=argparse.ArgumentParser();ap.add_argument('cli');ap.add_argument('--output',required=True);a=ap.parse_args()
    results=[]
    for lang,p in DATA.items():
        for name,s,gold in itertools.chain(cases(lang,p),random_cases(lang,p)):
            assert key(s)==key(gold),(lang,name)
            for mode in ('full','smart'):
                out=run(a.cli,s,mode); again=run(a.cli,out,mode)
                x,y,z=edges(out),edges(gold),edges(s)
                results.append(dict(lang=lang,case=name,mode=mode,integrity=key(out)==key(s),stable=out==again,exact=out==gold,unchanged=out==s,correct=len(x&y),extra=len(x-y),missing=len(y-x),input_extra=len(z-y),input_missing=len(y-z),wordspace=key(out)==key(gold) and re.sub(r'[\r\n]+',' ',out).split()==re.sub(r'[\r\n]+',' ',gold).split() if lang in ('ko','en') else None))
    pathlib.Path(a.output).write_text(json.dumps(results,ensure_ascii=False,indent=2))
    for lang in DATA:
        for mode in ('full','smart'):
            v=[r for r in results if r['lang']==lang and r['mode']==mode]
            print(lang,mode,len(v),'integrity',sum(r['integrity'] for r in v),'stable',sum(r['stable'] for r in v),'exact',sum(r['exact'] for r in v),'errors',sum(r['extra']+r['missing'] for r in v),'input errors',sum(r['input_extra']+r['input_missing'] for r in v))
if __name__=='__main__':main()
