// Adapter boundary: no UI state and no user-selected TidyOptions.
// 일정 폭으로 잘린 한국어 글만 예외: 복구 뒤에도 문장 중간 끊김이 많이 남으면 일반 엔진(늘 기본 옵션)의 결과와 견주어 더 나은 쪽을 씀.
#pragma once
#include "engine.h"
#include "paragraph_restore.h"
#include "restore_layout.h"
#include "restore_preserved_layout.h"
#include "restore_paragraph_authority.h"
#include "boundary_settlement.h"
#include <algorithm>
#include <vector>
namespace restore_fixed {
struct Rows {int rows=0,open=0,full=0,fullOpen=0,width=0,over=0,hangul=0;};
// 줄 폭은 화면 칸 수(옛 바이트 폭) 또는 글자 수(chars)로 잼
inline Rows measure(const std::u32string& s,bool chars=false){
    using namespace paragraph_restore;
    Rows r;std::vector<std::pair<int,bool>> v;
    for(size_t a=0;a<s.size();){
        size_t b=s.find(U'\n',a);if(b==U::npos)b=s.size();
        size_t x=a,y=b;while(x<y&&ws(s[x]))++x;while(y>x&&ws(s[y-1]))--y;
        if(x<y){
            V t(s.data()+x,y-x);int w=0;bool h=false;
            for(auto c:t){if(hg(c))h=true;w+=!chars&&(hg(c)||(c>=0x3000&&c<=0x9fff)||(c>=0xff01&&c<=0xff60))?2:1;}
            bool open=!closed(t)&&!heading(t);
            ++r.rows;r.open+=open;r.hangul+=h;v.push_back({w,open});
        }
        a=b+1;
    }
    int hist[161]={};for(auto&e:v)if(e.first<=160)++hist[e.first];
    for(int w=chars?10:16;w<=160;++w){int n=hist[w]+hist[w-1]+hist[w-2]+hist[w-3];if(n>r.full||(n==r.full&&n&&hist[w])){r.full=n;r.width=w;}}
    for(auto&e:v){if(e.first>r.width)++r.over;else if(e.first>=r.width-3)r.fullOpen+=e.second;}
    return r;
}
// 줄 폭이 한곳에 몰려 있고 그 줄들이 대부분 문장 중간에서 끊긴 글만 (목록·시·정상 문단은 해당 없음)
inline bool widthCut(const Rows& r){
    return r.rows>=10&&r.hangul*10>=r.rows*8&&r.full>=8&&r.full*100>=r.rows*45&&r.over*100<=r.rows*3&&r.fullOpen*100>=r.full*60;
}
// 전각 공백까지 공백으로 보고 글자가 모두 같은지 확인
inline bool sameText(const std::u32string& a,const std::u32string& b){
    auto sp=[](char32_t c){return paragraph_restore::ws(c)||c==0x3000||c==0xa0||c==0x2028||c==0x2029||c==0x85||c==0x0b||c==0x0c||(c>=0x2000&&c<=0x200a)||c==0x202f;};
    size_t i=0,j=0;for(;;){while(i<a.size()&&sp(a[i]))++i;while(j<b.size()&&sp(b[j]))++j;
        if(i==a.size()||j==b.size())return i==a.size()&&j==b.size();if(a[i++]!=b[j++])return false;}
}
// Mixed existing paragraph/sentence gaps, dispersed widths, and overwhelmingly
// closed prose indicate a real layout. Uniform gaps alone are ambiguous:
// those still go through the independent reconstruction engine.
inline bool establishedLayout(const std::u32string& s){
    using namespace paragraph_restore;
    auto rows=polishRows(s);if(rows.size()<40)return false;
    size_t complete=0,ko=0,pad=0,single=0,blank=0;int hist[201]={};
    for(size_t i=0;i<rows.size();++i){
        auto r=rows[i];V t(s.data()+r.x,r.y-r.x);
        complete+=closed(t)||V(U"\"”’」』").find(t.back())!=V::npos;
        pad+=r.a!=r.x||r.b!=r.y;bool korean=false;int w=0;
        for(auto c:t){korean|=hg(c);w+=hg(c)||han(c)||kana(c)?2:1;}
        ko+=korean;if(w<=200)++hist[w];
        if(i){int gap=nls(s,rows[i-1].y,r.x);single+=gap==1;blank+=gap>=2;}
    }
    int concentrated=0;for(int i=4;i<=200;++i)concentrated=std::max(concentrated,hist[i]+hist[i-1]+hist[i-2]+hist[i-3]+hist[i-4]);
    size_t n=rows.size();
    return complete*100>=n*90&&ko*100>=n*80&&pad*100<=n*5&&
        single*100>=n*10&&blank*100>=n*10&&size_t(concentrated)*100<n*30;
}
inline bool widthCut(const std::u32string& s){return widthCut(measure(s))||widthCut(measure(s,true));}
}
// 일반 정리와 같은 문법·사전 근거로 한 곳만 끊긴 문장도 이음
inline std::vector<paragraph_restore::Edit> RestoreClauseEdits(const std::u32string& s){
    std::vector<paragraph_restore::Edit> r;
    for(const auto& g:TidyClauseBreaks(s))r.push_back({g.a,g.b,g.space?U" ":U""});
    return r;
}
inline std::vector<paragraph_restore::Edit> RestoreEvidenceEdits(const std::vector<TidyJoin>& gaps){
    std::vector<paragraph_restore::Edit> r;r.reserve(gaps.size());
    for(const auto& g:gaps)r.push_back({g.a,g.b,g.space?U" ":U"",g.breakOnly});
    return r;
}
inline std::vector<paragraph_restore::Edit> RestoreAdditionalClauseEdits(const std::u32string& s){
    return RestoreEvidenceEdits(TidyAdditionalGaps(s));
}
inline const bool kRestoreClauseReady=(paragraph_restore::clauseFinder=&RestoreClauseEdits,
    paragraph_restore::additionalClauseFinder=&RestoreAdditionalClauseEdits,true);
