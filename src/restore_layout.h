// Output-only sentence layout for the independent recovery engine.
// Never feeds these display line breaks back into the recovery scoring pass.
#pragma once
#include "paragraph_restore.h"
namespace paragraph_restore {
inline bool layoutAbbrev(V t,size_t p){
    if(p>0&&p+1<t.size()&&digit(t[p-1])&&digit(t[p+1]))return true;
    size_t a=p;while(a&&(latin(t[a-1])||t[a-1]==U'.'))--a;
    if(a==p)return false;
    U w=lower(t.substr(a,p-a));
    if(w.size()==1||w.find(U'.')!=U::npos)return true;
    return one(w,{U"mr",U"mrs",U"ms",U"dr",U"prof",U"st",U"sr",U"jr",U"vs",U"etc",U"no",U"fig",U"inc",U"ltd",U"vol",U"pp",U"ed",U"rev",U"gen",U"col",U"capt",U"sgt",U"jan",U"feb",U"mar",U"apr",U"jun",U"jul",U"aug",U"sep",U"sept",U"oct",U"nov",U"dec"});
}
inline bool layoutSentenceStart(char32_t c){
    return proseChar(c)||digit(c)||polishClose(c)||c==U'"'||c==39;
}
inline bool safeKoreanAngles(V t){
    size_t a=0;
    while((a=t.find_first_of(U"<>",a))!=V::npos){
        if(t[a]!=U'<')return false;
        size_t b=t.find(U'>',a+1);if(b==V::npos||b-a>90)return false;
        V inside=t.substr(a+1,b-a-1);bool east=false;
        for(auto c:inside){east|=hg(c)||han(c)||kana(c);if(c==U'<'||c==U'='||c==U'/'||c==U'\\')return false;}
        if(!east)return false;a=b+1;
    }return true;
}
inline bool layoutEligible(V t,const chapseries::Series& series,size_t indent){
    if(t.empty()||indent>=4||heading(t)||foreignHeading(t)||series.match(U(t))||chapseries::endMarker(U(t)))return false;
    if(prefix(t,{U"- ",U"* ",U"• ",U"· ",U"※",U"◆",U"■",U"#",U"//",U"　",U"\t"}))return false;
    if(t.find_first_of(U"\t|=\\")!=V::npos||!safeKoreanAngles(t)||
        t.find(U"://")!=V::npos||t.find(U"www.")!=V::npos||t.find(U"@")!=V::npos)return false;
    size_t n=0;while(n<t.size()&&digit(t[n]))++n;
    if(n&&n<t.size()&&V(U".):、").find(t[n])!=V::npos)return false;
    auto col=t.find_first_of(U":：");if(col!=V::npos&&col<14)return false;
    size_t letters=0;for(auto c:t)letters+=proseChar(c);return letters>=4;
}
inline std::vector<Edit> recoverySentenceEdits(const U& s){
    auto rows=polishRows(s);auto series=chapseries::detect(s);std::vector<Edit> edits; U carriedQuote;size_t carriedRows=0;
    for(auto r:rows){
        V t(s.data()+r.x,r.y-r.x);
        // A physical row in a multiline quotation must never be split as
        // ordinary narration. Reset on malformed/structural boundaries.
        if(carriedRows>=12||heading(t)||foreignHeading(t)||series.match(U(t))||prefix(t,{U"***",U"※",U"◆",U"■"})){carriedQuote.clear();carriedRows=0;}
        bool inside=!carriedQuote.empty();
        if(!continuation_repair::quoteScan(t,carriedQuote))carriedQuote.clear();
        if(!carriedQuote.empty())++carriedRows;else carriedRows=0;
        if(inside||!carriedQuote.empty())continue;
        if(!layoutEligible(t,series,r.x-r.a))continue;
        // A malformed quotation/bracket row is left as-is, rather than making
        // ambiguous splits. Valid quotations are tracked without changing glyphs.
        U stack;std::vector<Edit> local;bool valid=true;size_t sentence=0;
        for(size_t i=0;i<t.size();++i){
            auto c=t[i];
            if(polishWordApostrophe(t,i))continue;
            if(c==39){
                // Word apostrophes (including James') are not quote boundaries.
                if(i&&proseChar(t[i-1])&&(i+1==t.size()||ws(t[i+1]))) {
                    if(!stack.empty()&&stack.back()==39)stack.pop_back();
                    continue;
                }
                if(!stack.empty()&&stack.back()==39){stack.pop_back();continue;}
                if((i==0||ws(t[i-1])||polishClose(t[i-1]))&&i+1<t.size()&&!ws(t[i+1]))stack+=c;
                continue;
            }
            if(!stack.empty()&&c==stack.back()){stack.pop_back();continue;}
            if(c==U'"'){stack+=c;continue;}
            if(c==U'<'){stack+=U'>';continue;}
            if(auto close=polishClose(c)){stack+=close;continue;}
            if(polishCloser(c)){valid=false;break;}
            if(!term(c)||c==U'…'||c==U'⋯'||!stack.empty())continue;
            if(c==U'.'&&((i&&t[i-1]==U'.')||(i+1<t.size()&&t[i+1]==U'.')||layoutAbbrev(t,i)))continue;
            size_t q=i+1;while(q<t.size()&&(term(t[q])||chapseries::invisible(t[q])))++q;
            size_t k=q;while(k<t.size()&&t[k]==U' ')++k;
            if(k>=t.size()||!layoutSentenceStart(t[k])){i=q-1;continue;}
            // Adjacent Korean/CJK sentences need no preexisting space.
            // Latin/no-space tokens could be domains, abbreviations or identifiers.
            if(q==k&&!(hg(t[k])||han(t[k])||kana(t[k]))){i=q-1;continue;}
            if(c==U'.'&&k<t.size()&&digit(t[k])&&i>0&&digit(t[i-1])){i=q-1;continue;}
            bool hasText=false;for(size_t j=sentence;j<i;++j)if(proseChar(t[j])){hasText=true;break;}
            if(hasText){local.push_back({r.x+q,r.x+k,U"\n"});sentence=k;}
            i=q-1;
        }
        if(valid&&stack.empty())edits.insert(edits.end(),local.begin(),local.end());
    }
    return edits;
}
inline Result formatLegacySpacing(Result recovered,bool wantmap){
    auto& s=recovered.text;auto rows=polishRows(s);if(rows.empty())return recovered;
    std::vector<Edit> edits;
    if(rows.front().a>0)edits.push_back({0,rows.front().a,U""});
    for(auto r:rows){
        V t(s.data()+r.x,r.y-r.x);
        // Legacy alignment is not semantic spacing, except for structured rows.
        if(t.find_first_of(U"\t|=\\")!=V::npos||t.find(U"://")!=V::npos||!safeKoreanAngles(t))continue;
        if(r.x>r.a)edits.push_back({r.a,r.x,U""});
        // A legacy framed heading is laid out on three lines, not melted into
        // narration. Require matching star runs and a short non-sentence title.
        size_t frame=0;
        if(t.size()>=12&&t.size()<=80&&starts(t,U"*** ")&&ends(t,U" ***")){
            V middle=t.substr(4,t.size()-8);size_t letters=0;for(auto c:middle)letters+=proseChar(c);
            if(!middle.empty()&&letters>=4&&middle.find(U'*')==V::npos&&!term(middle.back()))frame=3;
        }
        for(size_t j=r.x;j<r.y;){if(s[j]!=U' '){++j;continue;}size_t a=j;while(j<r.y&&s[j]==U' ')++j;
            bool hanEdge=(a>r.x&&j<r.y&&
                ((V(U"(（").find(s[a-1])!=V::npos&&han(s[j]))||
                 (han(s[a-1])&&V(U")）").find(s[j])!=V::npos)));
            if(frame&&(a==r.x+frame||j==r.y-frame))edits.push_back({a,j,U"\n"});
            else if(hanEdge)edits.push_back({a,j,U""});
            else if(j-a>1)edits.push_back({a,j,U" "});}
        if(r.b>r.y)edits.push_back({r.y,r.b,U""});
    }
    if(rows.back().b<s.size())edits.push_back({rows.back().b,s.size(),U"\n"});
    if(edits.empty())return recovered;
    auto out=remapRecoveryStage(apply(s,edits,wantmap),recovered,s,wantmap);
    if(out.stats.rejected)return recovered;
    out.stats=recovered.stats;out.stats.edits+=int(edits.size());return out;
}
inline Result formatRecoveredSentences(Result recovered,bool wantmap){
    if(recovered.stats.rejected||recovered.text.empty())return recovered;
    auto edits=recoverySentenceEdits(recovered.text);if(edits.empty())return recovered;
    auto out=apply(recovered.text,edits,wantmap);
    if(out.stats.rejected||!invariant(recovered.text,out.text))return recovered;
    if(wantmap){for(int& p:out.map){if(p<0||size_t(p)>=recovered.map.size())return recovered;p=recovered.map[p];}
        if(out.map.size()!=out.text.size()||!std::is_sorted(out.map.begin(),out.map.end()))return recovered;}
    out.stats=recovered.stats;out.stats.edits+=int(edits.size());return out;
}
}


