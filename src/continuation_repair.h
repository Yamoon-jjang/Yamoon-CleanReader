#pragma once
// Shared, pure evidence-only whitespace candidates. No engine calls or settings.
// Only clear Korean prose continuations; structural and uncertain rows remain intact.
#include <string>
#include <string_view>
#include <vector>
#include <algorithm>
#include "chapter_series.h"
namespace continuation_repair {
using U=std::u32string; using V=std::u32string_view;
struct Gap {size_t a,b;};
struct Row {size_t a,x,y,b;int ko,spaces;};
inline bool ws(char32_t c){return c==U' '||c==U'\t'||c==U'\r'||c==U'\n';}
inline bool hg(char32_t c){return c>=0xac00&&c<=0xd7a3;}
inline bool ends(V a,V b){return a.size()>=b.size()&&a.substr(a.size()-b.size())==b;}
inline bool starts(V a,V b){return a.size()>=b.size()&&a.substr(0,b.size())==b;}
inline bool anyEnd(V a,std::initializer_list<V> xs){for(V x:xs)if(ends(a,x))return true;return false;}
inline bool anyStart(V a,std::initializer_list<V> xs){for(V x:xs)if(starts(a,x))return true;return false;}
inline bool terminal(V t){
 while(!t.empty()&&V(U"\"'”’」』）)]】").find(t.back())!=V::npos)t.remove_suffix(1);
 return !t.empty()&&anyEnd(t,{U".",U"!",U"?",U"…",U"。",U"！",U"？",U"⋯"});
}
inline bool structural(V t,const chapseries::Series& series){
 if(t.empty())return true;
 // 값싼 검사를 먼저 하고 글 전체 회차 모양 확인은 마지막에 (결과 같음)
 if(anyStart(t,{U"제목",U"목차",U"프롤로그",U"에필로그",U"작가의 말",U"후기",U"외전",U"Chapter",U"제 ",U"※",U"◆",U"■",U"●",U"★",U"- ",U"* ",U"• ",U"[",U"【",U"{",U"<",U"#",U"http",U"www."}))return true;
 if(t.find_first_of(U"\t|=<>\\\u200b\u200c\u200d\ufeff")!=V::npos)return true;
 auto col=t.find_first_of(U":：");if(col!=V::npos&&col<16)return true;
 size_t k=t.front()==U'제'?1:0;while(k<t.size()&&t[k]==U' ')++k;size_t a=k;
 while(k<t.size()&&t[k]>=U'0'&&t[k]<=U'9')++k;
 if(k>a&&k<t.size()&&V(U"화장편권회.:)").find(t[k])!=V::npos)return true;
 U line(t);return series.match(line)||chapseries::endMarker(line);
}
inline bool shift(V t){return anyStart(t,{U"한편 ",U"그 시각 ",U"다음 날 ",U"이튿날 ",U"며칠 후 ",U"며칠 뒤 ",U"그로부터 ",U"그날 밤 ",U"반면 "});}
inline bool quoteStart(V t){return !t.empty()&&V(U"\"'“‘「『").find(t.front())!=V::npos;}
inline bool quoteEnd(V t){return !t.empty()&&V(U"\"'”’」』").find(t.back())!=V::npos;}
inline bool apostrophe(V t,size_t j){auto letter=[](char32_t c){return (c>=U'a'&&c<=U'z')||(c>=U'A'&&c<=U'Z')||(c>=U'0'&&c<=U'9');};
 return j>0&&j+1<t.size()&&letter(t[j-1])&&letter(t[j+1]);}
inline bool quoteScan(V t,U& stack){
 for(size_t j=0;j<t.size();++j){auto c=t[j];
  if((c==U'\''||c==U'’')&&apostrophe(t,j))continue;
  if((c==U'\''||c==U'’')&&(stack.empty()||stack.back()!=c)&&j>0&&
     ((t[j-1]>=U'a'&&t[j-1]<=U'z')||(t[j-1]>=U'A'&&t[j-1]<=U'Z'))&&
     (j+1==t.size()||ws(t[j+1])))continue;
  if(!stack.empty()&&stack.back()==c){stack.pop_back();continue;}
  auto n=V(U"\"'“‘「『").find(c);
  if(n!=V::npos){if(stack.size()>=8)return false;stack+=V(U"\"'”’」』")[n];}
  else if(V(U"”’」』").find(c)!=V::npos)return false;
 }return true;
}
// Pure physical evidence shared by both engines. Does not inspect options
// or perform sentence/paragraph decisions. Only delete proved line separators.
inline bool fragmentEast(char32_t c){return (c>=0x3040&&c<=0x30ff)||(c>=0x3400&&c<=0x9fff)||(c>=0x20000&&c<=0x2fa1f);}
inline bool fragmentLetter(char32_t c){return hg(c)||fragmentEast(c)||(c>=U'A'&&c<=U'Z')||(c>=U'a'&&c<=U'z');}
inline std::vector<Gap> characterRows(const U& raw){
    struct Row{size_t a,b;};
    std::vector<Row> run;std::vector<Gap> edits;
    auto flush=[&](){
        size_t letters=0,spaces=0,east=0,ends=0;
        for(auto l:run){auto ch=raw[l.a];letters+=fragmentLetter(ch);east+=fragmentEast(ch);spaces+=ch==U' ';
            ends+=V(U".!?。！？…").find(ch)!=V::npos;}
        if(run.size()>=24&&letters*100>=run.size()*58&&ends>=1&&
            (spaces>=3||east*100>=letters*70)){
            for(size_t i=1;i<run.size();++i)edits.push_back({run[i-1].b,run[i].a});
        }
        run.clear();
    };
    for(size_t a=0;a<raw.size();){
        size_t next=raw.find(U'\n',a);if(next==U::npos)next=raw.size();
        size_t b=next;if(b>a&&raw[b-1]==U'\r')--b;
        if(b-a==1&&raw[a]!=U'\t'&&raw[a]!=U'\r')run.push_back({a,b});
        else flush();
        a=next==raw.size()?next:next+1;
    }
    flush();return edits;
}
// Character-per-row corruption can be interrupted by blank rows or a short
// sentence. Evaluate a local stream instead of pooling unrelated nearby
// decorative rows into one giant ratio. Retain literal space rows (words)
// and every invisible character. Real gaps after sentence endings survive.
struct CharEdge {size_t a,b;bool space;};
inline std::vector<CharEdge> characterSentenceEdgesImpl(const U& raw,bool withDigits){
    struct CRow{size_t a,b,x;char32_t c;};
    std::vector<CRow> run;std::vector<CharEdge> edits;
    auto east=[](char32_t c){return fragmentEast(c);};
    auto digit=[](char32_t c){return (c>=U'0'&&c<=U'9')||(c>=U'０'&&c<=U'９');};
    auto mark=[](char32_t c){return V(U"。！？、，；：.!?,;:…⋯？！「」『』（）《》〈〉〔〕【】“”‘’<>").find(c)!=V::npos;};
    auto term=[](char32_t c){return V(U"。！？.!?").find(c)!=V::npos;};
    auto close=[](char32_t c){return V(U"」』）》〉〕】”’>").find(c)!=V::npos;};
    auto invisible=[](char32_t c){return (c>=0x200b&&c<=0x200f)||c==0xad||c==0xfeff||c==0x2060||
        (c>=0x2061&&c<=0x2064)||(c>=0xfe00&&c<=0xfe0f);};
    auto flush=[&](){
        while(!run.empty()&&run.back().c==U' ')run.pop_back();
        size_t letters=0,asian=0,spaces=0,ends=0,adjacent=0,digits=0;
        for(size_t i=0;i<run.size();++i){
            auto c=run[i].c;letters+=fragmentLetter(c);asian+=east(c);spaces+=c==U' ';ends+=term(c);digits+=digit(c);
            if(i&&std::count(raw.begin()+run[i-1].b,raw.begin()+run[i].a,U'\n')==1)++adjacent;
        }
        bool cjk=asian>=5&&asian*100>=run.size()*65&&ends>=1&&(adjacent>=4||ends>=2);
        bool spaced=(digits==0||(asian>=5&&digits*10<=run.size()))&&letters>=15&&letters*100>=run.size()*62&&spaces>=2&&ends>=1&&adjacent>=6;
        // A short bracketed East Asian word/title, cut into glyph rows.
        // Do not interpret angle-bracket markup or mathematical lists as prose.
        bool wrapped=run.size()>=4&&run.size()<=18&&asian+2==run.size()&&
            ((run.front().c==U'<'&&run.back().c==U'>')||(run.front().c==U'《'&&run.back().c==U'》')||
             (run.front().c==U'〈'&&run.back().c==U'〉')||(run.front().c==U'（'&&run.back().c==U'）')||
             (run.front().c==U'〔'&&run.back().c==U'〕')||(run.front().c==U'【'&&run.back().c==U'】'))&&
            adjacent+1==run.size();
        if(cjk||spaced||wrapped){
            for(size_t i=1;i<run.size();++i){
                const auto &a=run[i-1];
                if(a.c==U' ')continue;
                bool space=run[i].c==U' ';
                if(space&&i+1==run.size())continue;
                size_t k=i+(space?1:0);const auto& b=run[k];
                int nl=int(std::count(raw.begin()+a.x+1,raw.begin()+b.x,U'\n'));
                if(nl>(space?2:1)&&(term(a.c)||close(a.c))&&!close(b.c))continue;
                edits.push_back({a.x+1,b.x,space});i=k;
            }
        }
        run.clear();
    };
    int spaceStreak=0;
    for(size_t a=0;a<raw.size();){
        size_t n=raw.find(U'\n',a);if(n==U::npos)n=raw.size();
        size_t b=n;if(b>a&&raw[b-1]==U'\r')--b;
        size_t x=a,y=b;while(x<y&&invisible(raw[x]))++x;while(y>x&&invisible(raw[y-1]))--y;
        if(x==y){if(!run.empty()&&std::count(raw.begin()+run.back().b,raw.begin()+n,U'\n')>=3){flush();spaceStreak=0;}}
        else if(y-x==1&&(fragmentLetter(raw[x])||mark(raw[x])||(withDigits&&digit(raw[x]))||raw[x]==U' ')){
            if(raw[x]==U' '&&(run.empty()||++spaceStreak>1)){flush();spaceStreak=0;}
            else {if(raw[x]!=U' ')spaceStreak=0;run.push_back({a,b,x,raw[x]});}
        }else {flush();spaceStreak=0;}
        a=n==raw.size()?n:n+1;
    }
    flush();return edits;
}
// Keep every established glyph edge when the additional numeric-aware scan
// changes the extent of a run. It may add evidence, never replace old edges.
inline std::vector<CharEdge> characterSentenceEdges(const U& raw){
    auto out=characterSentenceEdgesImpl(raw,false);
    auto extra=characterSentenceEdgesImpl(raw,true);
    out.insert(out.end(),extra.begin(),extra.end());
    std::stable_sort(out.begin(),out.end(),[](const auto& a,const auto& b){return a.a<b.a;});
    out.erase(std::unique(out.begin(),out.end(),[](const auto& a,const auto& b){return a.a==b.a;}),out.end());
    return out;
}
// Recovery preflight uses deletions only. Keep the actual space row and any
// invisible markers; the general engine instead consumes the mapped edges.
inline std::vector<Gap> characterSentenceRows(const U& raw){
    std::vector<Gap> out;
    for(auto e:characterSentenceEdges(raw)){
        size_t keep=e.b;if(e.space)for(size_t i=e.a;i<e.b;++i)if(raw[i]==U' '){keep=i;break;}
        for(size_t p=e.a;p<e.b;){
            if(!ws(raw[p])||p==keep){++p;continue;}
            size_t q=p+1;while(q<e.b&&q!=keep&&ws(raw[q]))++q;
            out.push_back({p,q});p=q;
        }
    }
    return out;
}
inline std::vector<Gap> fixedShortRows(const U& raw){
    struct R{size_t a,b;};
    std::vector<R> rows;std::vector<Gap> edits;
    auto series=chapseries::detect(raw);
    for(size_t a=0;a<raw.size();){
        size_t next=raw.find(U'\n',a);if(next==U::npos)next=raw.size();
        size_t b=next;if(b>a&&raw[b-1]==U'\r')--b;
        bool any=false;for(size_t k=a;k<b;++k)any|=!ws(raw[k]);
        if(any)rows.push_back({a,b});
        a=next==raw.size()?next:next+1;
    }
    auto gap=[&](size_t i){size_t n=0;for(size_t k=rows[i-1].b;k<rows[i].a;++k)n+=raw[k]==U'\n';return n;};
    auto t=[&](size_t i){return V(raw).substr(rows[i].a,rows[i].b-rows[i].a);};
    auto stripped=[](V v){while(!v.empty()&&ws(v.front()))v.remove_prefix(1);while(!v.empty()&&ws(v.back()))v.remove_suffix(1);return v;};
    for(size_t a=0;a+3<rows.size();){
        size_t w=t(a).size(),g=gap(a+1),b=a+1;
        if(w<12||w>32||g<1||g>2){++a;continue;}
        while(b<rows.size()&&t(b).size()==w&&gap(b)==g&&b-a<80)++b;
        // Three or more full rows followed by a shorter completed tail.
        if(b-a<3||b>=rows.size()||gap(b)!=g||t(b).size()>=w||!terminal(stripped(t(b)))){++a;continue;}
        size_t letters=0,east=0,chars=0,edgeSpaces=0,unfinished=0;bool safe=true;
        for(size_t j=a;j<=b;++j){V q=t(j),v=stripped(q);if(v.empty()||q.find_first_of(U"\t|=<>\\")!=V::npos||series.match(U(v))||
            (j==a&&structural(v,series))||q.size()-v.size()>2||anyStart(v,{U"※",U"◆",U"■",U"***",U"http",U"www."})){safe=false;break;}
            // Do not flatten list/scene headings or independent dialogue runs.
            if(j>a&&j<b&&terminal(stripped(t(j-1)))&&quoteStart(v)){safe=false;break;}
            for(auto c:q){letters+=fragmentLetter(c);east+=fragmentEast(c);++chars;}
            if(j<b){edgeSpaces+=q.back()==U' '||t(j+1).front()==U' ';unfinished+=!terminal(v);}
        }
        if(safe&&letters*100>=chars*65&&unfinished*3>=(b-a)*2&&(edgeSpaces>=1||east*100>=letters*80)){
            for(size_t j=a+1;j<=b;++j)edits.push_back({rows[j-1].b,rows[j].a});
            a=b+1;
        }else ++a;
    }
    return edits;
}
inline bool grammatical(V t,V next){
 if(t.empty()||next.empty()||terminal(t))return false;
 if(anyEnd(t,{U",",U"，",U"、"}))return true;
 // Do not regard a bare Korean final syllable as evidence unless the row
 // contains several words. Strong inflections and particles at its edge.
 size_t a=t.size();while(a&&hg(t[a-1]))--a;V w=t.substr(a);
 if(w.empty())return anyEnd(t,{U")",U"）"})&&anyStart(next,{U"사람으로",U"출신으로",U"에서 ",U"의 ",U"은 ",U"는 "});
 if(anyEnd(w,{U"하면서",U"하였으며",U"지만",U"으며",U"으로",U"에게",U"에서",U"까지",U"처럼",U"보다",U"은후",U"은 후",U"한후",U"한 후",U"한테",U"하고",U"라고",U"이러한",U"그러한",U"위한",U"대한",U"강한",U"있는",U"없는",U"라는",U"했던",U"하는",U"된",U"진"}))return true;
 if(w==U"큰"||w==U"작은"||w==U"새로운"||w==U"낡은"||w==U"어떤")return true;
 if(w.size()>=2&&anyEnd(w,{U"의",U"과",U"와",U"을",U"를",U"에",U"로",U"고",U"며",U"한"}))return true;
 return w==U"의"&&a>0&&V(U")）").find(t[a-1])!=V::npos;
}
inline bool auxiliary(V x,V y){
    return anyEnd(x,{U"만져",U"살펴",U"잡아",U"열어",U"들어",U"먹어",U"읽어",U"물어",U"찾아",U"말해",U"생각해",U"느껴",U"들여다",U"확인해",U"다가가",U"나서"})&&
        (y==U"보았다."||y==U"봤다."||y==U"보기로 했다."||y==U"보았다가"||y==U"보려고 했다."||y==U"보았다!"||y==U"보았다?");
}
inline std::vector<Gap> find(const U& s,bool includeSingle){
 std::vector<Row> rows;auto series=chapseries::detect(s);
 for(size_t a=0;a<s.size();){size_t b=s.find(U'\n',a);if(b==U::npos)b=s.size();size_t x=a,y=b;while(x<y&&ws(s[x]))++x;while(y>x&&ws(s[y-1]))--y;
  if(x<y){int ko=0,sp=0;for(size_t j=x;j<y;++j){ko+=hg(s[j]);sp+=s[j]==U' '&&(j==x||s[j-1]!=U' ');}rows.push_back({a,x,y,b,ko,sp});}a=b==s.size()?b:b+1;}
 auto text=[&](size_t i){return V(s).substr(rows[i].x,rows[i].y-rows[i].x);};
 std::vector<char> candidate(rows.size()),openQuote(rows.size()),validQuote(rows.size());
 for(size_t i=0;i+1<rows.size();++i){
  auto a=rows[i],b=rows[i+1];V x=text(i),y=text(i+1);
  bool aux=auxiliary(x,y);
  if(a.ko<12||a.spaces<3||(b.ko<4&&!aux)||a.x-a.a>=2||b.x-b.a>=2||structural(x,series)||structural(y,series)||shift(y)||quoteStart(y)||quoteEnd(x)||terminal(x))continue;
  if(aux)candidate[i]=3;
  else if(grammatical(x,y))candidate[i]=1;
  else if(a.ko>=20&&anyEnd(x,{U"가",U"이",U"은",U"는"})&&terminal(y))candidate[i]=2;
 }
 // Matched multiline quotation only; never join two separately quoted rows.
 for(size_t i=0;i<rows.size();++i){
  V x=text(i);if(!quoteStart(x)||structural(x,series))continue;U stack;
  if(!quoteScan(x,stack)||stack.empty())continue;
  size_t end=i;for(size_t j=i+1;j<rows.size()&&j<=i+12;++j){
   if(structural(text(j),series)||quoteStart(text(j))||!quoteScan(text(j),stack))break;
   if(stack.empty()){end=j;break;}
  }
  if(end>i){for(size_t j=i;j<end;++j){openQuote[j]=1;validQuote[j]=1;}i=end;}
 }
 std::vector<Gap> out;
 for(size_t i=0;i+1<rows.size();++i){
  if(!candidate[i])continue;auto a=rows[i],b=rows[i+1];V x=text(i),y=text(i+1);
  bool blank=false;int n=0;for(size_t j=a.y;j<b.x;++j)if(s[j]==U'\n')++n;blank=n>1;
  if(!blank&&!includeSingle){
      bool localGap=false;for(size_t j=i>6?i-6:0;j+1<rows.size()&&j<=i+6;++j)if(candidate[j]){
          int g=0;for(size_t k=rows[j].y;k<rows[j+1].x;++k)g+=s[k]==U'\n';
          if(g>1){localGap=true;break;}
      }
      if(!localGap)continue;
  }
  if(quoteStart(x)&&!validQuote[i]){U stack;if(!quoteScan(x,stack)||!stack.empty())continue;}
  // More than one nearby syntactic continuation, original trailing space
  // or a sufficiently long prose clause ending in a clear dependency.
  int nearby=0;for(size_t j=i>6?i-6:0;j<std::min(rows.size(),i+7);++j)nearby+=candidate[j];
  bool strong=a.ko>=22&&a.spaces>=5&&b.ko>=5&&(terminal(y)||grammatical(y,i+2<rows.size()?text(i+2):V{}));
  if(nearby<2&&!strong&&!openQuote[i]&&candidate[i]!=3)continue;
  if(candidate[i]==2&&(nearby<3||(!blank&&!includeSingle&&a.y==a.b)))continue;
  out.push_back({a.y,b.x});
 }
 return out;
}
}