inline paragraph_restore::Result RestoreUniformPadding(const std::u32string& part,
                                                      paragraph_restore::Result r,bool wantMap){
    using namespace paragraph_restore;
    const auto rows=polishRows(part);size_t one=0;
    for(auto row:rows)one+=row.x-row.a==1&&part[row.a]==U' ';
    if(rows.size()>=100&&one*100>=rows.size()*90){
        std::vector<Edit> padding;
        for(auto row:polishRows(r.text))if(row.x-row.a==1&&r.text[row.a]==U' '){
            V t(r.text.data()+row.x,row.y-row.x);
            size_t ko=0;for(auto c:t)ko+=hg(c);
            if(ko>=2&&t.find_first_of(U"\t|=\\") == V::npos)
                padding.push_back({row.a,row.x,U""});
        }
        if(!padding.empty()){
            auto st=r.stats;auto clean=remapRecoveryStage(apply(r.text,padding,wantMap),r,part,wantMap);
            if(!clean.stats.rejected){clean.stats=st;clean.stats.edits+=int(padding.size());r=std::move(clean);}
        }
    }
    return r;
}
// A section follows one reconstruction workflow. The caller only assembles
// independent files and reports offsets; it does not make paragraph decisions.
inline paragraph_restore::Result RestoreSectionOnce(const std::u32string& part,
                                                paragraph_restore::Mode mode,bool wantMap){
    using namespace paragraph_restore;
    const bool enabled=mode!=Mode::Off;
    const bool existing=enabled&&restore_fixed::establishedLayout(part);
    const bool legacy=enabled&&legacyFixedWidthDocument(part);
    auto evidence=enabled?TidyCollectBoundaryEvidence(part):TidyBoundaryEvidence{};
    // Legacy byte wrapping must be measured on untouched physical rows.
    // Its independent detector owns those boundaries, not shared pre-edits.
    auto physical=(existing||legacy)?std::vector<Edit>{}:RestoreEvidenceEdits(evidence.physical);
    auto candidates=RestoreEvidenceEdits(evidence.additional);
    // Preserve original coordinates through the reconstruction. A physical
    // edit is not rediscovered from a partially edited document, and the
    // selected fallback uses exactly the same evidence.
    const bool needMap=wantMap||!candidates.empty();
    Result pre;
    if(!physical.empty())pre=apply(part,physical,needMap);
    auto r=existing?apply(part,{},needMap):
        processEstablished(physical.empty()?part:pre.text,enabled?mode:Mode::Off,needMap);
    if(!physical.empty()){
        auto st=r.stats;
        r=remapRecoveryStage(std::move(r),pre,part,needMap);
        if(!r.stats.rejected){r.stats=st;r.stats.edits+=int(physical.size());r.stats.joined+=int(physical.size());}
    }
    r=applyAdditionalEdges(part,std::move(r),candidates);
    if(!wantMap)r.map.clear();
    if(enabled){
        if(legacy)r=formatLegacySpacing(std::move(r),wantMap);
        if(!physical.empty())r=RestoreUniformPadding(part,std::move(r),wantMap);
        if(!existing&&!legacy){
            const auto before=restore_fixed::measure(part);
            const bool mixed=TidyMixedBreaks(part)>=3;
            if(mixed||restore_fixed::widthCut(part)){
                const int left=restore_fixed::measure(r.text).open;
                if(mixed?left>=1:(left>=3&&left*5>=before.open)){
                    std::vector<int> m;TidyReport rep;
                    TidyOptions refOpt{};refOpt.shortProgressiveRepair=false;
                    // Keep the reference selection unchanged, but retain source coordinates
                    // for the exact additional edges if this reference replaces recovery.
                    U alt=TidyProcess(part,refOpt,&rep,(wantMap||!candidates.empty())?&m:nullptr);
                    const int altLeft=restore_fixed::measure(alt).open;
                    if((mixed?altLeft*4<=left*3:altLeft*2<=left)&&restore_fixed::sameText(part,alt)&&(!wantMap||m.size()==alt.size())){
                        Result candidate;
                        candidate.text=std::move(alt);candidate.map=std::move(m);
                        candidate.stats=r.stats;candidate.stats.joined=candidate.stats.edits=std::max(1,before.open-altLeft);
                        candidate.stats.rejected=false;
                        r=preserveIndependentParagraphWitnesses(part,r,std::move(candidate));
                        r=applyAdditionalEdges(part,std::move(r),candidates);
                        if(!wantMap)r.map.clear();
                    }
                }
            }
        }
        // All reconstruction paths converge here exactly once. Presentation
        // breaks are not fed into the independent reconstruction scorer.
        r=formatRecoveredSentences(std::move(r),wantMap);
    }
    return r;
}
inline paragraph_restore::Result RestoreSection(const std::u32string& part,
                                                paragraph_restore::Mode mode,bool wantMap){
    using namespace paragraph_restore;
    if(mode==Mode::Off||part.empty()||part.size()>=size_t(INT_MAX))
        return RestoreSectionOnce(part,mode,wantMap);
    auto first=RestoreSectionOnce(part,mode,true);
    if(!first.stats.rejected&&first.text!=part&&boundary_settlement::hasDocumentContext(first.text,ws)){
        first=boundary_settlement::settle(std::move(first),[&](const Result& prev,Result& next){
            next=RestoreSectionOnce(prev.text,mode,true);
            if(next.stats.rejected||!invariant(prev.text,next.text))return false;
            auto st=next.stats;
            next=remapRecoveryStage(std::move(next),prev,prev.text,true);
            if(next.stats.rejected)return false;
            next.stats=prev.stats;next.stats.edits+=st.edits;next.stats.joined+=st.joined;
            next.stats.unsupported|=st.unsupported;
            return true;
        });
    }
    // A retained paragraph layout needs ordinary cleanup, not a separate
    // reconstruction of its indentation and sentence breaks.
    Result preserved;
    if(reuseOriginalPreserve(part,first,preserved)){
        preserved=formatRecoverySentencePolicy(part,std::move(preserved),true);
        preserved=finalizeParagraphAuthority(part,std::move(preserved),mode);
        if(!wantMap)preserved.map.clear();
        return preserved;
    }
    // Resolve corroborated physical cuts before declaring the remaining gaps real.
    first=repairRemainingPhysicalRows(part,std::move(first));
    first=recoverCollapsedNarrative(part,std::move(first),mode);
    // Once paragraph reconstruction has converged, lock its gaps and use the
    // ordinary original-paragraph engine only for reversible interior edits.
    if(!first.stats.rejected){
        first=formatWithNormalPreserve(std::move(first),true);
        first=formatRecoverySentencePolicy(part,std::move(first),false);
        first=finalizeParagraphAuthority(part,std::move(first),mode);
    }
    if(!wantMap)first.map.clear();
    return first;
}
inline std::u32string RestoreDocument(const std::u32string& text, const std::vector<size_t>& bounds,
                                      paragraph_restore::Mode mode, TidyReport* report, std::vector<int>* map,
                                      paragraph_restore::Stats* stats=nullptr) {
    using namespace paragraph_restore;
    U out; if(map)map->clear(); Stats sum;
    auto append=[&](size_t a,size_t b,bool restore){
        const U part=text.substr(a,b-a);
        auto r=RestoreSection(part,restore?mode:Mode::Off,map!=nullptr);
        bool seen=false;int gap=0;for(auto c:r.text){if(c==U'\n'){++gap;continue;}if(ws(c))continue;if(!seen||gap)++sum.paragraphs;seen=true;gap=0;}
        out+=r.text;
        if(map)for(int i:r.map)map->push_back(i+int(a));
        sum.edits+=r.stats.edits;sum.joined+=r.stats.joined;
        sum.unsupported|=r.stats.unsupported;sum.rejected|=r.stats.rejected;
    };
    // Merged files never share a recovery context. Retain their original delimiters.
    bool valid=bounds.size()>1&&bounds.front()==0;
    for(size_t i=1;i<bounds.size()&&valid;++i)
        valid=bounds[i]>=bounds[i-1]+3&&bounds[i]<=text.size()&&text.compare(bounds[i]-3,3,U"\n\n\n")==0;
    if(valid){
        for(size_t i=0;i<bounds.size();++i){
            size_t b=i+1<bounds.size()?bounds[i+1]-3:text.size();
            append(bounds[i],b,true);
            if(i+1<bounds.size())append(b,b+3,false);
        }
    }else if(bounds.size()>1){
        append(0,text.size(),false);sum.rejected=true;
    }else append(0,text.size(),true);
    sum.lines=text.empty()?0:int(std::count(text.begin(),text.end(),U'\n')+1);
    if(report){*report=TidyReport{};report->inLines=sum.lines;report->outParas=sum.paragraphs;int nonempty=0;bool content=false;for(auto c:text){if(c==U'\n'){if(content)++nonempty;content=false;}else if(!ws(c))content=true;}if(content)++nonempty;report->textLines=nonempty;report->joined=sum.joined>0;}
    if(stats)*stats=sum;
    return out;
}

