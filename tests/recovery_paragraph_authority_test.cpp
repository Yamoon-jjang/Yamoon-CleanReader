// Verify that confirmed paragraph decisions survive ordinary fallback and
// arrive unchanged at the final output, with original-coordinate mapping.
#include "../src/restore_adapter.h"
#include <cassert>
#include <iostream>
using namespace paragraph_restore;
static void verify(const U& raw,const Result& r){
    assert(!r.stats.rejected&&invariant(raw,r.text)&&r.map.size()==r.text.size());
    assert(std::is_sorted(r.map.begin(),r.map.end()));
    for(size_t i=0;i<r.text.size();++i)if(!ws(r.text[i]))
        assert(r.map[i]>=0&&size_t(r.map[i])<raw.size()&&raw[r.map[i]]==r.text[i]);
}
int main(){
    // Explicit, independently discovered transition must survive an ordinary
    // fallback that only emitted a space. The source is not line-based.
    U raw=U"항구의 불빛은 어두웠다. 다음 날 시장에는 사람들이 모였다.";
    size_t a=raw.find(U". ")+1;
    auto independent=apply(raw,{{a,a+1,U"\n\n"}},true);
    auto fallback=apply(raw,{},true);
    auto kept=preserveIndependentParagraphWitnesses(raw,independent,fallback);
    assert(kept.text==independent.text);verify(raw,kept);
    // Strong continuity confirmed by the independent path must keep a
    // sentence line, not revive a false blank from the ordinary fallback.
    U repeated=U"관측소의 온도계는 높은 수치를 기록했다.\n\n그녀는 온도계의 수치를 확인했다.";
    size_t d=repeated.find(U"\n");
    auto joined=apply(repeated,{{d,d+2,U"\n"}},true);
    auto noJoin=apply(repeated,{},true);
    auto keptJoin=preserveIndependentParagraphWitnesses(repeated,joined,noJoin);
    assert(keptJoin.text==joined.text);verify(repeated,keptJoin);

    // The old 350-codepoint/12-sentence flat-region gate excluded this
    // six-sentence source. Two explicit changes, not a fixed paragraph size.
    const U expected=U"기록원은 붉은 봉투를 발견했다.\n봉투 안에 낡은 사진이 들어 있었다.\n\n"
        U"한편 항구에서는 배가 출발을 기다렸다.\n항구의 배는 짐을 실은 뒤 불빛을 밝혔다.\n\n"
        U"다음 날 연구소에 담당자가 도착했다.\n담당자는 연구소의 잠긴 문을 열었다.\n";
    U flat;for(char32_t ch:expected){if(ch==U'\n'){if(!flat.empty()&&flat.back()!=U' ')flat+=U' ';}else flat+=ch;}
    flat.back()=U'\n';assert(flat.size()<350);
    for(auto mode:{Mode::Full,Mode::Smart}){
        std::vector<int> map;
        auto out=RestoreDocument(flat,{},mode,nullptr,&map);
        assert(out==expected&&out==RestoreDocument(flat,{},mode,nullptr,nullptr));
        Result r;r.text=out;r.map=map;verify(flat,r);
        assert(recoveryParagraphAnchors(out).size()==2);
        assert(RestoreDocument(expected,{},mode,nullptr,nullptr)==expected);
    }
    // Intact source group with a false added blank in a rendering proposal.
    U source;
    for(auto name:{U"관측소",U"연구소",U"보관소",U"정류소"}){
        if(!source.empty())source+=U"\n\n";
        source+=U(name)+U"의 창문에는 옅은 김이 서렸다.\n"
                  U"사람들은 유리창에 비친 불빛을 보았다.\n"
                  U"그들은 가방을 내려놓고 기다렸다.";
    }
    size_t gap=source.find(U'\n');
    auto wrong=apply(source,{{gap,gap+1,U"\n\n"}},true);
    for(auto mode:{Mode::Full,Mode::Smart}){
        ParagraphDecisionAudit audit;
        auto repaired=finalizeParagraphAuthority(source,wrong,mode,&audit);
        assert(repaired.text==source&&audit.removed==1&&audit.added==0);
        verify(source,repaired);
    }
    // Scene gaps are protected independently of newly inferred paragraphs.
    U scene=expected;auto pos=scene.find(U"\n\n");scene.insert(pos,8,U'\n');
    auto identity=apply(scene,{},true);
    assert(finalizeParagraphAuthority(scene,identity,Mode::Full).text==scene);
    assert(finalizeParagraphAuthority(source,wrong,Mode::Off).text==wrong.text);
    std::cout<<"Independent fallback witnesses, short collapsed paragraphs, exact boundary ledger and intact layout/scene guard PASS\n";
}
