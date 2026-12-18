"""Isolated ordinary-engine regression. Run with new and TEST3 CLI paths."""
import itertools, subprocess, sys
def run(cli,s,*opts):
    return subprocess.check_output([cli,'--mapcheck',*opts],input=s.encode()).decode()
new,old=sys.argv[1:3]
pairs=[('[',']'),('{','}'),('(',')'),('［','］'),('｛','｝'),('（','）'),('【','】'),('〔','〕'),('〖','〗'),('〘','〙'),('〚','〛'),('〈','〉'),('《','》'),('＜','＞')]
count=0
for a,b in pairs:
    for depth in (1,2,3):
        a1,b1=a*depth,b*depth
        for mid in ('신작 1권','第1章','새로운 제목'):
            x=a1+'\n     '+mid+'\n'+b1
            assert run(new,x).strip()==a1+mid+b1,(x,run(new,x))
            count+=1
        for tail in ('…','…….','...','！','?'):
            x=a1+'아직 끝나지 않고\n'+tail+b1
            y=run(new,x)
            assert '\n'+tail not in y and ''.join(y.split())==''.join(x.split()),(x,y)
            count+=1
for a,b in [('[[{','}]]'),('【〔','〕】'),('{[',' ]}'.replace(' ',''))]:
    x=a+'\n       새 책 2권\n'+b
    assert run(new,x).strip()==a+'새 책 2권'+b
    count+=1
controls=['{\n    "foo": 1\n}','[\n   foo\n   bar\n]','[내용\n…}}','그는 떠났다.\n…….]','[내용\n\n…….]','***\n…\n***','{\n    x = 1;\n}','[\n    a, b\n]','[\n   item 1\n   item 2\n]','The price is $3.14. Dr. A. arrived. 007’s notes.','「これはテストです。」\n次の文です。','她说：“你好！”\n随后离开。']
for x in controls:
    assert run(new,x)==run(old,x),(x,run(new,x),run(old,x))
    count+=1
for x in ['[[\n     新作 1권\n]]','[아직 끝나지 않고\n…….]']:
    for op in ('--join1','--space1','--space2','--no-collapse'):
        assert run(new,x,op)==run(old,x,op),(x,op)
        count+=1
for opt in ('--blank1','--junk','--preserve'):
    for x,expected in [('[[\n     新作 1권\n]]','[[新作 1권]]'),('[아직 끝나지 않고\n…….]','[아직 끝나지 않고…….]')]:
        assert run(new,x,opt).strip()==expected,(opt,x,run(new,x,opt))
        count+=1
print(count,'wrapper and opt-out checks PASS')
