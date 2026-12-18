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
    // Legacy Korean text often used byte/display-column wrapping, not Unicode
    // character counts. Require repeated local evidence and original spacing cues.
    if(lang==Lang::Korean&&v.size()>=48){
        std::vector<int> width(v.size()),localWidth(v.size());
        std::vector<char> indent(v.size()),trail(v.size());
        int globalHist[161]={};
        for(size_t k=0;k<v.size();++k){
            auto l=v[k];int w=0;
            for(size_t j=l.a;j<l.b;++j){auto c=s[j];w+=hg(c)||(c>=0x3000&&c<=0x9fff)||(c>=0xff01&&c<=0xff60)?2:1;}
            width[k]=w;if(w>=48&&w<=160)++globalHist[w];indent[k]=(l.x-l.a==2);trail[k]=l.y<l.b;
        }
        int globalWidth=0,globalCount=0;
        for(int w=49;w<160;++w){int count=globalHist[w-1]+globalHist[w]+globalHist[w+1];if(count>globalCount){globalWidth=w;globalCount=count;}}
        size_t globalInd=0,globalTrail=0,globalBlank=0;
        for(size_t k=0;k<v.size();++k){globalInd+=indent[k];globalTrail+=trail[k];
            if(k)globalBlank+=nls(s,v[k-1].y,v[k].x)>=2;}
        const size_t total=v.size();
        const bool globalSpacing=(globalInd*100>=total*20&&globalTrail*100>=total*8)||
            (globalBlank*100>=total*18&&globalTrail*100>=total*25);
        bool legacyDocument=v.size()>=100&&size_t(globalCount)*100>=v.size()*45&&globalSpacing;
        // 97-line windows, not one document-wide decision. Strong modal width
        // and repeated original indentation or blank/trailing-space evidence.
        for(size_t k=0;k<v.size();++k){
            size_t a=k>48?k-48:0,b=std::min(v.size(),k+49);
            int hist[161]={},ind=0,tr=0,blank=0;
            for(size_t j=a;j<b;++j){int w=width[j];if(w>=48&&w<=160)++hist[w];ind+=indent[j];tr+=trail[j];if(j>a)blank+=nls(s,v[j-1].y,v[j].x)>=2;}
            int best=0,count=0;for(int w=49;w<160;++w){int n=hist[w-1]+hist[w]+hist[w+1];if(n>count){best=w;count=n;}}
            int n=int(b-a);
            bool spacing=(ind*100>=n*20&&tr*100>=n*8)||(blank*100>=n*18&&tr*100>=n*25);
            if(count>=24&&count*100>=n*48&&spacing)localWidth[k]=best;
            else if(legacyDocument&&count>=16&&count*100>=n*30&&std::abs(best-globalWidth)<=1)localWidth[k]=globalWidth;
        }
        auto safeLine=[&](size_t k,bool trailingFragment=false){
            auto l=v[k];V t(s.data()+l.x,l.y-l.x);
            if(l.x-l.a>2||t.find_first_of(U"\t\u200B\u200C\u200D\uFEFF")!=V::npos)return false;
            int words=0;for(auto c:t)words+=hg(c);
            return (words>=2||(trailingFragment&&words==1&&closed(t)&&t.size()<=5&&hg(t.front())))&&!heading(t)&&!foreignHeading(t)&&!prefix(t,{U"http",U"www.",U"***",U"※",U"◆",U"■",U"- ",U"* ",U"• "});
        };
        for(size_t k=0;k+1<v.size();++k){
            auto x=v[k],y=v[k+1];int w=localWidth[k];int gap=nls(s,x.y,y.x);
            V left(s.data()+x.x,x.y-x.x),right(s.data()+y.x,y.y-y.x);
            if(!w||!localWidth[k+1]||!safeLine(k)||!safeLine(k+1,legacyDocument&&!closed(left)))continue;
            // Blank lines between physical rows are not necessarily paragraphs.
            // Override only on the verified padded byte-wrap pattern, with a
            // full-width unfinished source row, actual trailing space and an
            // unindented continuation. A real scene/dialogue boundary is kept.
            bool lostGap=legacyDocument&&gap>=2&&trail[k]&&width[k]>=w-1&&width[k]<=w+2&&
                !closed(left)&&y.x==y.a&&right.size()>=2&&
                V(U"\"“‘「『[【<〈《").find(right.front())==V::npos&&
                !shift(right)&&!heading(right)&&!foreignHeading(right);
            if(gap!=1&&!lostGap)continue;
            if(indent[k+1]){
                // Original 2-space first-line indentation is explicit paragraph evidence.
                U sep=U"\n\n";sep.append(s,y.a,y.x-y.a);edits.push_back({x.y,y.x,std::move(sep)});continue;
            }
            if(y.x!=y.a||width[k]<w-2||width[k]>w+2)continue;
            // A new dialogue at a line start is not a continuation.
            if(V(U"\"“‘「『[【").find(s[y.x])!=V::npos&&closed(V(s.data()+x.x,x.y-x.x)))continue;
            U sep;for(size_t j=x.y;j<y.x;++j)if(s[j]!=U'\r'&&s[j]!=U'\n')sep+=s[j];
            // If the previous physical row ends in terminal punctuation, a space
            // is needed even when the old byte-wrap omitted it.
            if(lostGap){sep=U" ";} // padding is spacing evidence, never glue words
            if(sep.empty()&&term(s[x.y-1]))sep=U" ";
            edits.push_back({x.y,y.x,std::move(sep)});
        }
        if(!edits.empty())return edits;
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

