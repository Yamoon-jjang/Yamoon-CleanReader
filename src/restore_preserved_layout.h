// Recovery-only adapter for v2.8.1's ordinary original-paragraph policy.
// No change to ordinary engine, its options, or shared helpers.
#pragma once
#include "engine.h"
#include "restore_layout.h"

namespace paragraph_restore {

// Explicit structural rows are not an invitation to change nearby spacing.
inline bool recoveryProtectedRow(V t, const chapseries::Series& series, size_t indent) {
    if (t.empty() || indent >= 4 || heading(t) || foreignHeading(t) ||
        series.match(U(t)) || chapseries::endMarker(U(t))) return true;
    if (prefix(t,{U"- ",U"* ",U"• ",U"· ",U"※",U"◆",U"■",U"#",U"//",U"　",U"\t"}))
        return true;
    if (t.find_first_of(U"\t|=\\") != V::npos || t.find(U"://") != V::npos ||
        t.find(U"www.") != V::npos || t.find(U"@") != V::npos) return true;
    size_t n=0; while(n<t.size()&&digit(t[n])) ++n;
    if(n&&n<t.size()&&V(U".):、").find(t[n])!=V::npos) return true;
    auto colon=t.find_first_of(U":："); if(colon!=V::npos&&colon<14) return true;
    size_t letters=0; for(auto c:t) letters+=proseChar(c);
    return letters==0;
}

inline U ordinaryRecoveryReference(const U& text,TidyReport* report) {
    TidyOptions ref{};
    ref.blankMode=0;ref.joinMode=0;ref.spaceMode=0;ref.splitMode=2;
    ref.paraSep=0;ref.indent=0;ref.collapseSp=true;
    return TidyProcess(text,ref,report);
}

// Keep recoverable paragraph structure when two independent paths agree.
// Anchors are non-whitespace character ordinals, not mutable string offsets.
inline std::vector<std::pair<size_t,int>> recoveryParagraphAnchors(const U& s) {
    std::vector<std::pair<size_t,int>> out;
    size_t count=0;
    for(size_t i=0;i<s.size();){
        if(!ws(s[i])){++count;++i;continue;}
        size_t a=i;while(i<s.size()&&ws(s[i]))++i;
        int nl=nls(s,a,i);
        if(count&&i<s.size()&&nl>=2)out.push_back({count,nl});
    }
    return out;
}

// Mixed single/blank rows, predominantly finished paragraphs and multiple
// existing borders indicate a retained document layout, not uniformly
// destroyed sentence spacing. This is evidence, not a title-specific rule.
inline bool originalRecoveryLayoutEvidence(const U& s) {
    auto rows=polishRows(s);
    if(rows.size()<10||language(s)!=Lang::Korean)return false;
    size_t single=0,blank=0,complete=0;
    for(size_t i=1;i<rows.size();++i){
        auto l=rows[i-1],r=rows[i];
        int gap=nls(s,l.y,r.x);
        if(gap==1){++single;continue;}
        if(gap<2)continue;
        ++blank;
        V left(s.data()+l.x,l.y-l.x);
        while(!left.empty()&&(chapseries::invisible(left.back())||polishCloser(left.back())||
              left.back()==U'"'))left.remove_suffix(1);
        bool symbol=true;for(auto c:left)if(proseChar(c)||digit(c)){symbol=false;break;}
        if(left.empty()||symbol||closed(left)||left.back()==U'~'||heading(left))++complete;
    }
    return single>=3&&blank>=3&&complete*100>=blank*70;
}

// Never reintroduce an original physical cut already repaired by recovery.
// Sentence boundaries after terminal/closing marks are still allowed;
// they are the desired presentation changes from ordinary sentence layout.
inline bool reintroducesPhysicalCut(const U& original,const U& reconstructed,const U& candidate) {
    size_t i=0,j=0,k=0;char32_t prev=0;
    while(i<original.size()||j<reconstructed.size()||k<candidate.size()){
        size_t a=i,b=j,c=k;
        while(i<original.size()&&ws(original[i]))++i;
        while(j<reconstructed.size()&&ws(reconstructed[j]))++j;
        while(k<candidate.size()&&ws(candidate[k]))++k;
        if(prev&&i<original.size()&&nls(original,a,i)>=1&&
           nls(reconstructed,b,j)==0&&nls(candidate,c,k)==1&&
           !term(prev)&&!polishCloser(prev)&&!chapseries::invisible(prev)&&
           V(U"~\"").find(prev)==V::npos)return true;
        if(i==original.size()||j==reconstructed.size()||k==candidate.size())break;
        if(original[i]!=reconstructed[j]||original[i]!=candidate[k])return true;
        prev=original[i];++i;++j;++k;
    }
    return false;
}

// Keep each certain recovery join without discarding the ordinary reference's
// other useful layout changes (e.g. removing paragraph-head padding).
inline U preserveRepairedPhysicalCuts(const U& original,const U& reconstructed,const U& candidate) {
    if(!invariant(original,reconstructed)||!invariant(original,candidate))return candidate;
    U out;out.reserve(candidate.size());size_t i=0,j=0,k=0;char32_t prev=0;
    while(i<original.size()||j<reconstructed.size()||k<candidate.size()){
        size_t a=i,b=j,c=k;
        while(i<original.size()&&ws(original[i]))++i;
        while(j<reconstructed.size()&&ws(reconstructed[j]))++j;
        while(k<candidate.size()&&ws(candidate[k]))++k;
        bool cut=prev&&i<original.size()&&nls(original,a,i)>=1&&
            nls(reconstructed,b,j)==0&&nls(candidate,c,k)==1&&
            !term(prev)&&!polishCloser(prev)&&!chapseries::invisible(prev)&&
            V(U"~\"").find(prev)==V::npos;
        if(cut)out.append(reconstructed,b,j-b);else out.append(candidate,c,k-c);
        if(i==original.size()||j==reconstructed.size()||k==candidate.size())break;
        if(original[i]!=reconstructed[j]||original[i]!=candidate[k])return candidate;
        prev=original[i];out+=prev;++i;++j;++k;
    }
    return out;
}

// If independent reconstruction did not move any source paragraph border,
// use the ordinary preserved result directly when it agrees on EVERY
// border and non-whitespace glyph. This avoids reprocessing lightly damaged
// legacy rows into more ambiguous indentation and sentence fragments.
inline bool reuseOriginalPreserve(const U& original,const Result& reconstructed,Result& result) {
    if(reconstructed.stats.rejected||!originalRecoveryLayoutEvidence(original)||
        !invariant(original,reconstructed.text))return false;
    const auto anchors=recoveryParagraphAnchors(original);
    if(anchors!=recoveryParagraphAnchors(reconstructed.text))return false;
    TidyReport report;U candidate=ordinaryRecoveryReference(original,&report);
    if(!invariant(original,candidate)||anchors!=recoveryParagraphAnchors(candidate))return false;
    if(reintroducesPhysicalCut(original,reconstructed.text,candidate))
        candidate=preserveRepairedPhysicalCuts(original,reconstructed.text,candidate);
    if(reintroducesPhysicalCut(original,reconstructed.text,candidate)||
        anchors!=recoveryParagraphAnchors(candidate))return false;
    // Rebuild the mapping only from checked whitespace edits; the ordinary
    // engine never owns recovery state or source coordinates.
    std::vector<Edit> edits;
    size_t i=0,j=0;
    while(i<original.size()||j<candidate.size()){
        size_t a=i,b=j;
        while(i<original.size()&&ws(original[i]))++i;
        while(j<candidate.size()&&ws(candidate[j]))++j;
        if(V(original).substr(a,i-a)!=V(candidate).substr(b,j-b))
            edits.push_back({a,i,candidate.substr(b,j-b)});
        if(i==original.size()||j==candidate.size())break;
        if(original[i++]!=candidate[j++])return false;
    }
    auto out=apply(original,edits,true);
    if(out.stats.rejected||out.text!=candidate||!invariant(original,out.text)||
        out.map.size()!=out.text.size()||!std::is_sorted(out.map.begin(),out.map.end()))return false;
    out.stats=reconstructed.stats;out.stats.edits=int(edits.size());out.stats.joined=std::max(reconstructed.stats.joined,int(report.joined));
    result=std::move(out);return true;
}

// Project only whitespace edits, never the reference's reconstructed paragraphs.
// Any existing multi-newline gap is locked at its exact neighboring
// original characters and newline count; only its horizontal padding may
// change. Do not introduce new paragraph boundaries.
// This also rejects normalization of zero-width characters, glyphs, and NFD.
inline std::vector<Edit> recoveryPreservedEdits(const U& fixed, const U& candidate) {
    if(!invariant(fixed,candidate)) return {};
    auto series=chapseries::detect(fixed);
    std::vector<std::pair<size_t,size_t>> protectedRows;
    U carriedQuote;
    for(auto r:polishRows(fixed)) {
        V row(fixed.data()+r.x,r.y-r.x);
        bool within=!carriedQuote.empty();
        if(!continuation_repair::quoteScan(row,carriedQuote))carriedQuote.clear();
        if(within||!carriedQuote.empty()||recoveryProtectedRow(V(fixed.data()+r.x,r.y-r.x),series,r.x-r.a))
            protectedRows.push_back({r.a,r.b});
    }
    std::vector<Edit> edits;
    size_t i=0,j=0,k=0;
    while(i<fixed.size()||j<candidate.size()) {
        size_t a=i,b=j;
        while(i<fixed.size()&&ws(fixed[i]))++i;
        while(j<candidate.size()&&ws(candidate[j]))++j;
        const int oldNl=nls(fixed,a,i),newNl=nls(candidate,b,j);
        const bool interior=a&&i<fixed.size()&&oldNl<2&&newNl<2;
        // At a confirmed paragraph border or document margin, the number of
        // newlines stays identical. Horizontal padding is not a boundary.
        const bool padding=oldNl==newNl&&
            (oldNl>=2||!a||i==fixed.size())&&j-b<i-a&&
            V(fixed).substr(a,i-a).find(U'\t')==V::npos;
        if((interior||padding)&&V(fixed).substr(a,i-a)!=V(candidate).substr(b,j-b)){
            // Lock whitespace touching either end of a protected physical row.
            while(k<protectedRows.size()&&protectedRows[k].second+1<a)++k;
            bool locked=k<protectedRows.size()&&protectedRows[k].first<=i;
            if(!locked) edits.push_back({a,i,candidate.substr(b,j-b)});
        }
        if(i==fixed.size()||j==candidate.size())break;
        if(fixed[i++]!=candidate[j++])return {};
    }
    return edits;
}

// Infer physical joins only before locking paragraph borders. At this stage
// ordinary cleanup supplies corroborating evidence; it cannot infer paragraphs.
inline std::vector<Edit> recoveryReferenceJoins(const U& original,const U& candidate) {
    if(!invariant(original,candidate))return {};
    auto rows=polishRows(original);auto series=chapseries::detect(original);
    std::vector<Edit> result;
    size_t i=0,j=0,k=0;
    while(i<original.size()||j<candidate.size()){
        size_t a=i,b=j;
        while(i<original.size()&&ws(original[i]))++i;
        while(j<candidate.size()&&ws(candidate[j]))++j;
        int gap=nls(original,a,i);
        if(a&&i<original.size()&&gap>=1&&gap<=2&&!nls(candidate,b,j)&&j-b<=1){
            while(k+1<rows.size()&&rows[k].y<a)++k;
            if(k+1<rows.size()&&rows[k].y==a&&rows[k+1].x==i){
                auto l=rows[k],r=rows[k+1];
                V left(original.data()+l.x,l.y-l.x),right(original.data()+r.x,r.y-r.x);
                if(!closed(left)&&!shift(right)&&!recoveryProtectedRow(left,series,0)&&
                   !recoveryProtectedRow(right,series,0)&&
                   V(U"\"”’」』）)]}").find(left.back())==V::npos)
                    result.push_back({a,i,candidate.substr(b,j-b),true});
            }
        }
        if(i==original.size()||j==candidate.size())break;
        if(original[i++]!=candidate[j++])return {};
    }
    return result;
}

// Only apply a candidate if the independently recovered text STILL contains
// that exact physical line break. Never replace a previously selected join.
inline Result repairRemainingPhysicalRows(const U& original,Result r) {
    if(r.stats.rejected||r.map.size()!=r.text.size()||legacyFixedWidthDocument(original))
        return r;
    auto rows=polishRows(r.text);auto series=chapseries::detect(r.text);
    bool need=false;
    for(size_t k=1;k<rows.size();++k){
        auto l=rows[k-1],q=rows[k];
        V left(r.text.data()+l.x,l.y-l.x),right(r.text.data()+q.x,q.y-q.x);
        if(!closed(left)&&!shift(right)&&nls(r.text,l.y,q.x)<=2&&
           !recoveryProtectedRow(left,series,0)&&!recoveryProtectedRow(right,series,0)&&
           V(U"\"”’」』）)]}").find(left.back())==V::npos){need=true;break;}
    }
    if(!need)return r;
    TidyReport report;U reference=ordinaryRecoveryReference(original,&report);
    if(report.listLike)return r;
    auto edits=recoveryReferenceJoins(original,reference);
    if(edits.empty())return r;
    std::vector<Edit> pending;
    size_t k=0;
    for(size_t a=0;a<r.text.size()&&k<edits.size();++a) {
        if(ws(r.text[a])||r.map[a]<0)continue;
        size_t pos=size_t(r.map[a]);
        while(k<edits.size()&&edits[k].a-1<pos)++k;
        if(k==edits.size())break;
        auto& g=edits[k];
        if(g.a-1!=pos||r.text[a]!=original[pos])continue;
        size_t b=a+1;while(b<r.text.size()&&ws(r.text[b]))++b;
        if(b<r.text.size()&&r.map[b]==int(g.b)&&nls(r.text,a+1,b)>=1&&
            nls(r.text,a+1,b)<=2&&r.text[b]==original[g.b])
            pending.push_back({a+1,b,g.replacement});
        ++k;
    }
    if(pending.empty())return r;
    auto out=remapRecoveryStage(apply(r.text,pending,true),r,r.text,true);
    if(out.stats.rejected||!invariant(r.text,out.text))return r;
    out.stats=r.stats;out.stats.edits+=int(pending.size());out.stats.joined+=int(pending.size());
    return out;
}

// For a genuinely flattened narrative region, recover only strongly signaled
// new paragraphs after sentence units have been identified. Do not reinterpret
// normal paragraphs or ordinary multi-sentence rows as destroyed structure.
inline Result recoverCollapsedNarrative(const U& original,Result r,Mode mode){
    if(r.stats.rejected||r.map.size()!=r.text.size())return r;
    auto source=polishRows(original), rows=polishRows(r.text);
    std::vector<std::pair<size_t,size_t>> flat;
    auto sourceSeries=chapseries::detect(original);
    for(auto row:source){
        V t(original.data()+row.x,row.y-row.x);
        if(t.size()<350||language(t)!=Lang::Korean||recoveryProtectedRow(t,sourceSeries,0))continue;
        size_t count=0;for(size_t i=0;i<t.size();++i)
            if(term(t[i])&&(i+1==t.size()||ws(t[i+1])||V(U"\"”’」』").find(t[i+1])!=V::npos))++count;
        if(count>=12)flat.push_back({row.x,row.y});
    }
    if(flat.empty())return r;
    std::vector<Edit> edits;
    size_t j=1;
    for(auto block:flat){
        while(j<rows.size()&&size_t(r.map[rows[j].x])<block.first)++j;
        std::vector<Edit> local;size_t transitions=0;
        for(;j<rows.size()&&size_t(r.map[rows[j].x])<block.second;++j){
            auto l=rows[j-1],q=rows[j];
            if(r.map[l.x]<int(block.first)||nls(r.text,l.y,q.x)!=1)continue;
            V left(r.text.data()+l.x,l.y-l.x),right(r.text.data()+q.x,q.y-q.x);
            if(!closed(left))continue;
            bool moved=shift(right);
            bool dialogue=prefix(right,{U"“",U"\"",U"「",U"『"})&&
                !prefix(left,{U"“",U"\"",U"「",U"『"});
            if(moved)++transitions;
            if(moved||dialogue)local.push_back({l.y,q.x,U"\n\n"});
        }
        if(transitions>=size_t(mode==Mode::Smart?3:2))edits.insert(edits.end(),local.begin(),local.end());
    }
    if(edits.empty())return r;
    auto out=remapRecoveryStage(apply(r.text,edits,true),r,r.text,true);
    if(out.stats.rejected||!invariant(r.text,out.text))return r;
    out.stats=r.stats;out.stats.edits+=int(edits.size());return out;
}

inline Result formatWithNormalPreserve(Result recovered, bool wantmap) {
    if(recovered.stats.rejected||recovered.text.empty()||
       recovered.map.size()!=recovered.text.size()) return recovered;
    // Explicit fixed policy, not ReadOptions() / UI state. The ordinary engine
    // is only a candidate generator, never the owner of final paragraph borders.
    TidyReport report;
    U candidate=ordinaryRecoveryReference(recovered.text,&report);
    if(report.listLike||candidate==recovered.text)return recovered;
    auto edits=recoveryPreservedEdits(recovered.text,candidate);
    if(edits.empty())return recovered;
    auto out=remapRecoveryStage(apply(recovered.text,edits,true),recovered,recovered.text,true);
    if(out.stats.rejected||!invariant(recovered.text,out.text))return recovered;
    out.stats=recovered.stats;out.stats.edits+=int(edits.size());
    if(!wantmap)out.map.clear();
    return out;
}

// TEST3 final layout policy: the ordinary automatic sentence mode, not the
// original-paragraph-preserve display policy. Keep preserve as repair evidence.
inline U ordinarySentenceRecoveryReference(const U& text,TidyReport* report) {
    TidyOptions ref{};
    ref.blankMode=0;ref.joinMode=0;ref.spaceMode=0;ref.splitMode=1;
    ref.paraSep=0;ref.indent=0;ref.collapseSp=true;
    return TidyProcess(text,ref,report);
}

// If the source and independent recovery already agree on paragraph borders,
// the ordinary automatic sentence mode may normalize their spacing and resolve
// a small number of clearly unfinished source boundaries. Never invent a
// new border here or remove a completed paragraph/scene boundary.
inline bool sentenceReferenceCompatible(const U& original,const U& recovered,const U& candidate){
    if(!originalRecoveryLayoutEvidence(original)||!invariant(original,recovered)||
       !invariant(original,candidate))return false;
    const auto a=recoveryParagraphAnchors(original),b=recoveryParagraphAnchors(recovered);
    if(a!=b)return false;
    auto c=recoveryParagraphAnchors(candidate);
    size_t ai=0,ci=0,missing=0;
    std::vector<size_t> removed;
    while(ai<a.size()&&ci<c.size()){
        if(a[ai].first<c[ci].first){removed.push_back(a[ai++].first);++missing;}
        else if(a[ai].first>c[ci].first)return false;
        else{++ai;++ci;}
    }
    if(ci<c.size())return false;
    while(ai<a.size()){removed.push_back(a[ai++].first);++missing;}
    if(missing>std::max<size_t>(1,a.size()/20))return false;
    // Confirm removed gaps have an incomplete, ordinary left edge and
    // were not explicit scene intervals (3+ newline characters).
    size_t count=0,k=0;char32_t prev=0;
    for(size_t i=0;i<original.size()&&k<removed.size();){
        if(!ws(original[i])){prev=original[i];++count;++i;continue;}
        size_t p=i;while(i<original.size()&&ws(original[i]))++i;
        if(count!=removed[k])continue;
        if(nls(original,p,i)!=2||term(prev)||polishCloser(prev)||
           chapseries::invisible(prev)||V(U"~\"").find(prev)!=V::npos)return false;
        ++k;
    }
    return k==removed.size();
}

// Keep explicit widely spaced scene separators and already separated
// completed dialogue/narration. The normal sentence formatter may otherwise
// merge a short following narration into a closed quotation.
inline U retainRecoveryLayoutWitnesses(const U& recovered,const U& candidate){
    if(!invariant(recovered,candidate))return candidate;
    U out;out.reserve(candidate.size());size_t i=0,j=0;char32_t prev=0,prior=0;
    while(i<recovered.size()||j<candidate.size()){
        size_t a=i,b=j;while(i<recovered.size()&&ws(recovered[i]))++i;
        while(j<candidate.size()&&ws(candidate[j]))++j;
        int oldNl=nls(recovered,a,i),newNl=nls(candidate,b,j);
        bool scene=a&&i<recovered.size()&&oldNl>=9&&newNl>=3;
        if(a&&i<recovered.size()&&oldNl>=3&&term(prev)){
            size_t end=recovered.find(U'\n',i);if(end==U::npos)end=recovered.size();
            // A genuine chapter interval previously retained by recovery is
            // not an ordinary paragraph padding run.
            scene|=heading(V(recovered).substr(i,end-i));
        }
        bool dialogueEnd=a&&i<recovered.size()&&oldNl==1&&newNl==0&&
            (polishCloser(prev)||prev==U'"')&&term(prior);
        if(scene)out.append(recovered,a,i-a);
        else if(dialogueEnd)out+=U'\n';
        else out.append(candidate,b,j-b);
        if(i==recovered.size()||j==candidate.size())break;
        if(recovered[i]!=candidate[j])return candidate;
        if(!chapseries::invisible(recovered[i])){prior=prev;prev=recovered[i];}
        out+=recovered[i];++i;++j;
    }
    return out;
}

// Convert the candidate into original-coordinate whitespace edits. Locked
// recovery boundaries keep one blank line (two newlines); a recognized
// wider scene separator may keep the ordinary engine's extra line. A new
// paragraph suggested by the ordinary renderer inside a recovered paragraph
// can only contribute a sentence line break, never a second paragraph.
inline std::vector<Edit> recoverySentencePolicyEdits(const U& recovered,const U& candidate){
    if(!invariant(recovered,candidate))return {};
    auto series=chapseries::detect(recovered);
    std::vector<std::pair<size_t,size_t>> structured;
    for(auto r:polishRows(recovered)){
        V t(recovered.data()+r.x,r.y-r.x);
        // True tables/code/URLs remain opaque; a descriptive label or an
        // indented prose row is NOT exempt from ordinary sentence layout.
        if(t.find_first_of(U"\t|=\\")!=V::npos||t.find(U"://")!=V::npos||
           t.find(U"www.")!=V::npos||prefix(t,{U"//",U"#"}))
            structured.push_back({r.a,r.b});
    }
    std::vector<Edit> edits;size_t i=0,j=0,k=0;
    char32_t prev=0;
    while(i<recovered.size()||j<candidate.size()){
        size_t a=i,b=j;while(i<recovered.size()&&ws(recovered[i]))++i;
        while(j<candidate.size()&&ws(candidate[j]))++j;
        int oldNl=nls(recovered,a,i),newNl=nls(candidate,b,j);
        U replacement=candidate.substr(b,j-b);
        while(k<structured.size()&&structured[k].second+1<a)++k;
        bool protectedRow=k<structured.size()&&structured[k].first<=i;
        if(!a||i==recovered.size()){
            // Match the ordinary display at document margins unless a
            // structured line explicitly carries padding.
            if(protectedRow)replacement=recovered.substr(a,i-a);
        }else if(oldNl>=2){
            // A wider interval is a scene only if ordinary automatic mode
            // recognized it as such. Preserve very large explicit authored
            // scene gaps from the original recovery, not accidental padding.
            int desired=(oldNl>=9)?oldNl:((oldNl>=3&&newNl>=3)?3:2);
            replacement=U(size_t(desired),U'\n');
        }else if(protectedRow){
            replacement=recovered.substr(a,i-a);
        }else if(oldNl==0&&newNl>=1&&
                 !term(prev)&&!polishCloser(prev)&&!chapseries::invisible(prev)&&
                 V(U"~\"").find(prev)==V::npos){
            // Guard already repaired words/clauses against non-terminal cuts.
            replacement=recovered.substr(a,i-a);
        }else if(newNl>=2){
            // Do not use paragraph division from the ordinary renderer
            // inside independently reconstructed paragraph blocks.
            replacement=U"\n";
        }
        if(V(recovered).substr(a,i-a)!=replacement)edits.push_back({a,i,std::move(replacement)});
        if(i==recovered.size()||j==candidate.size())break;
        if(recovered[i]!=candidate[j])return {};
        prev=recovered[i];++i;++j;
    }
    return edits;
}

inline Result formatRecoverySentencePolicy(const U& original,Result recovered,bool sourcePreserved){
    if(recovered.stats.rejected||recovered.text.empty()||
       recovered.map.size()!=recovered.text.size())return recovered;
    TidyReport report;
    U candidate=ordinarySentenceRecoveryReference(sourcePreserved?original:recovered.text,&report);
    if(!invariant(recovered.text,candidate))return recovered;
    if(sourcePreserved&&sentenceReferenceCompatible(original,recovered.text,candidate)){
        // This is the visibly retained-layout path. Ordinary mode is allowed
        // to format its already-known borders, but never reintroduce cuts.
        candidate=preserveRepairedPhysicalCuts(original,recovered.text,candidate);
        candidate=retainRecoveryLayoutWitnesses(recovered.text,candidate);
        if(!reintroducesPhysicalCut(original,recovered.text,candidate)&&
            invariant(recovered.text,candidate)){
            std::vector<Edit> edits;size_t i=0,j=0;
            while(i<recovered.text.size()||j<candidate.size()){
                size_t a=i,b=j;
                while(i<recovered.text.size()&&ws(recovered.text[i]))++i;
                while(j<candidate.size()&&ws(candidate[j]))++j;
                if(V(recovered.text).substr(a,i-a)!=V(candidate).substr(b,j-b))
                    edits.push_back({a,i,candidate.substr(b,j-b)});
                if(i==recovered.text.size()||j==candidate.size())break;
                if(recovered.text[i++]!=candidate[j++])return recovered;
            }
            auto out=remapRecoveryStage(apply(recovered.text,edits,true),recovered,recovered.text,true);
            if(!out.stats.rejected&&out.text==candidate&&invariant(recovered.text,out.text)){
                out.stats=recovered.stats;out.stats.edits+=int(edits.size());return out;
            }
        }
    }
    candidate=preserveRepairedPhysicalCuts(original,recovered.text,candidate);
    candidate=retainRecoveryLayoutWitnesses(recovered.text,candidate);
    if(report.listLike)return recovered;
    auto edits=recoverySentencePolicyEdits(recovered.text,candidate);
    if(edits.empty())return recovered;
    auto out=remapRecoveryStage(apply(recovered.text,edits,true),recovered,recovered.text,true);
    if(out.stats.rejected||!invariant(recovered.text,out.text))return recovered;
    out.stats=recovered.stats;out.stats.edits+=int(edits.size());return out;
}

}
