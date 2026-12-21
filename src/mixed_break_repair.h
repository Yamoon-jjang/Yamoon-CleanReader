// 줄바꿈과 빈 줄이 불규칙하게 섞여 문장 중간이 끊긴 글을 잇는 보조 판정.
// 앞 줄이 문장 중간이라는 증거가 주변에 여러 개 모였을 때만 이음. 제목·목록·표·시와 끝난 문장은 그대로 둠.
// 공백만 바꾸고 글자(보이지 않는 글자 포함)는 지우지 않음.
#pragma once
#include "continuation_repair.h"
namespace mixed_break {
using U=std::u32string; using V=std::u32string_view; using Gap=continuation_repair::Gap;
struct Edit {size_t a,b;U sep;bool exact=false;bool breakOnly=false;};
inline bool in(char32_t c,V s){return s.find(c)!=V::npos;}
inline bool ws(char32_t c){return c==U' '||c==U'\t'||c==U'\r'||c==U'\n'||c==0x3000||c==0xa0;}
inline bool zw(char32_t c){return (c>=0x200b&&c<=0x200f)||c==0x2060||c==0xfeff||c==0xad;}
inline bool hg(char32_t c){return continuation_repair::hg(c);}
inline bool east(char32_t c){return continuation_repair::fragmentEast(c);}
inline bool lat(char32_t c){return (c>=U'a'&&c<=U'z')||(c>=U'A'&&c<=U'Z')||(c>=0xc0&&c<=0x24f&&c!=0xd7&&c!=0xf7);}
inline bool dig(char32_t c){return c>=U'0'&&c<=U'9';}
inline bool letter(char32_t c){return hg(c)||east(c)||lat(c);}
inline bool term(char32_t c){return in(c,U".!?。！？");}

// 한 글자씩 줄이 바뀐 구간: 사이의 빈 줄은 문단 경계로 남기고 붙어 있는 줄만 이음
inline std::vector<Gap> characterRuns(const U& s){
    struct L{size_t a,b;bool one,empty;};
    std::vector<L> v;std::vector<Gap> out;
    for(size_t a=0;a<=s.size();){size_t n=s.find(U'\n',a);if(n==U::npos)n=s.size();size_t b=n;if(b>a&&s[b-1]==U'\r')--b;
        v.push_back({a,b,b-a==1&&s[a]!=U'\t'&&s[a]!=0x3000&&!zw(s[a]),b==a});a=n+1;}
    for(size_t i=0;i<v.size();){
        if(!v[i].one){++i;continue;}
        size_t last=i,blank=0,ones=0,let=0,ea=0,sp=0,end=0;
        for(size_t j=i;j<v.size();++j){
            if(v[j].empty){if(++blank>5)break;continue;}
            if(!v[j].one)break;
            blank=0;last=j;char32_t c=s[v[j].a];++ones;let+=letter(c);ea+=east(c);sp+=c==U' ';end+=term(c);
        }
        if(ones>=12&&let*100>=ones*58&&end&&(sp>=2||ea*100>=let*70))
            for(size_t j=i+1;j<=last;++j)if(v[j].one&&v[j-1].one)out.push_back({v[j-1].b,v[j].a});
        i=last+1;
    }
    return out;
}

struct Row {size_t x,y;int lead,trail;bool bar;};
// 목록·표·제목처럼 줄 자체가 한 단위인 줄
inline bool unitRow(V t,const chapseries::Series& series){
    char32_t f=t.front();
    if(!letter(f)&&!dig(f)&&!in(f,U"\"'“‘「『（(《〈〔[£$€±.,。，、？！?!」』”’）)》〉〕】]}｝:;"))return true;
    if(t.find_first_of(U"|=<>\\┃━│─~#")!=V::npos||t.find(U"http")!=V::npos)return true;
    if(continuation_repair::anyStart(t,{U"제목",U"목차",U"프롤로그",U"에필로그",U"작가의 말",U"후기",U"외전",U"Chapter",U"CHAPTER",U"[목록",U"[로그"}))return true;
    auto c=t.find_first_of(U":：");if(c!=V::npos&&c<=4&&!dig(t[c?c-1:0]))return true;
    size_t k=f==U'제'||f==U'第'?1:0;while(k<t.size()&&t[k]==U' ')++k;size_t a=k;
    while(k<t.size()&&(dig(t[k])||(a==1&&in(t[k],U"一二三四五六七八九十百千"))))++k;
    if(k>a&&k<t.size()){
        if(a&&in(t[k],U"화장편권회부章話话回節节卷部"))return true;
        if(!a&&(in(t[k],U"화장권회")||(in(t[k],U".)")&&k+1<t.size()&&ws(t[k+1]))))return true;
    }
    U line(t);return series.match(line)||chapseries::endMarker(line);  // 비싼 확인은 마지막에 (결과 같음)
}
// 마침표 없이 끝난 문장("…했다", "…어요")일 수 있는 줄 끝: 잇지 않음
inline bool finished(V t){
    if(t.size()<2||!hg(t.back())||!hg(t[t.size()-2]))return false;
    char32_t p=t[t.size()-2];int j=int(p-0xac00)%28;
    if(t.back()==U'다')return j==20||j==4||j==17||in(p,U"이하있없같니싶");
    return in(t.back(),U"요죠까");
}
// 줄 안에서 이미 한 문장이 끝나고 새 문장이 시작됨 → 그 줄의 끊긴 꼬리는 본문 문장의 일부
inline bool innerEnd(V t){
    for(size_t i=1;i+1<t.size();++i){
        if(!term(t[i])||dig(t[i-1]))continue;
        size_t j=i+1;while(j<t.size()&&in(t[j],U"\"'”’」』）)"))++j;
        if(j>=t.size())return false;
        if(in(t[i],U"。！？")?letter(t[j])||in(t[j],U"「『（《")||ws(t[j]):ws(t[j])){
            while(j<t.size()&&!letter(t[j])&&!dig(t[j]))++j;
            if(j<t.size())return true;
        }
    }
    return false;
}
template<class Cross,class Alone,class Padded>
inline std::vector<Edit> find(const U& s,Cross cross,Alone alone,Padded padded,bool repeatedAsciiPad=false){
    std::vector<Row> r;std::vector<Edit> out;bool bar=false;
    for(size_t a=0;a<s.size();){
        size_t n=s.find(U'\n',a);if(n==U::npos)n=s.size();size_t x=a,y=n;int l=0,t=0;
        while(x<y&&(ws(s[x])||zw(s[x]))){l+=ws(s[x]);++x;}
        while(y>x&&(ws(s[y-1])||zw(s[y-1]))){t+=ws(s[y-1])&&s[y-1]!=U'\r';--y;}
        if(x<y){r.push_back({x,y,l,t,bar});bar=false;}else if(n>a)bar|=std::any_of(s.begin()+a,s.begin()+n,[](char32_t c){return zw(c);});
        a=n+1;
    }
    if(r.size()<3)return out;
    const size_t N=r.size()-1;
    auto text=[&](size_t i){return V(s).substr(r[i].x,r[i].y-r[i].x);};
    std::vector<int> nl(N);size_t hist[3]={};
    for(size_t i=0;i<N;++i){nl[i]=int(std::count(s.begin()+r[i].y,s.begin()+r[i+1].x,U'\n'));++hist[std::min(nl[i],3)-1];}
    // 모든 줄 간격이 고른 글은 기존 판정이 맡음
    const bool uniform=std::max({hist[0],hist[1],hist[2]})*100>=N*92;
    const auto series=chapseries::detect(s);
    std::vector<char> unit(r.size()),kind(N);      // kind: 1 확실(부호·괄호), 2 문장 중간, 3 주변 증거가 더 필요
    for(size_t i=0;i<r.size();++i)unit[i]=unitRow(text(i),series);
    bool mid=false,sure=false;size_t run=0;   // sure: 문장 중간이라는 확실한 근거에서 이어진 경우만
    for(size_t i=0;i<N;++i){
        V a=text(i),b=text(i+1);char32_t e=a.back(),f=b.front();char k=0;
        const bool inner=innerEnd(a);run=inner?a.size():(mid?run+a.size():a.size());
        const bool tail=letter(e)||dig(e);
        if(in(f,U".,。，、？！?!")&&tail&&(b.size()==1||!in(b[1],U".,。?!？！⁇⁈⁉"))&&!unit[i])k=1;
        else if(in(f,U"」』”’）》〉〕】")&&(tail||term(e)||in(e,U"…⋯」』”’）》〉〕】"))&&!(unit[i]&&!in(a.front(),U"「『“‘（《〈〔【")))k=1;
        else if(f==U']'&&b.find_first_not_of(U"] ")==V::npos&&(tail||in(e,U"〕】）》〉]")))k=1;
        else if(in(e,U"「『（《〈〔【｛")&&(letter(f)||dig(f)||in(f,U"「『（《〈〔【")))k=1;
        else if(in(e,U"“‘")&&(a.size()==1||ws(a[a.size()-2])||in(a[a.size()-2],U":："))&&letter(f))k=1;
        else if(!unit[i]&&!unit[i+1]&&(tail||(in(e,U",，、")&&a.size()>1))&&!finished(a)&&run<=400&&
                (letter(f)||dig(f)||in(f,U"£$±(《『（"))&&!continuation_repair::shift(b)){
            const bool lower=lat(e)&&f>=U'a'&&f<=U'z';
            int ko=0,ea=0,sp=0;for(char32_t c:a){ko+=hg(c);ea+=east(c);sp+=ws(c);}
            if(inner||sure||(lower&&nl[i]>1&&r[i].trail+r[i+1].lead!=0))k=2;
            else if(mid||(lower&&nl[i]>1))k=3;
            else if((ko>=8&&sp>=2)||ea>=9||(a.size()>=20&&sp>=3&&lower)||(r[i+1].lead==1&&r[i].trail==0&&letter(e)&&ko+ea>0&&ko>=2))k=3;
        }
        kind[i]=k;mid=k!=0;sure=k==1||k==2;
        if(k==1&&!tail&&!in(e,U"「『（《〈〔【｛“‘"))mid=sure=false;
    }
    auto near=[&](size_t i,bool blank){int n=0;for(size_t j=i>8?i-8:0;j<std::min(N,i+9);++j)n+=(kind[j]==1||kind[j]==2)&&(!blank||nl[j]>1||r[j+1].bar);return n;};
    std::vector<char> take(N);
    for(size_t i=0;i<N;++i){
        if(kind[i]==1)take[i]=!uniform||nl[i]>1;
        else if(kind[i]&&!uniform)take[i]=near(i,false)>=(N<12?2:3)&&(nl[i]>1||near(i,true)>0);
    }
    for(size_t i=0;i<N;){
        if(!take[i]){++i;continue;}
        size_t e=i;while(e<N&&take[e])++e;
        // 같은 덩어리에서 잘린 방식을 판단: 낱말 중간도 자르는 방식이면 원문에 공백이 남은 곳만 띄움
        bool charCut=false;int pad=0;
        auto first=[&](size_t k){V t=text(k);size_t n=0;while(n<t.size()&&hg(t[n]))++n;return U(t.substr(0,n));};
        auto last=[&](size_t k){V t=text(k);size_t n=t.size();while(n&&hg(t[n-1]))--n;return U(t.substr(n));};
        auto bound=[&](const U& w){for(V p:{V(U"은"),V(U"는"),V(U"을"),V(U"를"),V(U"의"),V(U"에"),V(U"에서"),V(U"으로"),V(U"와"),V(U"과"),V(U"며"),V(U"고"),V(U"던"),V(U"도"),V(U"면"),V(U"지만"),V(U"었다"),V(U"았다"),V(U"였다"),V(U"이었다"),V(U"했다"),V(U"까지"),V(U"처럼"),V(U"했던"),V(U"록")})if(w==p)return true;return false;};
        for(size_t j=i;j<e;++j){
            const int l=r[j].trail,m=r[j+1].lead;pad+=l>1||m>1;
            if(kind[j]!=1&&l+m==1&&letter(text(j).back()))charCut=true;
            if(l+m==0&&hg(text(j).back())&&hg(text(j+1).front())&&(bound(first(j+1))||cross(last(j),first(j+1))))charCut=true;
        }
        if(pad*2>int(e-i))charCut=false;
        for(size_t j=i;j<e;++j){
            char32_t x=s[r[j].y-1],y=s[r[j+1].x];const int l=r[j].trail,m=r[j+1].lead;bool space=false;
            if(kind[j]==1)space=false;
            else if(east(x)||east(y)||in(x,U"，、"))space=(hg(x)||hg(y)||lat(x)||lat(y))&&l+m>0;
            else if(l+m==1){
                space=true;
                if(hg(x)&&hg(y)){
                    bool padding=false,normalSpace=false;
                    for(size_t z=r[j].y;z<r[j+1].x;++z){
                        padding|=s[z]==U'\t'||s[z]==0x3000;
                        normalSpace|=s[z]==U' ';
                    }
                    // Only a previously accepted Korean join with a single layout pad.
                    // Leave ordinary word spaces and the non-whitespace characters untouched.
                    bool asciiLayout=false;
                    if(repeatedAsciiPad&&normalSpace&&!padding&&l==0&&m==1&&r[j].lead==1){
                        int count=0,same=0;
                        for(size_t k=j>6?j-6:0;k<std::min(r.size(),j+8);++k){++count;same+=r[k].lead==1;}
                        asciiLayout=count>=6&&same*5>=count*4;
                    }
                    if(((padding&&!normalSpace)||asciiLayout)&&padded(last(j),first(j+1),text(j+1),s,r[j].y-last(j).size(),charCut,bound(first(j+1))))space=false;
                }
            }
            else if(hg(x)&&hg(y)){
                const U p=last(j),q=first(j+1);
                if(l+m==0&&charCut)space=!bound(q)&&!cross(p,q)&&alone(p)&&alone(q)&&p.size()>1&&q.size()>1;
                else space=!(bound(q)||cross(p,q));
            }
            else space=!(l+m==0&&charCut);
            U sep;if(space)sep=U" ";
            for(size_t k=r[j].y;k<r[j+1].x;++k)if(!ws(s[k]))sep+=s[k];   // 보이지 않는 글자는 그대로 남김
            out.push_back({r[j].y,r[j+1].x,std::move(sep)});
        }
        i=e;
    }
    return out;
}
}
