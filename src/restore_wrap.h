// Physical wrapping detector, independent from the legacy normal tidy engine.
// A fixed-width candidate must be repeated across multiple original blank-separated blocks.
struct PhysicalLine {size_t a,b,x,y;};
struct PhysicalBlock {size_t first,last;size_t fixed=0,lo=0,hi=0;int edges=0,visible=0,unfinished=0;bool soft=false;};
inline bool balancedPhysicalQuote(V t,bool* hasQuote=nullptr){
    std::vector<char32_t> stack;
    for(size_t i=0;i<t.size();++i){auto c=t[i];
        if((c==U'’'||c==39)&&i&&(latin(t[i-1])||digit(t[i-1]))&&
           ((i+1<t.size()&&latin(t[i+1]))||t[i-1]==U's'||t[i-1]==U'S'))continue;
        if(hasQuote&&V(U"\"“”‘’'「」『』").find(c)!=V::npos)*hasQuote=true;
        if(!stack.empty()&&c==stack.back()){stack.pop_back();continue;}
        if(c==U'"'||c==39){stack.push_back(c);continue;}
        if(c==U'“')stack.push_back(U'”');else if(c==U'‘')stack.push_back(U'’');
        else if(c==U'「')stack.push_back(U'」');else if(c==U'『')stack.push_back(U'』');
        else if(c==U'”'||c==U'’'||c==U'」'||c==U'』')return false;
    }
    return stack.empty();
}
inline std::vector<Edit> physicalWrapEdits(const U& s,Mode mode,Lang lang){
    std::vector<Edit> edits;if(lang==Lang::Unknown)return edits;
    std::vector<PhysicalLine> v;
    for(size_t a=0;a<s.size();){size_t b=s.find(U'\n',a);if(b==U::npos)b=s.size();size_t e=b;if(e>a&&s[e-1]==U'\r')--e;size_t x=a,y=e;
        while(x<y&&ws(s[x]))++x;while(y>x&&ws(s[y-1]))--y;
        if(x<y)v.push_back({a,e,x,y});a=b==s.size()?b:b+1;
    }
    std::vector<PhysicalBlock> blocks;auto series=chapseries::detect(s);
    for(size_t a=0;a<v.size();){size_t b=a+1;while(b<v.size()&&nls(s,v[b-1].y,v[b].x)==1)++b;
        if(b-a<2||b-a>500){a=b;continue;}
        V first(s.data()+v[a].x,v[a].y-v[a].x),last(s.data()+v[b-1].x,v[b-1].y-v[b-1].x);
        // Existing strong paragraph/scene boundaries and structured blocks are never removed.
        if(v[a].a!=v[a].x||heading(first)||foreignHeading(first)||series.match(U(first))||chapseries::endMarker(U(first))||
           prefix(first,{U"http",U"www.",U"- ",U"* ",U"• ",U"　"})||
           V(U"[【<〈《※■□◆◇▶▷●○").find(first.front())!=V::npos||!closed(last)){a=b;continue;}
        bool safe=true,uniform=true,quoted=false;size_t w=v[a].b-v[a].a,lo=0,hi=160;int vis=0,unfinished=0;
        for(size_t i=a;i<b;++i){auto l=v[i];
            V t(s.data()+l.x,l.y-l.x);
            // Allow a short final fragment or punctuation fragment only when a strong
            // measured wrap exists, but never a structured marker/quoted passage.
            quoted|=t.find_first_of(U"\"“”‘’'「」『』")!=V::npos;
            if(t.find_first_of(U"\u200B\u200C\u200D\uFEFF")!=V::npos||
               prefix(t,{U"[",U"【",U"※",U"***",U"◆",U"■",U"　",U"http",U"www.",U"- ",U"* ",U"• "})||
               heading(t)||foreignHeading(t)||l.x-l.a>=2||t.find(U'\t')!=V::npos){safe=false;break;}
            if(i+1<b){
                size_t len=l.b-l.a;uniform&=len==w;lo=std::max(lo,len);
                unfinished+=!closed(t);
                auto q=v[i+1];bool edge=l.y!=l.b||q.x!=q.a;vis+=edge;
                size_t j=q.x;while(j<q.y&&!ws(s[j]))++j;size_t nw=j-q.x;
                hi=std::min(hi,len+nw);
            }
        }
        if(quoted&&safe){
            U text;for(size_t i=a;i<b;++i){auto l=v[i];text.append(s,l.a,l.b-l.a);
                if(i+1<b&&V(U"\"”’」』").find(s[l.y-1])!=V::npos&&V(U"\"“‘「『").find(s[v[i+1].x])!=V::npos)safe=false;}
            bool actualQuote=false;if(!balancedPhysicalQuote(text,&actualQuote))safe=false;quoted=actualQuote;
        }
        if(!safe){a=b;continue;}
        PhysicalBlock block{a,b,0,lo,hi,int(b-a-1),vis,unfinished,false};
        if(uniform&&w>=16&&w<=160&&v[b-1].b-v[b-1].a<=w)block.fixed=w;
        if(!quoted&&!east(lang)&&lo>=16&&lo<=hi&&hi<=160&&vis==0)block.soft=true;
        if(block.fixed||block.soft)blocks.push_back(block);
        a=b;
    }
    // Local 40-block evidence avoids extrapolating a layout to a different chapter.
    for(size_t i=0;i<blocks.size();++i){auto b=blocks[i];size_t lo=i>20?i-20:0,hi=std::min(blocks.size(),i+21);
        int count=0,edges=0,vis=0,unfinished=0;
        for(size_t j=lo;j<hi;++j)if(b.fixed&&blocks[j].fixed==b.fixed){
            ++count;edges+=blocks[j].edges;vis+=blocks[j].visible;unfinished+=blocks[j].unfinished;
        }
        const bool exactFixed=(count>=3&&edges>=4&&unfinished*2>=edges&&(east(lang)||vis>=2))||(east(lang)&&b.fixed>=48&&count>=2&&unfinished>=2);
        bool soft=false;
        if(!exactFixed&&b.soft){
            for(size_t w=b.lo;w<=b.hi&&!soft;++w){int n=0,sum=0,unfinishedSoft=0;size_t minlen=999,maxlen=0;
                for(size_t j=lo;j<hi;++j)if(blocks[j].soft&&blocks[j].lo<=w&&w<=blocks[j].hi){
                    ++n;sum+=blocks[j].edges;unfinishedSoft+=blocks[j].unfinished;minlen=std::min(minlen,blocks[j].lo);maxlen=std::max(maxlen,blocks[j].lo);
                }
                soft=n>=int(mode==Mode::Smart?4:3)&&sum>=5&&minlen<maxlen&&unfinishedSoft*2>=sum;
            }
        }
        if(!exactFixed&&!soft)continue;
        for(size_t k=b.first+1;k<b.last;++k){auto x=v[k-1],y=v[k];
            // Fixed width with actual spaces retained at the cut: preserve every
            // space, removing only the physical line break. No guessed word split.
            U sep;
            if(exactFixed){for(size_t p=x.y;p<y.x;++p)if(s[p]!=U'\r'&&s[p]!=U'\n')sep+=s[p];}
            else sep=U" ";
            edits.push_back({x.y,y.x,std::move(sep)});
        }
    }
    return edits;
}
