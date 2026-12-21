// Recovery only. Sentence rendering and physical joins are finished before
// the final paragraph decision. Work exclusively on verified sentence gaps;
// never change a letter, intra-line space, quotation, or scene delimiter.
#pragma once
#include "restore_preserved_layout.h"
namespace paragraph_restore {
struct ParagraphDecisionAudit { size_t added=0,removed=0; };
inline bool authorityPlain(V t,const chapseries::Series& series){
    return language(t)==Lang::Korean && !recoveryProtectedRow(t,series,0) &&
        t.find_first_of(U"\"“”‘’「」『』[]{}【】<>") == V::npos &&
        t.size()>=8;
}
inline Lang authorityLanguage(V t,const chapseries::Series& series){
    auto lang=language(t);
    if(lang==Lang::Korean)return authorityPlain(t,series)?lang:Lang::Unknown;
    if(lang==Lang::Unknown||foreignProtected(t,lang,series)||
       recoveryProtectedRow(t,series,0)||t.find_first_of(U"[]{}【】<>")!=V::npos)
        return Lang::Unknown;
    return lang;
}
inline bool authorityShift(V t,Lang lang){
    return lang==Lang::Korean?shift(t):foreignShift(t,lang);
}
inline bool authorityOverlap(V x,V y,Lang lang){
    return lang==Lang::Korean?overlap(x,y):foreignOverlap(x,y,lang);
}
inline bool authorityGap(const U& original,const Result& r,size_t a,size_t b,
                         size_t& x,size_t& y,int& rawNl){
    if(!a||b>=r.text.size()||r.map.size()!=r.text.size())return false;
    int l=r.map[a-1],q=r.map[b];
    if(l<0||q<=l||size_t(q)>=original.size()||
       original[l]!=r.text[a-1]||original[q]!=r.text[b])return false;
    x=size_t(l)+1;y=size_t(q);rawNl=0;
    for(size_t i=x;i<y;++i){
        char32_t c=original[i];
        if(!ws(c)&&c!=0x3000&&c!=0xa0&&c!=0x2028&&c!=0x2029&&c!=0x85&&
           c!=0x0b&&c!=0x0c&&!(c>=0x2000&&c<=0x200a)&&c!=0x202f)return false;
        rawNl+=c==U'\n'||c==0x2028||c==0x2029;
    }
    return true;
}
// Transfer only *corroborated* independent boundary changes across the
// legacy ordinary fallback. The fallback can still fix physical cuts, but
// may not silently erase a clear transition or revive a clearly joined
// same-topic sentence. Other undecidable boundaries stay candidates.
inline Result preserveIndependentParagraphWitnesses(const U& original,const Result& independent,Result candidate){
    if(independent.stats.rejected||candidate.stats.rejected||
       independent.map.size()!=independent.text.size()||candidate.map.size()!=candidate.text.size())return candidate;
    auto shown=formatRecoveredSentences(independent,true);
    auto rr=polishRows(shown.text);auto series=chapseries::detect(shown.text);
    struct Witness{size_t l,r;int nl;};std::vector<Witness> witnesses;
    for(size_t i=1;i<rr.size();++i){
        auto a=rr[i-1],b=rr[i];V left=V(shown.text).substr(a.x,a.y-a.x),right=V(shown.text).substr(b.x,b.y-b.x);
        if(!closed(left)||!closed(right)||!authorityPlain(left,series)||!authorityPlain(right,series))continue;
        size_t x,y;int raw; if(!authorityGap(original,shown,a.y,b.x,x,y,raw)||raw>2)continue;
        int now=nls(shown.text,a.y,b.x);if(now>2)continue;
        bool add=now==2&&raw<2&&shift(right);
        auto lt=topic(left),rt=topic(right);
        bool remove=now==1&&raw==2&&!shift(right)&&overlap(left,right)&&
            (link(right)||(!lt.empty()&&lt==rt));
        if(add||remove)witnesses.push_back({x-1,y,add?2:1});
    }
    if(witnesses.empty())return candidate;
    std::vector<Edit> edits;size_t w=0;
    for(size_t i=0;i<candidate.text.size()&&w<witnesses.size();++i){
        if(ws(candidate.text[i])||candidate.map[i]<0)continue;
        size_t pos=size_t(candidate.map[i]);while(w<witnesses.size()&&witnesses[w].l<pos)++w;
        if(w==witnesses.size())break;
        const auto& h=witnesses[w];if(pos!=h.l)continue;
        size_t j=i+1;while(j<candidate.text.size()&&ws(candidate.text[j]))++j;
        if(j<candidate.text.size()&&candidate.map[j]==int(h.r)&&
           candidate.text[i]==original[h.l]&&candidate.text[j]==original[h.r]&&
           nls(candidate.text,i+1,j)<=2&&nls(candidate.text,i+1,j)!=h.nl)
            edits.push_back({i+1,j,U(size_t(h.nl),U'\n')});
        ++w;
    }
    if(edits.empty())return candidate;
    auto out=remapRecoveryStage(apply(candidate.text,edits,true),candidate,candidate.text,true);
    if(out.stats.rejected||!invariant(candidate.text,out.text))return candidate;
    out.stats=candidate.stats;out.stats.edits+=int(edits.size());return out;
}

// Original evidence is localized, never inferred from the restored line
// counts alone. A group with an unmistakable retained sentence-line layout
// is not a homogeneous destroyed run. Conversely, a genuinely collapsed
// source row and a long uniformly spaced run may be reconsidered.
inline Result finalizeParagraphAuthority(const U& original,Result r,Mode mode,ParagraphDecisionAudit* audit=nullptr){
    if(r.stats.rejected||r.map.size()!=r.text.size()||mode==Mode::Off||
       r.text.empty()||legacyFixedWidthDocument(original))return r;
    auto src=polishRows(original),rows=polishRows(r.text);
    if(src.empty()||rows.size()<3)return r;
    auto srcSeries=chapseries::detect(original),series=chapseries::detect(r.text);
    std::vector<char> plain(src.size()),finished(src.size()),singleSentence(src.size());
    size_t sourceSingle=0,sourceBlank=0,sourceWide=0;
    // Prefix of source blank gaps *inside* unfinished fragments. This is
    // local physical-damage evidence independent of document language.
    std::vector<size_t> torn(src.size()+1);
    for(size_t i=0;i<src.size();++i){
        auto p=src[i];V t=V(original).substr(p.x,p.y-p.x);
        plain[i]=authorityPlain(t,srcSeries);finished[i]=plain[i]&&closed(t);
        if(finished[i]){
            Line line{p.x,p.y};auto u=units(original,std::vector<Line>{line},0,1);
            singleSentence[i]=u.size()==1;
        }
        torn[i+1]=torn[i];
        if(i){auto n=nls(original,src[i-1].y,p.x);
            sourceSingle+=n==1;sourceBlank+=n==2;sourceWide+=n>=3;
            auto prev=V(original).substr(src[i-1].x,src[i-1].y-src[i-1].x);
            if(n>=2&&!closed(prev)&&!heading(prev)&&!foreignHeading(prev))
                ++torn[i+1];}

    }
    // Trust the *local* original paragraph only when the document also has
    // credible mixed sentence/paragraph boundaries. A transition inside a
    // candidate group is evidence that its boundaries may have been lost.
    std::vector<int> retained(src.size(),-1);
    const bool retainedDoc=originalRecoveryLayoutEvidence(original);
    if(retainedDoc){
        for(size_t a=0;a<src.size();){
            size_t b=a+1;while(b<src.size()&&nls(original,src[b-1].y,src[b].x)==1)++b;
            size_t complete=0;bool safe=b-a>=3;
            for(size_t i=a;i<b;++i){
                V t=V(original).substr(src[i].x,src[i].y-src[i].x);
                safe &= plain[i]&&(! (i>a&&shift(t)));
                complete+=finished[i];
            }
            if(safe&&complete*3>=(b-a)*2&&complete>=3&&finished[b-1])
                for(size_t i=a;i<b;++i)retained[i]=int(a);
            a=b;
        }
    }
    // Uniform gap evidence is a document-shape signal, not an automatic
    // license to collapse prose: only strong local continuity is accepted.
    size_t singleCount=std::count(singleSentence.begin(),singleSentence.end(),char(1));
    bool uniformBase=src.size()>=9&&singleCount*100>=src.size()*75&&sourceWide*10<src.size();
    bool everyBlank=uniformBase&&sourceBlank*100>=(src.size()-1)*90;
    bool everySingle=uniformBase&&sourceSingle*100>=(src.size()-1)*90;
    // Map each rendered row to exact original rows, and collect sentence
    // runs / explicit shifts inside physically collapsed original rows.
    std::vector<int> sourceStart(rows.size(),-1),sourceEnd(rows.size(),-1);
    std::vector<char> safe(rows.size()),complete(rows.size()),damaged(rows.size());
    std::vector<Lang> rowLanguage(rows.size(),Lang::Unknown);
    std::vector<int> count(src.size()),moves(src.size());
    auto srcIndex=[&](int pos)->int{
        if(pos<0||size_t(pos)>=original.size())return -1;
        auto it=std::upper_bound(src.begin(),src.end(),size_t(pos),[](size_t n,const auto& p){return n<p.x;});
        if(it==src.begin())return -1;--it;
        return size_t(pos)<it->y?int(it-src.begin()):-1;
    };
    U quote;for(size_t i=0;i<rows.size();++i){
        auto p=rows[i];V t=V(r.text).substr(p.x,p.y-p.x);
        bool inside=!quote.empty();bool balanced=continuation_repair::quoteScan(t,quote);
        if(!balanced)quote.clear();
        rowLanguage[i]=balanced&&!inside&&quote.empty()?authorityLanguage(t,series):Lang::Unknown;
        safe[i]=rowLanguage[i]!=Lang::Unknown;
        complete[i]=safe[i]&&closed(t);
        sourceStart[i]=srcIndex(r.map[p.x]);sourceEnd[i]=srcIndex(r.map[p.y-1]);
        int k=sourceStart[i],end=sourceEnd[i];
        if(k>=0&&end>=k+2&&complete[i]&&
           torn[size_t(end)+1]-torn[size_t(k)+1]>=2)damaged[i]=1;
        if(k>=0&&k==end&&complete[i]&&rowLanguage[i]==Lang::Korean){
            ++count[k];moves[k]+=shift(t);
        }
    }
    std::vector<double> scores(rows.size(),0.0);
    {
        for(size_t a=0;a<rows.size();){
            if(!complete[a]){++a;continue;}
            size_t b=a+1;while(b<rows.size()&&complete[b]&&rowLanguage[b]==rowLanguage[a]&&
                  nls(r.text,rows[b-1].y,rows[b].x)<=2)++b;
            bool need=everyBlank||std::any_of(damaged.begin()+a,damaged.begin()+b,[](char v){return v!=0;});
            if(need&&b-a>=3){
                std::vector<Unit> u;for(size_t i=a;i<b;++i)u.push_back({rows[i].x,rows[i].y,i});
                auto c=contextScores(r.text,u,rowLanguage[a]);
                for(size_t i=a+1;i<b;++i)scores[i]=c[i-a];
            }
            a=b;
        }
    }
    std::vector<Edit> edits;ParagraphDecisionAudit accepted;
    for(size_t i=1;i<rows.size();++i){
        auto l=rows[i-1],q=rows[i];int gap=nls(r.text,l.y,q.x);
        if(gap!=1&&gap!=2)continue; // scene and deliberate wider gaps never touched
        V left=V(r.text).substr(l.x,l.y-l.x),right=V(r.text).substr(q.x,q.y-q.x);
        size_t x,y;int raw;if(!authorityGap(original,r,l.y,q.x,x,y,raw)||raw>2)continue;
        int a=sourceEnd[i-1],b=sourceStart[i];bool add=false,remove=false;
        // Restore a retained paragraph's single sentence line; do not join
        // across a source blank line or an explicit topic/time transition.
        if(gap==2&&raw==1&&a>=0&&b==a+1&&retained[a]>=0&&retained[a]==retained[b]&&
           finished[a]&&complete[i-1]&&complete[i]&&rowLanguage[i-1]==Lang::Korean&&
           rowLanguage[i]==Lang::Korean&&!shift(right))remove=true;
        // Uniformly damaged blank rows can still be one paragraph, but
        // require contextual evidence in addition to the bad spacing.
        if(gap==2&&raw==2&&everyBlank&&a>=0&&b==a+1&&singleSentence[a]&&singleSentence[b]&&
           complete[i-1]&&complete[i]&&rowLanguage[i-1]==Lang::Korean&&rowLanguage[i]==Lang::Korean&&
           !shift(right)&&scores[i]<(mode==Mode::Smart?-2.4:-1.8))remove=true;
        // Short collapsed prose was excluded by the old 350-char/12-sentence
        // threshold. Require repeated explicit transitions inside the same
        // physical source row, not simply a long multi-sentence paragraph.
        if(gap==1&&raw==0&&a>=0&&a==b&&complete[i-1]&&complete[i]&&rowLanguage[i]==Lang::Korean&&shift(right)&&
           count[a]>=4&&moves[a]>=2)add=true;
        // A uniformly single-spaced prose stream has no paragraph blanks.
        // Rebuild unambiguous transition or chapter boundaries, not every
        // sentence. Heading rows remain protected from interior edits.
        if(gap==1&&raw==1&&everySingle&&a>=0&&b==a+1&&
           ((complete[i-1]&&complete[i]&&shift(right))||
            (heading(left)&&complete[i])||(complete[i-1]&&heading(right))))add=true;
        // The language of neighboring sentences, rather than the whole
        // file, determines the reconstruction method. Two extensively
        // torn sentences with at least two internal false blanks each
        // are strong evidence that their raw paragraph gap is unreliable.
        Lang lang=rowLanguage[i];
        if(complete[i-1]&&complete[i]&&lang==rowLanguage[i-1]&&
           damaged[i-1]&&damaged[i]&&lang!=Lang::Unknown){
            bool moved=authorityShift(right,lang);
            if(gap==1&&(moved||scores[i]>(mode==Mode::Smart?2.5:2.0)))add=true;
            if(gap==2&&!moved&&scores[i]<(mode==Mode::Smart?-2.8:-2.2)&&
               authorityOverlap(left,right,lang))remove=true;
        }
        if(add!=remove){
            edits.push_back({l.y,q.x,U(add?2:1,U'\n')});
            accepted.added+=add;accepted.removed+=remove;
        }
    }
    if(edits.empty())return r;
    auto out=remapRecoveryStage(apply(r.text,edits,true),r,r.text,true);
    if(out.stats.rejected||!invariant(r.text,out.text)||out.map.size()!=out.text.size()||
       !std::is_sorted(out.map.begin(),out.map.end()))return r;
    // Exact boundary ledger: verify that the final text differs from the
    // sentence candidate only at the explicitly authorized paragraph gaps.
    auto before=recoveryParagraphAnchors(r.text),after=recoveryParagraphAnchors(out.text);
    // Verify the exact positions AND gap sizes against the authorized edits.
    // Linear merge, independent of the number of paragraphs in the book.
    std::vector<std::pair<size_t,int>> planned,expected;
    size_t offset=0,ordinal=0;
    for(const auto& e:edits){
        for(;offset<e.a;++offset)ordinal+=!ws(r.text[offset]);
        planned.push_back({ordinal,int(e.replacement.size())});offset=e.b;
    }
    size_t j=0;
    for(auto anchor:before){
        while(j<planned.size()&&planned[j].first<anchor.first){
            if(planned[j].second==2)expected.push_back(planned[j]);++j;
        }
        if(j<planned.size()&&planned[j].first==anchor.first){
            if(planned[j].second==2)expected.push_back(planned[j]);++j;
        }else expected.push_back(anchor);
    }
    while(j<planned.size()){
        if(planned[j].second==2)expected.push_back(planned[j]);++j;
    }
    if(expected!=after||before.size()+accepted.added!=after.size()+accepted.removed)return r;
    out.stats=r.stats;out.stats.edits+=int(edits.size());
    if(audit)*audit=accepted;
    return out;
}
}
