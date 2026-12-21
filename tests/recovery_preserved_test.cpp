// Recovery-only integration: ordinary preserve candidate may contribute
// interior edits but cannot create, remove, or resize confirmed separators.
#include "../src/restore_adapter.h"
#include <cassert>
#include <iostream>
using namespace paragraph_restore;
int main(){
    const U fixed=U"그는 문을 열었다. 바람이 불었다.\n\n\n그녀는 오래된 지도를\n살펴보았다.";
    const U cand=U"그는 문을 열었다.\n바람이 불었다.\n그녀는 오래된 지도를 살펴보았다.";
    auto r=apply(fixed,recoveryPreservedEdits(fixed,cand),true);
    assert(r.text==U"그는 문을 열었다.\n바람이 불었다.\n\n\n그녀는 오래된 지도를 살펴보았다.");
    assert(invariant(fixed,r.text)&&std::is_sorted(r.map.begin(),r.map.end()));
    const U invented=U"그는 문을 열었다.\n\n바람이 불었다.\n\n\n그녀는 오래된 지도를 살펴보았다.";
    auto noNew=apply(fixed,recoveryPreservedEdits(fixed,invented),true);
    assert(noNew.text.find(U"열었다. 바람이")!=U::npos);
    U zw=U"그는 조\u200B용했다. 다시 걸었다.";
    assert(recoveryPreservedEdits(zw,U"그는 조용했다.\n다시 걸었다.").empty());
    U code=U"제1화 시작\n\n[상태]\n이름: 수진\n체력: 50\n\n그녀는 걸었다. 하늘은 맑았다.";
    U altered=U"제1화 시작\n\n[상태]\n이름:수진 체력:50\n\n그녀는 걸었다.\n하늘은 맑았다.";
    auto protectedRows=apply(code,recoveryPreservedEdits(code,altered),true);
    assert(protectedRows.text.find(U"이름: 수진\n체력: 50")!=U::npos);
    assert(protectedRows.text.find(U"걸었다.\n하늘")!=U::npos);
    const U raw=U"그는 오래된 지도를\n\n살펴보았다.\n\n그녀는 새 지도를 펼쳤다.";
    auto joined=recoveryReferenceJoins(raw,U"그는 오래된 지도를 살펴보았다. 그녀는 새 지도를 펼쳤다.");
    assert(joined.size()==1&&joined.front().replacement==U" ");
    auto base=apply(raw,{},true);
    auto result=apply(raw,joined,true);
    assert(result.text==U"그는 오래된 지도를 살펴보았다.\n\n그녀는 새 지도를 펼쳤다.");
    for(auto mode:{Mode::Full,Mode::Smart}){
        std::vector<int> map;
        auto o=RestoreDocument(raw,{},mode,nullptr,&map);
        assert(invariant(raw,o)&&map.size()==o.size()&&std::is_sorted(map.begin(),map.end()));
        assert(o==RestoreDocument(raw,{},mode,nullptr,nullptr));
        assert(RestoreDocument(raw,{},Mode::Off,nullptr,nullptr)==raw);
    }
    // Paragraph-border padding is not a paragraph boundary.
    const U pad=U"그는 조용히 걸었다.\n\n  그녀는 문을 열었다.";
    auto padOut=apply(pad,recoveryPreservedEdits(pad,U"그는 조용히 걸었다.\n\n그녀는 문을 열었다."),true);
    assert(padOut.text==U"그는 조용히 걸었다.\n\n그녀는 문을 열었다.");
    assert(recoveryParagraphAnchors(padOut.text)==recoveryParagraphAnchors(pad));
    // A reference that reintroduces a physical cut already solved by recovery
    // cannot replace a safe result, even when all paragraph anchors agree.
    U orig=U"그는 오래된 창\n문을 열었다.\n\n그녀는 웃었다.";
    U ok=U"그는 오래된 창문을 열었다.\n\n그녀는 웃었다.";
    assert(reintroducesPhysicalCut(orig,ok,orig));
    assert(!reintroducesPhysicalCut(orig,ok,ok));
    assert(preserveRepairedPhysicalCuts(orig,ok,orig)==ok);
    U retained;
    for(auto name:{U"철수",U"민서",U"준호",U"영희"}) {
        if(!retained.empty())retained+=U"\n\n";
        retained+=U" "+U(name)+U": 오래된 자료를 준비했다. 다음 기록을\n";
        retained+=U"       천천히 살펴보았다. 그리고 문을\n";
        retained+=U"       조심스럽게 닫았다.";
    }
    assert(originalRecoveryLayoutEvidence(retained));
    auto safe=apply(retained,{},true);Result adopted;
    assert(reuseOriginalPreserve(retained,safe,adopted));
    assert(adopted.text==ordinaryRecoveryReference(retained,nullptr));
    assert(recoveryParagraphAnchors(retained)==recoveryParagraphAnchors(adopted.text));
    assert(invariant(retained,adopted.text)&&std::is_sorted(adopted.map.begin(),adopted.map.end()));
    // Final policy: one blank between reconstructed paragraphs, never
    // invent paragraphs from ordinary sentence formatting.
    const U sentenceFixed=U"그는 문을 열었다. 바람이 불었다.\n\n\n그녀는 지도를\n살펴보았다.";
    const U sentenceCandidate=U"그는 문을 열었다.\n\n바람이 불었다.\n그녀는 지도를 살펴보았다.";
    auto sentenceResult=apply(sentenceFixed,recoverySentencePolicyEdits(sentenceFixed,sentenceCandidate),true);
    assert(sentenceResult.text==U"그는 문을 열었다.\n바람이 불었다.\n\n그녀는 지도를 살펴보았다.");
    assert(invariant(sentenceFixed,sentenceResult.text));
    const U plain=U"그는 문을 열었다. 바람이 불었다.\n\n그녀는 떠났다. 다시 돌아왔다.\n";
    auto ordinary=ordinarySentenceRecoveryReference(plain,nullptr);
    assert(ordinary==U"그는 문을 열었다.\n바람이 불었다.\n\n그녀는 떠났다.\n다시 돌아왔다.\n");
    for(auto mode:{Mode::Full,Mode::Smart})
        assert(RestoreDocument(plain,{},mode,nullptr,nullptr)==ordinary);
    std::cout<<"Recovery-only locks, source joins, structural protection, Unicode and mapping PASS\n";
}
