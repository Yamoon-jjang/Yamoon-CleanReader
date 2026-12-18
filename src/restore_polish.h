// Recovery-only whitespace repair, with no ordinary-engine calls.
struct PolishRow {size_t a,b,x,y;};
inline std::vector<PolishRow> polishRows(const U& s){
    std::vector<PolishRow> rows;
    for(size_t a=0;a<s.size();){
        size_t b=s.find(U'\n',a);if(b==U::npos)b=s.size();size_t x=a,y=b;
        while(x<y&&ws(s[x]))++x;while(y>x&&ws(s[y-1]))--y;
        if(x<y)rows.push_back({a,b,x,y});a=b==s.size()?b:b+1;
    }
    return rows;
}
inline char32_t polishClose(char32_t c){
    constexpr V o=U"[{(［｛（【〔〖〘〚〈《＜«‹「『“‘";
    constexpr V z=U"]})］｝）】〕〗〙〛〉》＞»›」』”’";
    auto i=o.find(c);return i==V::npos?0:z[i];
}
inline bool polishCloser(char32_t c){return V(U"]})］｝）】〕〗〙〛〉》＞»›」』”’").find(c)!=V::npos;}
inline bool proseChar(char32_t c){return hg(c)||han(c)||kana(c)||latin(c);}
inline bool polishWordApostrophe(V t,size_t i){
    return i>0&&(t[i]==39||t[i]==U'’')&&(latin(t[i-1])||digit(t[i-1]))&&
       ((i+1<t.size()&&latin(t[i+1]))||t[i-1]==U's'||t[i-1]==U'S');
}
inline bool polishPlain(V t){
    if(t.empty()||t.size()>8192||heading(t)||foreignHeading(t))return false;
    if(t.find_first_of(U"\t\u200B\u200C\u200D\uFEFF|=;<>\\")!=V::npos||
       t.find(U"://")!=V::npos||t.find(U"www.")!=V::npos||t.find(U"@")!=V::npos||
       prefix(t,{U"- ",U"* ",U"• ",U"※",U"◆",U"■",U"//",U"#",U"　"}))return false;
    size_t k=0;while(k<t.size()&&digit(t[k]))++k;if(k&&k<t.size()&&V(U".):、").find(t[k])!=V::npos)return false;
    auto col=t.find_first_of(U":：");if(col!=V::npos&&col<18)return false;
    size_t letters=0;for(auto ch:t)letters+=proseChar(ch);
    return letters>=6;
}
inline bool polishTitle(V t,size_t lead){
    if(t.empty()||t.size()>70||term(t.back()))return false;
    bool letters=false,vol=false;
    for(size_t j=0;j<t.size();++j){auto c=t[j];letters|=proseChar(c);
        if(c==U':'||c==U'：'||c==U'='||c==U';'||c==U','||c==U'、'||c==U'"'||c==39||polishClose(c)||polishCloser(c))return false;
        if(j&&digit(t[j-1])&&V(U"권장화회편卷巻章話话回").find(c)!=V::npos)vol=true;}
    return letters&&(lead>=4||vol||heading(t)||foreignHeading(t));
}
inline bool polishStack(V t,U& stack){
    for(size_t j=0;j<t.size();++j){auto c=t[j];if(polishWordApostrophe(t,j))continue;
        if(c==39)continue;
        if(!stack.empty()&&c==stack.back()){stack.pop_back();continue;}
        if(c==U'"'){stack+=c;continue;}
        auto e=polishClose(c);if(e){if(stack.size()>=16)return false;stack+=e;}
        else if(polishCloser(c))return false;
    }return true;
}
inline std::vector<Edit> detachedRecoveryEdits(const U& s){
    auto rows=polishRows(s);std::vector<Edit> edits;
    for(size_t i=0;i<rows.size();++i){
        auto r=rows[i];V t(s.data()+r.x,r.y-r.x);
        if(t.size()<=8&&i+2<rows.size()){
            U close;for(auto c:t){auto e=polishClose(c);if(!e){close.clear();break;}close.insert(close.begin(),e);}
            auto m=rows[i+1],z=rows[i+2];
            if(!close.empty()&&V(s.data()+z.x,z.y-z.x)==close&&nls(s,r.y,m.x)<=2&&nls(s,m.y,z.x)<=2&&
               polishTitle(V(s.data()+m.x,m.y-m.x),m.x-m.a)){
                edits.push_back({r.y,m.x,U""});edits.push_back({m.y,z.x,U""});i+=2;continue;
            }
        }
        if(i==0||t.size()>24)continue;
        size_t q=0;while(q<t.size()&&V(U".…!?。！？⋯").find(t[q])!=V::npos)++q;
        if(q==t.size())continue;bool suffix=true;
        for(size_t j=q;j<t.size();++j)if(!polishCloser(t[j])&&t[j]!=U'"')suffix=false;
        if(!suffix)continue;
        auto p=rows[i-1];V prev(s.data()+p.x,p.y-p.x);
        if(nls(s,p.y,r.x)>2||p.y-p.x>2048||!polishPlain(prev))continue;
        if(q==0&&!term(prev.back()))continue;
        bool match=false;
        for(size_t first=i;first>0&&i-first<12;){
            --first;if(first+1<i&&nls(s,rows[first].y,rows[first+1].x)>2)break;
            U stack;bool valid=true;
            for(size_t j=first;j<i&&valid;++j){auto w=rows[j];valid=polishStack(V(s.data()+w.x,w.y-w.x),stack);}
            if(!valid||stack.size()!=t.size()-q)continue;
            match=true;for(size_t j=q;j<t.size();++j)if(t[j]!=stack[stack.size()-1-(j-q)])match=false;
            if(match)break;
        }
        if(match)edits.push_back({p.y,r.x,U""});
    }
    std::sort(edits.begin(),edits.end(),[](const Edit&a,const Edit&b){return a.a<b.a;});
    std::vector<Edit> safe;for(auto& e:edits)if(safe.empty()||safe.back().b<=e.a)safe.push_back(e);
    return safe;
}
inline std::vector<Edit> recoveryPolishEdits(const U& s){
    std::vector<Edit> edits;auto rows=polishRows(s);auto series=chapseries::detect(s);
    for(size_t idx=0;idx<rows.size();++idx){
        auto r=rows[idx]; V t(s.data()+r.x,r.y-r.x);
        if(r.x-r.a>3||series.match(U(t)))continue;
        bool asciiIndent=r.x>r.a;for(size_t j=r.a;j<r.x;++j)asciiIndent&=s[j]==U' ';
        V tail=t;while(!tail.empty()&&(polishCloser(tail.back())||tail.back()==U'"'))tail.remove_suffix(1);
        bool completed=!tail.empty()&&term(tail.back());
        bool paragraphStart=idx==0||nls(s,rows[idx-1].y,r.x)>=2;
        bool plain=polishPlain(t);
        // Short, balanced dialogue is prose too, not a centered title or data
        // row. Remove its small ASCII indentation without touching its marks.
        bool shortDialogue=false;
        if(asciiIndent&&completed&&t.size()<16&&!t.empty()&&(polishClose(t.front())||t.front()==U'"')){
            U stack;size_t letters=0;for(auto ch:t)letters+=proseChar(ch);
            shortDialogue=letters>=1&&tail.size()<t.size()&&polishStack(t,stack)&&stack.empty()&&t.find_first_of(U":：|=;") == V::npos;
        }
        if(asciiIndent&&((plain&&((t.size()>=8&&completed)||(t.size()>=16&&paragraphStart)))||shortDialogue))edits.push_back({r.a,r.x,U""});
        if(!plain)continue;
        Lang lang=language(t);if(lang==Lang::Unknown)continue;
        int repeatedSpaces=0;for(size_t k=r.x;k+1<r.y;++k)if(s[k]==U' '&&s[k+1]==U' '&&(k==r.x||s[k-1]!=U' '))++repeatedSpaces;
        for(size_t j=r.x+1;j<r.y;){
            if(s[j]!=U' '){++j;continue;}size_t a=j;while(j<r.y&&s[j]==U' ')++j;
            if(j==r.y)break;
            auto x=s[a-1],y=s[j];bool remove=false;
            if(V(U",.!?，。！？、").find(y)!=V::npos&&proseChar(x)){
                size_t k=j+1;while(k<r.y&&s[k]==U' ')++k;
                remove=k==r.y||k!=j+1||polishCloser(s[k])||s[k]==U'"'||term(s[k]);
            }
            bool collapse=(j-a==2||(j-a>2&&repeatedSpaces>=3&&lang==Lang::Korean))&&((proseChar(x)&&proseChar(y))||(term(x)&&proseChar(y)));
            if(remove)edits.push_back({a,j,U""});else if(collapse)edits.push_back({a,j,U" "});
        }
    }
    return edits;
}
inline Result remapRecoveryStage(Result out,const Result& stage,const U& raw,bool wantmap){
    if(out.stats.rejected||stage.stats.rejected||!invariant(raw,out.text)){auto r=apply(raw,{},wantmap);r.stats.rejected=true;return r;}
    if(wantmap){
        for(auto& x:out.map){if(x<0||size_t(x)>=stage.map.size()){auto r=apply(raw,{},wantmap);r.stats.rejected=true;return r;}x=stage.map[x];}
        if(out.map.size()!=out.text.size()||!std::is_sorted(out.map.begin(),out.map.end())){auto r=apply(raw,{},wantmap);r.stats.rejected=true;return r;}
    }
    return out;
}

