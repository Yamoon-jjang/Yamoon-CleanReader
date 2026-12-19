// Experimental independent paragraph recovery. Does not read TidyOptions or call TidyProcess.
#pragma once
#include "chapter_series.h"
#include "repair_lexicon.h"
#include "continuation_repair.h"
#include <algorithm>
#include <climits>
#include <numeric>
#include <string>
#include <string_view>
#include <vector>
#include <map>
#include <cmath>
namespace paragraph_restore {
using U = std::u32string; using V = std::u32string_view;
enum class Mode { Off=0, Full=1, Smart=2 };
struct Stats { int lines=0, paragraphs=0, edits=0, joined=0; bool unsupported=false, rejected=false; };
struct Result { U text; std::vector<int> map; Stats stats; };
struct Edit { size_t a,b; U replacement; bool breakOnly=false; };
inline bool ws(char32_t c) { return c==U' '||c==U'\t'||c==U'\r'||c==U'\n'; }
inline bool hg(char32_t c) { return c>=0xAC00 && c<=0xD7A3; }
inline bool term(char32_t c) { return c==U'.'||c==U'!'||c==U'?'||c==U'…'||c==U'。'||c==U'！'||c==U'？'; }
inline bool starts(V s,V p) {return s.size()>=p.size() && s.substr(0,p.size())==p;}
inline bool ends(V s,V p) {return s.size()>=p.size() && s.substr(s.size()-p.size())==p;}
inline bool one(V s,std::initializer_list<V> ps){for(V p:ps)if(s==p)return true;return false;}
inline bool prefix(V s,std::initializer_list<V> ps){for(V p:ps)if(starts(s,p))return true;return false;}
inline bool digit(char32_t c){return c>=U'0'&&c<=U'9';}
inline bool closed(V s){while(!s.empty()&&V(U"\"”’」』）)]").find(s.back())!=V::npos)s.remove_suffix(1);return !s.empty()&&term(s.back());}
inline bool supported(const U& s) {
    size_t k=0,other=0;
    for(auto c:s){if(hg(c))++k;else if((c>=0x3040&&c<=0x30ff)||(c>=0x3400&&c<=0x9fff)||(c>=U'A'&&c<=U'Z')||(c>=U'a'&&c<=U'z'))++other;}
    return k>=12 && k>other;
}
inline bool heading(V s) {
    if(prefix(s,{U"프롤로그",U"에필로그",U"외전",U"후기",U"작가의 말",U"목차",U"Chapter ",U"CHAPTER ",U"제목:",U"제목 :",U"작품 소개"}))return true;
    size_t i=0;if(starts(s,U"제"))++i;while(i<s.size()&&s[i]==U' ')++i;
    size_t j=i;while(i<s.size()&&digit(s[i]))++i;
    if(i==j)return false;
    while(i<s.size()&&s[i]==U' ')++i;
    return i<s.size()&&V(U"화장회권편").find(s[i])!=V::npos&&(i+1==s.size()||ws(s[i+1])||V(U".:()-").find(s[i+1])!=V::npos);
}
inline bool special(V s,const chapseries::Series& series) {
    if(s.empty())return true;
    if(heading(s)||series.match(U(s))||chapseries::endMarker(U(s)))return true;
    if(V(U"\"“‘'「『[【<〈《※■□◆◇▶▷●○").find(s.front())!=V::npos)return true;
    if(prefix(s,{U"- ",U"* ",U"• ",U"ㆍ ",U"　",U"\t"}))return true;
    size_t i=0;while(i<s.size()&&digit(s[i]))++i;
    if(i&&i<s.size()&&(s[i]==U'.'||s[i]==U')'||s[i]==U':'))return true;
    auto colon=s.find_first_of(U":：");if(colon!=V::npos&&colon<14)return true;
    bool symbol=true;for(auto c:s)if(hg(c)||digit(c)||(c>=U'A'&&c<=U'z')){symbol=false;break;}
    return symbol;
}
struct Line {size_t a,b;bool hard=false;int sentences=0;bool barrier=false;};
inline std::vector<Line> lines(const U& s) {
    std::vector<Line> r;auto series=chapseries::detect(s);char32_t quoteClose=0;
    for(size_t a=0;a<s.size();) {
        size_t b=s.find(U'\n',a);if(b==U::npos)b=s.size();size_t x=a,y=b;
        while(x<y&&ws(s[x]))++x;
        while(y>x&&ws(s[y-1]))--y;
        if(x<y){V t(s.data()+x,y-x);bool hard=special(t,series);
            bool barrier=hard && V(U"\"“‘'「『").find(t.front())==V::npos;
            if(t.size()>4096) {hard=true;barrier=true;}
            if(t.size()<=7&&closed(t))hard=true;
            if(t.find_first_of(U"₩￥$€£\u200B\u200C\u200D\uFEFF")!=V::npos)hard=true;
            // indented structured material and uncertain quote blocks are never rewritten.
            if(x>a&&(s[a]==U'\t'||x-a>=2))hard=true;
            if(t.find_first_of(U"\"“”‘’「」『』")!=V::npos)hard=true;
            // A quotation continuing over physical lines is a protected block.
            if(quoteClose)hard=true;
            for(auto ch:t){
                if(quoteClose){if(ch==quoteClose)quoteClose=0;}
                else if(ch==U'“')quoteClose=U'”';
                else if(ch==U'「')quoteClose=U'」';
                else if(ch==U'『')quoteClose=U'』';
                else if(ch==U'"')quoteClose=U'"';
            }
            size_t ko=0,foreign=0;
            for(auto ch:t){if(hg(ch))++ko;else if((ch>=0x3040&&ch<=0x30ff)||(ch>=0x3400&&ch<=0x9fff)||(ch>=U'A'&&ch<=U'Z')||(ch>=U'a'&&ch<=U'z'))++foreign;}
            if(ko==0||foreign>ko){hard=true;barrier=true;}
            int count=0;for(size_t k=0;k<t.size();++k)if(term(t[k])&&(k+1==t.size()||ws(t[k+1]))&&!(t[k]==U'.'&&k>0&&((t[k-1]>=U'A'&&t[k-1]<=U'Z')||(t[k-1]>=U'a'&&t[k-1]<=U'z'))))++count;
            r.push_back({x,y,hard,count,barrier});
        } a=b==s.size()?b:b+1;
    }return r;
}
inline int nls(const U& s,size_t a,size_t b){int n=0;for(;a<b;++a)n+=s[a]==U'\n';return n;}
inline bool onlyws(const U&s,size_t a,size_t b){for(;a<b;++a)if(!ws(s[a]))return false;return true;}
inline V part(const U&s,const Line&l){return V(s.data()+l.a,l.b-l.a);}
inline uint64_t lexhash(V w){
    if(w.size()<2||w.size()>8)return 0;
    uint64_t h=14695981039346656037ULL;for(auto c:w){if(!hg(c))return 0;h=(h^uint64_t(c))*1099511628211ULL;}return h&~uint64_t(3);
}
inline bool lex(V w){auto h=lexhash(w);if(!h)return false;auto p=std::lower_bound(std::begin(kRepairLexicon),std::end(kRepairLexicon),h);return p!=std::end(kRepairLexicon)&&(*p&~uint64_t(3))==h;}
inline V lastword(V s){auto i=s.size();while(i&&hg(s[i-1]))--i;return s.substr(i);}
inline V firstword(V s){size_t i=0;while(i<s.size()&&hg(s[i]))++i;return s.substr(0,i);}
inline bool cross(V a,V b) {
    V l=lastword(a),r=firstword(b);if(l.empty()||r.empty()||l.size()+r.size()>12)return false;
    if(one(l,{U"그",U"나",U"저",U"너",U"이",U"것"})&&one(r,{U"는",U"가",U"를",U"은",U"의"}))return true;
    if(one(l,{U"있",U"없",U"했",U"됐",U"갔",U"왔",U"봤",U"들",U"않"})&&one(r,{U"었다",U"았다",U"다",U"고",U"으며",U"지만",U"었다가"}))return true;
    if(lex(l)&&lex(r))return false;
    U w(l);w+=r;if(lex(w))return true;
    for(size_t i=l.size()+1;i<w.size()&&i<=8;++i)
        if(lex(V(w).substr(0,i))&&one(V(w).substr(i),{U"다",U"했다",U"었다",U"았다",U"는",U"은",U"을",U"를",U"에",U"에서",U"으로",U"이",U"가",U"며",U"고",U"였다",U"이었다"}))return true;
    return false;
}
inline bool shift(V s){return prefix(s,{U"한편 ",U"그 시각 ",U"다음 날 ",U"이튿날 ",U"며칠 후 ",U"며칠 뒤 ",U"한 시간 뒤 ",U"그날 밤 ",U"그로부터 ",U"반면 ",U"다른 곳에서는 "});}
inline bool link(V s){return prefix(s,{U"그는 ",U"그녀는 ",U"그들은 ",U"그들",U"그곳",U"그것",U"그의 ",U"그녀의 ",U"그리고 ",U"이어서 ",U"그러자 ",U"그중 ",U"이 때문에 ",U"그래서 ",U"게다가 ",U"그런데 ",U"따라서 "});}
inline U topic(V s) {
    V w=firstword(s);if(w.size()<2)return {};
    if(one(w,{U"그는",U"그녀는",U"나는",U"내가",U"그가",U"그들은",U"우리는"}))return {};
    if(one(w.substr(w.size()-1),{U"은",U"는",U"이",U"가"}))return U(w.substr(0,w.size()-1));
    return {};
}
inline std::vector<V> words(V s){
    std::vector<V> w;for(size_t i=0;i<s.size();){if(!hg(s[i])){++i;continue;}size_t j=i;while(j<s.size()&&hg(s[j]))++j;if(j-i>=2&&j-i<=15){V v=s.substr(i,j-i);for(V suffix:{V(U"에서는"),V(U"에게는"),V(U"으로는"),V(U"에는"),V(U"에서"),V(U"에게"),V(U"으로"),V(U"까지"),V(U"부터"),V(U"에도"),V(U"은"),V(U"는"),V(U"이"),V(U"가"),V(U"을"),V(U"를"),V(U"의"),V(U"에")})if(v.size()>=suffix.size()+2&&ends(v,suffix)){v.remove_suffix(suffix.size());break;}if(v.size()>=2&&!one(v,{U"그는",U"그녀",U"있었다",U"없었다",U"그리고",U"하지만",U"했다"}))w.push_back(v);}i=j;}return w;
}
inline bool overlap(V a,V b){auto x=words(a),y=words(b);for(auto i:x)for(auto j:y)if(i==j)return true;return false;}
inline Result apply(const U&s,const std::vector<Edit>& edits,bool wantmap){
    Result r;r.text.reserve(s.size());if(wantmap)r.map.reserve(s.size());size_t p=0;
    auto copy=[&](size_t a,size_t b){r.text.append(s,a,b-a);if(wantmap)for(size_t i=a;i<b;++i)r.map.push_back(int(i));};
    for(auto&e:edits){if(e.a<p||e.b<e.a||e.b>s.size()||!onlyws(s,e.a,e.b)||!onlyws(e.replacement,0,e.replacement.size())){r.stats.rejected=true;break;}copy(p,e.a);r.text+=e.replacement;if(wantmap)for(auto c:e.replacement){(void)c;r.map.push_back(int(e.a));}p=e.b;}
    if(r.stats.rejected){r.text.clear();r.map.clear();copy(0,s.size());return r;}copy(p,s.size());return r;
}
inline bool invariant(const U&a,const U&b){size_t i=0,j=0;while(true){while(i<a.size()&&ws(a[i]))++i;while(j<b.size()&&ws(b[j]))++j;if(i==a.size()||j==b.size())return i==a.size()&&j==b.size();if(a[i++]!=b[j++])return false;}}
struct Unit {size_t a,b;size_t line;};
inline std::vector<Unit> units(const U&s,const std::vector<Line>&ls,size_t a,size_t b){
    std::vector<Unit> u;
    for(size_t i=a;i<b;++i){auto l=ls[i];size_t x=l.a;
        for(size_t p=x;p<l.b;++p){if(!term(s[p]))continue;if(s[p]==U'.'&&p>x&&((s[p-1]>=U'A'&&s[p-1]<=U'Z')||(s[p-1]>=U'a'&&s[p-1]<=U'z')))continue;size_t q=p+1;while(q<l.b&&term(s[q]))++q;if(q==l.b||ws(s[q])){u.push_back({x,q,i});while(q<l.b&&ws(s[q]))++q;x=q;p=q? q-1:q;}}
        if(x<l.b)u.push_back({x,l.b,i});
    }return u;
}
#include "restore_multilingual.h"
#include "restore_wrap.h"
#include "restore_polish.h"
inline bool legacyFixedWidthDocument(const U& raw){
    auto rows=polishRows(raw);if(rows.size()<100)return false;
    int hist[161]={};size_t n=rows.size(),indent=0,trail=0,ko=0,blank=0;
    for(size_t i=0;i<n;++i){auto r=rows[i];int w=0;for(size_t k=r.a;k<r.b;++k){auto c=raw[k];w+=hg(c)||han(c)||kana(c)||(c>=0xff01&&c<=0xff60)?2:1;ko+=hg(c);}
        if(w>=48&&w<=160)++hist[w];indent+=r.x-r.a==2;trail+=r.y<r.b;if(i)blank+=nls(raw,rows[i-1].y,r.x)>=2;}
    int modal=0;for(int w=49;w<160;++w)modal=std::max(modal,hist[w-1]+hist[w]+hist[w+1]);
    return ko>=n*6&&size_t(modal)*100>=n*45&&
        ((indent*100>=n*20&&trail*100>=n*8)||(blank*100>=n*18&&trail*100>=n*25));
}
inline Result processSectionCore(const U&raw,Mode mode,bool wantmap=true){
    auto identity=[&](bool unsupported=false,bool rejected=false){auto r=apply(raw,{},wantmap);r.stats.unsupported=unsupported;r.stats.rejected=rejected;r.stats.lines=raw.empty()?0:int(std::count(raw.begin(),raw.end(),U'\n')+1);bool seen=false;int gap=0;for(auto c:raw){if(c==U'\n'){++gap;continue;}if(ws(c))continue;if(!seen||gap>=1)++r.stats.paragraphs;seen=true;gap=0;}return r;};
    if(mode==Mode::Off||raw.empty()||raw.size()>=size_t(INT_MAX))return identity();
    if(!supported(raw)){auto l=language(raw);if(l==Lang::English||east(l))return foreignProcess(raw,mode,wantmap,l);return identity(true);}
    auto ls=lines(raw);std::vector<Edit> wrap;
    // First pass: only well evidenced unfinished physical lines. Do not call the old cleaner.
    for(size_t i=1;i<ls.size();++i){auto a=ls[i-1],b=ls[i];if(a.hard||b.hard||nls(raw,a.b,b.a)!=1)continue;V x=part(raw,a),y=part(raw,b);
        if(closed(x)||shift(y)||x.size()<8)continue;
        bool exact=cross(x,y), comma=ends(x,U",")||ends(x,U"،");
        int similar=0;for(size_t j=i>4?i-4:0;j<std::min(ls.size(),i+4);++j)if(!ls[j].hard&&!closed(part(raw,ls[j]))&&std::abs(int(ls[j].b-ls[j].a)-int(x.size()))<=2)++similar;
        bool edgeSpace=(a.b<raw.size()&&(raw[a.b]==U' '||raw[a.b]==U'\t'))||(b.a>0&&(raw[b.a-1]==U' '||raw[b.a-1]==U'\t'));
        size_t neighborCount=0,equal=0,blocks=0;
        for(size_t j=i>18?i-18:0;j+1<std::min(ls.size(),i+18);++j)if(!ls[j].hard&&!ls[j+1].hard&&nls(raw,ls[j].b,ls[j+1].a)==1&&!closed(part(raw,ls[j]))){
            auto w=ls[j].b-ls[j].a;if(w>=18&&std::abs(int(w)-int(x.size()))<=8){++neighborCount;equal+=w==x.size();if(j==0||nls(raw,ls[j-1].b,ls[j].a)>=2)++blocks;}}
        bool ragged=neighborCount>=size_t(mode==Mode::Smart?6:4)&&equal*2<neighborCount&&blocks>=2&&lex(lastword(x))&&lex(firstword(y));
        if(exact||(comma&&x.size()>=16)||(similar>=2&&edgeSpace)||ragged){wrap.push_back({a.b,b.a,exact?U"":U" "});}
    }
    auto stage=apply(raw,wrap,wantmap);if(stage.stats.rejected)return identity(false,true);
    const U& s=stage.text;ls=lines(s);std::vector<Edit> edits;
    for(size_t i=1;i<ls.size();++i)if(!closed(part(s,ls[i-1]))&&nls(s,ls[i-1].b,ls[i].a)==1)ls[i].hard=true;
    // Sustained homogeneous physical runs. Smart mode needs stronger evidence than Full.
    size_t mixedScanned=0;
    for(size_t a=0;a<ls.size();){
        if(ls[a].hard||ls[a].sentences<1||!closed(part(s,ls[a]))){++a;continue;}
        // Irregular mixed shapes: strong positive evidence is required before
        // touching a heterogeneous region. Preserve existing borders otherwise.
        if(a>=mixedScanned){size_t mixedEnd=a+1;unsigned shapes=1u<<std::min(ls[a].sentences,5);
        while(mixedEnd<ls.size()&&!ls[mixedEnd].hard&&ls[mixedEnd].sentences>=1&&ls[mixedEnd].sentences<=5&&closed(part(s,ls[mixedEnd]))&&nls(s,ls[mixedEnd-1].b,ls[mixedEnd].a)<=2){
            shapes|=1u<<std::min(ls[mixedEnd].sentences,5);++mixedEnd;
        }
        if((shapes&(shapes-1))&&mixedEnd-a>=size_t(mode==Mode::Smart?15:6)&&ls[a].sentences<=5){
            auto u=units(s,ls,a,mixedEnd);size_t displaced=0,strong=0,singles=0;
            for(size_t k=a;k<mixedEnd;++k)singles+=ls[k].sentences==1;
            for(size_t i=1;i<u.size();++i){auto p=u[i-1],q=u[i];V x(s.data()+p.a,p.b-p.a),y(s.data()+q.a,q.b-q.a);
                displaced+=p.line==q.line&&shift(y);
                strong+=p.line!=q.line&&!shift(y)&&(link(y)||overlap(x,y))&&(ls[p.line].sentences==1||ls[q.line].sentences==1);
            }
            if(displaced>=size_t(mode==Mode::Smart?3:2)||((mode==Mode::Smart||((shapes&(shapes-1))&((shapes&(shapes-1))-1)))&&singles*3>=mixedEnd-a&&strong>=size_t(mode==Mode::Smart?7:4))){
                for(size_t i=1;i<u.size();++i){auto p=u[i-1],q=u[i];V x(s.data()+p.a,p.b-p.a),y(s.data()+q.a,q.b-q.a);bool old=p.line!=q.line;
                    auto tx=topic(x),ty=topic(y);bool transition=shift(y),conn=link(y)||overlap(x,y)||(!tx.empty()&&tx==ty);
                    bool join=old&&!transition&&conn&&(displaced>=2||ls[p.line].sentences==1||ls[q.line].sentences==1);
                    bool split=!old&&(transition||(displaced>=2&&!conn&&!tx.empty()&&!ty.empty()&&tx!=ty));
                    if((join||split)&&onlyws(s,p.b,q.a))edits.push_back({p.b,q.a,join?U" ":U"\n\n"});
                    else if(old&&!conn&&nls(s,p.b,q.a)==1&&mode==Mode::Full)edits.push_back({p.b,q.a,U"\n\n"});
                }
                a=mixedEnd;continue;
            }
        }
        mixedScanned=mixedEnd;}
        if(ls[a].sentences>3){
            if(mode==Mode::Full&&ls[a].sentences>=12){auto u=units(s,ls,a,a+1);
                size_t transitions=0;for(size_t i=1;i<u.size();++i)transitions+=shift(V(s.data()+u[i].a,u[i].b-u[i].a));
                auto br=transitions*8<u.size()?contextualBreaks(s,u,Lang::Korean):std::vector<char>{};
                auto confidence=br.empty()?std::vector<double>{}:contextScores(s,u,Lang::Korean);
                for(size_t i=1;i<u.size();++i){auto p=u[i-1],q=u[i];V x(s.data()+p.a,p.b-p.a),y(s.data()+q.a,q.b-q.a);
                    auto tx=topic(x),ty=topic(y);
                    if((!br.empty()?(br[i]&&(confidence[i]>=.8||shift(y))):(shift(y)||(!link(y)&&!overlap(x,y)&&!tx.empty()&&!ty.empty()&&tx!=ty)))&&onlyws(s,p.b,q.a))edits.push_back({p.b,q.a,U"\n\n"});
                }
            }
            ++a;continue;
        }
        size_t b=a+1;int c=ls[a].sentences;
        while(b<ls.size()&&!ls[b].hard&&ls[b].sentences==c&&closed(part(s,ls[b]))&&nls(s,ls[b-1].b,ls[b].a)<=2)++b;
        size_t len=b-a;
        bool dense=len>=size_t(mode==Mode::Smart?15:7);
        // Mixed dialogues may interrupt a long repetitive pattern. Look both ways,
        // stopping at structural barriers, not ordinary quotes.
        if(!dense){
            size_t lo=a,hi=b;
            while(lo>0&&a-lo<26&&!ls[lo-1].barrier&&nls(s,ls[lo-1].b,ls[lo].a)<=2)--lo;
            while(hi<ls.size()&&hi-b<26&&!ls[hi].barrier&&nls(s,ls[hi-1].b,ls[hi].a)<=2)++hi;
            size_t matches=0,prose=0;
            for(size_t k=lo;k<hi;++k)if(!ls[k].hard){++prose;if(ls[k].sentences==c)++matches;}
            dense=matches>=size_t(mode==Mode::Smart?15:12)&&matches*5>=prose*4;
        }
        if(c>1&&dense){
            size_t displaced=0,continuity=0;
            auto test=units(s,ls,a,b);
            for(size_t k=1;k<test.size();++k){auto p=test[k-1],q=test[k];V x(s.data()+p.a,p.b-p.a),y(s.data()+q.a,q.b-q.a);
                if(p.line==q.line&&shift(y))++displaced;
                if(p.line!=q.line&&!shift(y)&&overlap(x,y))++continuity;
            }
            dense=displaced>=size_t(mode==Mode::Smart?3:1)||continuity*3>=len*2;
        }
        if(!dense&&c==1&&len>=4&&mode==Mode::Smart){
            auto u=units(s,ls,a,b);auto scores=contextScores(s,u,Lang::Korean);
            size_t strong=0;for(size_t k=1;k<u.size();++k)strong+=scores[k]<-1.9;
            if(strong>=3&&strong*2>=u.size()-1){
                for(size_t k=1;k<u.size();++k)if(scores[k]<-1.9){auto p=u[k-1],q=u[k];
                    if(onlyws(s,p.b,q.a))edits.push_back({p.b,q.a,U" "});}
                a=b;continue;
            }
        }
        // Full also considers short, single-sentence lines only with explicit continuity.
        if(!dense&&!(mode==Mode::Full&&c==1&&len>=2)){
            if(mode==Mode::Full&&c>=2&&len>=7){bool single=true;for(size_t j=a+1;j<b;++j)single&=nls(s,ls[j-1].b,ls[j].a)==1;
                if(single)for(size_t j=a+1;j<b;++j)edits.push_back({ls[j-1].b,ls[j].a,U"\n\n"});}
            a=b;continue;
        }
        auto us=units(s,ls,a,b);if(us.size()<2){a=b;continue;}
        size_t transitions=0;for(size_t i=1;i<us.size();++i)transitions+=shift(V(s.data()+us[i].a,us[i].b-us[i].a));
        if(dense&&c==1&&transitions*8<us.size()){
            auto br=contextualBreaks(s,us,Lang::Korean);
            for(size_t i=1;i<us.size();++i){auto p=us[i-1],q=us[i];U sep=br[i]?U"\n\n":U" ";if(onlyws(s,p.b,q.a)&&s.compare(p.b,q.a-p.b,sep)!=0)edits.push_back({p.b,q.a,sep});}
            a=b;continue;
        }
        // Boundary scoring with short left/right context, not fixed sentence-count chunks.
        std::vector<double> split(us.size(),0.0);
        for(size_t i=1;i<us.size();++i){auto p=us[i-1],q=us[i];V x(s.data()+p.a,p.b-p.a),y(s.data()+q.a,q.b-q.a);
            bool old=p.line!=q.line;auto tx=topic(x),ty=topic(y);
            double z=old?(dense?0.15:2.0):(dense?-0.7:-4.0);
            if(shift(y))z+=6.0;
            if(!tx.empty()&&!ty.empty())z+=(tx==ty?-3.5:1.8);
            if(link(y)&&!shift(y))z-=dense?2.2:2.8;
            if(overlap(x,y))z-=dense?2.0:3.0;
            else if(i>=2){auto t=us[i-2];if(overlap(V(s.data()+t.a,t.b-t.a),y))z-=0.65;}
            if(!dense&&!old)z=-100;
            split[i]=z;
        }
        // Bounded DP balances boundary evidence and readability; no hard paragraph length target.
        // Short ambiguous runs are never forced into longer paragraphs.
        size_t n=us.size();std::vector<double> dp(n+1,-1e30);std::vector<size_t> prev(n+1);dp[0]=0;
        for(size_t j=1;j<=n;++j){for(size_t i=j;i>0;){--i;if(j-i>10)break;size_t chars=us[j-1].b-us[i].a;
                double val=dp[i]+(i?split[i]:0.0);
                for(size_t k=i+1;k<j;++k)val-=std::max(0.0,split[k])*0.45;
                if(dense){if(chars<50&&j-i==1)val-=0.75;if(chars>265)val-=double(chars-265)*0.016;}
                else if(j-i>1)val-=0.5;
                if(val>dp[j]){dp[j]=val;prev[j]=i;}
            }}
        std::vector<char> br(n,0);for(size_t j=n;j>0;j=prev[j])if(prev[j])br[prev[j]]=1;
        for(size_t i=1;i<n;++i){auto p=us[i-1],q=us[i];bool old=p.line!=q.line;if(!dense&&(!old||split[i]>-0.5)){
                // Full normalizes single newlines at completed sentence boundaries
                // only in a run whose physical separators are all single newlines.
                bool singleRun=c==1&&len>=7;
                for(size_t k=a+1;k<b&&singleRun;++k)singleRun=nls(s,ls[k-1].b,ls[k].a)==1;
                if(mode==Mode::Full&&singleRun&&old&&br[i]&&nls(s,p.b,q.a)==1)
                    edits.push_back({p.b,q.a,U"\n\n"});
                continue;
            }
            if(!onlyws(s,p.b,q.a))continue;
            if(!br[i]&&shift(V(s.data()+q.a,q.b-q.a)))continue;
            U sep=br[i]?U"\n\n":U" ";if(s.compare(p.b,q.a-p.b,sep)!=0)edits.push_back({p.b,q.a,sep});
        }
        a=b;
    }
    auto out=apply(s,edits,wantmap);
    if(out.stats.rejected||!invariant(raw,out.text))return identity(false,true);
    if(wantmap){for(int& p:out.map){if(p<0||size_t(p)>stage.map.size())return identity(false,true);p=size_t(p)==stage.map.size()?int(raw.size()):stage.map[p];}
        if(out.map.size()!=out.text.size())return identity(false,true);
        for(size_t i=0;i<out.text.size();++i)if(!ws(out.text[i])&&(out.map[i]<0||size_t(out.map[i])>=raw.size()||raw[out.map[i]]!=out.text[i]))return identity(false,true);
    }
    out.stats.lines=int(std::count(raw.begin(),raw.end(),U'\n')+1);
    out.stats.paragraphs=0;bool text=false;int gap=0;for(auto ch:out.text){if(ch==U'\n'){++gap;continue;}if(ws(ch))continue;if(!text||gap>=1)++out.stats.paragraphs;text=true;gap=0;}
    out.stats.edits=int(edits.size()+wrap.size());out.stats.joined=int(wrap.size());
    return out;
}
// 한 곳만 끊긴 문장을 찾는 함수 (restore_adapter.h가 정리 엔진의 것을 이어 줌. 없으면 쓰지 않음)
using ClauseFinder=std::vector<Edit>(*)(const U&);
inline ClauseFinder clauseFinder=nullptr;
inline ClauseFinder additionalClauseFinder=nullptr;
inline Result processSection(const U& raw,Mode mode,bool wantmap=true){
    if(mode==Mode::Off||raw.empty()||raw.size()>=size_t(INT_MAX))return processSectionCore(raw,mode,wantmap);
    auto edits=physicalWrapEdits(raw,mode,language(raw));
    Result stage;
    if(!edits.empty())stage=apply(raw,edits,wantmap);
    const U& source=edits.empty()?raw:stage.text;
    // Repair clearly interrupted syntax even across arbitrary blank gaps.
    // Do this before paragraph classification; retain the original index map.
    auto candidates=continuation_repair::find(source,true);
    std::vector<Edit> joins;for(auto g:candidates)joins.push_back({g.a,g.b,U" "});
    if(clauseFinder){
        auto more=clauseFinder(source);
        if(!more.empty()){
            joins.insert(joins.end(),more.begin(),more.end());
            std::stable_sort(joins.begin(),joins.end(),[](const Edit&a,const Edit&b){return a.a<b.a;});
            joins.erase(std::unique(joins.begin(),joins.end(),[](const Edit&a,const Edit&b){return a.a==b.a;}),joins.end());
        }
    }
    // Uniformly destroyed rows can carry no reliable paragraph-gap evidence.
    // Normalize only homogeneous runs with repeated syntax joins, or sustained
    // completed single-sentence rows separated by repeated oversized gaps.
    const auto joinedCount=joins.size();
    if(joinedCount>=3||source.find(U"\n\n\n")!=U::npos){
    auto physical=polishRows(source);
    if(physical.size()>=8){
        int gap=nls(source,physical[0].y,physical[1].x);bool uniform=gap>=1;
        size_t prose=0,closedRows=0;
        auto chapter=chapseries::detect(source);
        for(size_t i=0;i<physical.size();++i){
            auto r=physical[i];V t(source.data()+r.x,r.y-r.x);
            if(i&&nls(source,physical[i-1].y,r.x)!=gap)uniform=false;
            if(polishPlain(t)&&!special(t,chapter)&&t.find_first_of(U"\"“”‘’「」『』")==V::npos){++prose;closedRows+=closed(t);}
        }
        bool flatten=uniform&&prose*5>=physical.size()*4&&
            (joins.size()>=3||(gap>=3&&closedRows==physical.size()&&physical.size()>=size_t(mode==Mode::Smart?15:7)));
        if(flatten&&gap!=2){
            size_t count=joins.size(),j=0;
            for(size_t i=1;i<physical.size();++i){
                auto a=physical[i-1],b=physical[i];
                while(j<count&&joins[j].a<a.y)++j;
                if(j<count&&joins[j].a==a.y)continue;
                joins.push_back({a.y,b.x,U"\n\n"});
            }
            std::sort(joins.begin(),joins.end(),[](const Edit&a,const Edit&b){return a.a<b.a;});
        }
    }
    }

    Result joined;
    if(!joins.empty())joined=apply(source,joins,wantmap);
    auto out=processSectionCore(joins.empty()?source:joined.text,mode,wantmap);
    if(out.stats.rejected)return apply(raw,{},wantmap);
    auto stats=out.stats;
    if(!joins.empty()){
        out=remapRecoveryStage(std::move(out),joined,source,wantmap);
        if(out.stats.rejected)return apply(raw,{},wantmap);
    }
    if(!edits.empty()){
        out=remapRecoveryStage(std::move(out),stage,raw,wantmap);
        if(out.stats.rejected)return apply(raw,{},wantmap);
    }
    out.stats=stats;
    out.stats.edits+=int(edits.size()+joins.size());out.stats.joined+=int(edits.size()+joinedCount);
    out.stats.lines=int(std::count(raw.begin(),raw.end(),U'\n')+1);
    return out;
}
inline Result processOnceBase(const U& raw,Mode mode,bool wantmap=true){
    if(mode==Mode::Off||raw.empty()||raw.size()>=size_t(INT_MAX))return processSection(raw,mode,wantmap);
    // Separate mixed-language scenes on explicit large gaps; retain exact
    // gap (including CRLF and spaces), and offset the position map.
    std::vector<std::pair<size_t,size_t>> gaps;
    for(size_t i=0;i<raw.size();){if(!ws(raw[i])){++i;continue;}size_t a=i;int n=0;
        while(i<raw.size()&&ws(raw[i]))n+=raw[i++]==U'\n';
        if(n>=3&&a>0&&i<raw.size())gaps.push_back({a,i});
    }
    if(gaps.empty()||legacyFixedWidthDocument(raw))return processSection(raw,mode,wantmap);
    // Do not split a continuous quotation or change the behavior of same-language
    // prose across scene separators: only separate confidently different scripts.
    bool diverse=false;Lang last=Lang::Unknown;size_t p=0;
    for(size_t k=0;k<=gaps.size();++k){size_t b=k<gaps.size()?gaps[k].first:raw.size();Lang l=language(V(raw).substr(p,b-p));
        if(last!=Lang::Unknown&&l!=Lang::Unknown&&l!=last)diverse=true;
        if(l!=Lang::Unknown)last=l;if(k<gaps.size())p=gaps[k].second;
    }
    if(!diverse)return processSection(raw,mode,wantmap);
    // Unbalanced quotations are deliberately left to the original protective parser.
    size_t straight=0;int balance=0;for(auto ch:raw){straight+=ch==U'"';if(ch==U'“'||ch==U'「'||ch==U'『')++balance;else if(ch==U'”'||ch==U'」'||ch==U'』')--balance;}
    if((straight%2)||balance)return processSection(raw,mode,wantmap);
    Result out;out.text.reserve(raw.size());if(wantmap)out.map.reserve(raw.size());p=0;
    for(size_t k=0;k<=gaps.size();++k){
        size_t b=k<gaps.size()?gaps[k].first:raw.size();auto r=processSection(raw.substr(p,b-p),mode,wantmap);
        out.text+=r.text;if(wantmap)for(int x:r.map)out.map.push_back(x+int(p));
        out.stats.edits+=r.stats.edits;out.stats.joined+=r.stats.joined;out.stats.unsupported|=r.stats.unsupported;out.stats.rejected|=r.stats.rejected;
        if(k<gaps.size()){auto g=gaps[k];out.text.append(raw,g.first,g.second-g.first);if(wantmap)for(size_t i=g.first;i<g.second;++i)out.map.push_back(int(i));p=g.second;}
    }
    out.stats.lines=int(std::count(raw.begin(),raw.end(),U'\n')+1);
    if(!invariant(raw,out.text)){out=apply(raw,{},wantmap);out.stats.rejected=true;}
    return out;
}

// Keep original physical evidence until recovery. Detached wrappers and
// safe horizontal whitespace are polished afterward.
inline Result processOnce(const U& raw,Mode mode,bool wantmap=true){
    if(mode==Mode::Off||raw.empty()||raw.size()>=size_t(INT_MAX))return processOnceBase(raw,mode,wantmap);
    std::vector<Edit> chars;
    for(auto g:continuation_repair::characterRows(raw))chars.push_back({g.a,g.b,U""});
    for(auto g:continuation_repair::characterSentenceRows(raw))chars.push_back({g.a,g.b,U""});
    // Legacy byte-width needs the original rows for its established detector.
    if(!legacyFixedWidthDocument(raw)){
        auto shortRows=continuation_repair::fixedShortRows(raw);
        for(auto g:shortRows)chars.push_back({g.a,g.b,U""});
    }
    std::sort(chars.begin(),chars.end(),[](const Edit&a,const Edit&b){return a.a<b.a;});
    std::vector<Edit> safe;for(auto e:chars)if(safe.empty()||safe.back().b<=e.a)safe.push_back(e);chars.swap(safe);
    Result out;
    if(chars.empty())out=processOnceBase(raw,mode,wantmap);
    else{
        auto stage=apply(raw,chars,wantmap);
        out=processOnceBase(stage.text,mode,wantmap);
        auto stats=out.stats;
        out=remapRecoveryStage(std::move(out),stage,raw,wantmap);
        if(!out.stats.rejected){out.stats=stats;out.stats.edits+=int(chars.size());out.stats.joined+=int(chars.size());}
    }
    if(out.stats.rejected)return out;
    // Physical width detection must see the original line layout; do detached
    // repairs only after it has completed so one repaired line cannot weaken
    // the measured wrap evidence of nearby dialogue.
    auto pre=detachedRecoveryEdits(out.text);
    if(!pre.empty()){
        auto old=out.stats;
        auto fixed=remapRecoveryStage(apply(out.text,pre,wantmap),out,raw,wantmap);
        if(fixed.stats.rejected)return fixed;
        fixed.stats=old;fixed.stats.edits+=int(pre.size());fixed.stats.joined+=int(pre.size());
        out=std::move(fixed);
    }
    auto post=recoveryPolishEdits(out.text);
    if(!post.empty()){
        auto old=out.stats;
        auto polished=remapRecoveryStage(apply(out.text,post,wantmap),out,raw,wantmap);
        if(polished.stats.rejected)return polished;
        polished.stats=old;polished.stats.edits+=int(post.size());
        out=std::move(polished);
    }
    out.stats.lines=int(std::count(raw.begin(),raw.end(),U'\n')+1);
    return out;
}

// Verify every pass against the last accepted text and preserve its mapping.
 // A convergence limit is a latency guard, not a reason to discard valid work.
inline Result processEstablished(const U& raw,Mode mode,bool wantmap=true){
    auto accepted=processOnce(raw,mode,wantmap);
    if(mode==Mode::Off||accepted.stats.rejected||accepted.text==raw)return accepted;
    for(int pass=1;pass<6;++pass){
        auto next=processOnce(accepted.text,mode,wantmap);
        if(next.stats.rejected||next.text==accepted.text||!invariant(raw,next.text))break;
        auto stats=next.stats;
        next=remapRecoveryStage(std::move(next),accepted,raw,wantmap);
        if(next.stats.rejected)break;
        next.stats=stats;
        next.stats.edits+=accepted.stats.edits;next.stats.joined+=accepted.stats.joined;
        next.stats.lines=accepted.stats.lines;next.stats.unsupported|=accepted.stats.unsupported;
        accepted=std::move(next);
    }
    return accepted;
}

// Independent recovery engine's final boundary pass. The existing paragraph
// reconstruction and convergence are complete before these additional edges
// are applied, so new syntax evidence cannot reclassify unrelated paragraphs.
inline Result applyAdditionalEdges(const U& raw,Result accepted,const std::vector<Edit>& candidates){
    if(candidates.empty()||accepted.stats.rejected||accepted.map.size()!=accepted.text.size())return accepted;
    std::vector<Edit> edits;size_t k=0;
    for(size_t i=0;i<accepted.text.size()&&k<candidates.size();++i){
        if(accepted.map[i]<0)continue;
        size_t pos=size_t(accepted.map[i]);
        while(k<candidates.size()&&candidates[k].a-1<pos)++k;
        if(k==candidates.size())break;
        const auto& g=candidates[k];
        if(g.a-1!=pos||accepted.text[i]!=raw[pos])continue;
        size_t j=i+1;while(j<accepted.text.size()&&ws(accepted.text[j]))++j;
        if(j>i+1&&j<accepted.text.size()&&accepted.map[j]==int(g.b)&&accepted.text[j]==raw[g.b]&&
           accepted.text.compare(i+1,j-i-1,g.replacement)!=0&&
           (!g.breakOnly||g.replacement!=U""||accepted.text.find(U'\n',i+1)<j))
            edits.push_back({i+1,j,g.replacement});
        ++k;
    }
    if(!edits.empty()){
        auto stats=accepted.stats;
        // The selected reference may already have normalized non-ASCII spaces.
        // Compare this whitespace-only edit to the accepted result, not the
        // pre-normalization input; exact original coordinates were checked above.
        auto fixed=remapRecoveryStage(apply(accepted.text,edits,true),accepted,accepted.text,true);
        if(!fixed.stats.rejected){
            fixed.stats=stats;fixed.stats.edits+=int(edits.size());fixed.stats.joined+=int(edits.size());
            accepted=std::move(fixed);
        }
    }
    return accepted;
}
inline Result process(const U& raw,Mode mode,bool wantmap=true){
    auto candidates=mode!=Mode::Off&&additionalClauseFinder&&raw.size()<size_t(INT_MAX)
        ?additionalClauseFinder(raw):std::vector<Edit>{};
    if(candidates.empty())return processEstablished(raw,mode,wantmap);
    auto accepted=applyAdditionalEdges(raw,processEstablished(raw,mode,true),candidates);
    if(!wantmap)accepted.map.clear();
    return accepted;
}

}


