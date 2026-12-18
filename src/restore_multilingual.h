// Included within paragraph_restore. Independent multilingual recovery.
enum class Lang { Unknown, Korean, English, Chinese, Japanese };
inline bool latin(char32_t c){return (c>=U'A'&&c<=U'Z')||(c>=U'a'&&c<=U'z')||(c>=0xC0&&c<=0x024F);}
inline bool han(char32_t c){return (c>=0x3400&&c<=0x9fff)||(c>=0x20000&&c<=0x2FA1F);}
inline bool kana(char32_t c){return (c>=0x3040&&c<=0x30ff)||(c>=0x31f0&&c<=0x31ff)||(c>=0xff66&&c<=0xff9f);}
inline Lang language(V s){
 size_t ko=0,en=0,zh=0,ja=0;
 for(auto c:s){ko+=hg(c);en+=latin(c);zh+=han(c);ja+=kana(c);}
 if(ko>=4&&ko>en&&ko>zh+ja)return Lang::Korean;
 if(ja>=2&&zh+ja>en&&zh+ja>ko)return Lang::Japanese;
 if(zh>=3&&zh>en&&zh>ko)return Lang::Chinese;
 if(en>=5&&en>ko+zh+ja)return Lang::English;
 return Lang::Unknown;
}
inline bool east(Lang l){return l==Lang::Chinese||l==Lang::Japanese;}
inline U lower(V s){U t(s);for(auto& c:t)if(c>=U'A'&&c<=U'Z')c+=32;return t;}
inline bool englishDot(V s,size_t i){
 if(i>0&&i+1<s.size()&&digit(s[i-1])&&digit(s[i+1]))return false;
 if(i+1<s.size()&&!ws(s[i+1]))return false;
 size_t a=i;while(a&&(latin(s[a-1])||s[a-1]==U'.'))--a;
 U t=lower(s.substr(a,i-a));
 if(t.size()==1||t.find(U'.')!=U::npos||one(t,{U"mr",U"mrs",U"ms",U"dr",U"prof",U"st",U"sr",U"jr",U"vs",U"etc",U"no",U"fig",U"inc",U"jan",U"feb",U"mar",U"apr",U"jun",U"jul",U"aug",U"sep",U"oct",U"nov",U"dec"}))return false;
 return true;
}
inline std::vector<Unit> foreignUnits(const U&s,const Line& ln,size_t n,Lang lang){
 std::vector<Unit> u;V t=part(s,ln);size_t x=0;
 for(size_t p=0;p<t.size();++p){
  if(!term(t[p]))continue;
  if(t[p]==U'.'&&lang==Lang::English&&!englishDot(t,p))continue;
  if(t[p]==U'.'&&p+1<t.size()&&digit(t[p+1]))continue;
  if(t[p]==U'…'&&p+1<t.size())continue;
  size_t q=p+1;while(q<t.size()&&term(t[q]))++q;
  if(!east(lang)&&q<t.size()&&!ws(t[q]))continue;
  u.push_back({ln.a+x,ln.a+q,n});while(q<t.size()&&ws(t[q]))++q;x=q;p=q-1;
 }
 if(x<t.size())u.push_back({ln.a+x,ln.b,n});
 return u;
}
inline bool foreignHeading(V s){
 U t=lower(s);
 if(prefix(t,{U"chapter ",U"part ",U"prologue",U"epilogue",U"table of contents",U"author's note",U"author’s note",U"目录",U"目錄",U"序章",U"终章",U"終章",U"番外",U"後書き",U"あとがき"}))return true;
 if(starts(s,U"第")){size_t i=1;while(i<s.size()&&(digit(s[i])||V(U"一二三四五六七八九十百千万零〇壱弐参").find(s[i])!=V::npos))++i;if(i>1&&i<s.size()&&V(U"章話话回巻卷节節部").find(s[i])!=V::npos)return true;}
 return false;
}
inline bool foreignProtected(V t,Lang l,const chapseries::Series& series){
 if(t.empty()||foreignHeading(t)||heading(t)||series.match(U(t))||chapseries::endMarker(U(t)))return true;
 if(prefix(t,{U"- ",U"* ",U"• ",U"・",U"//",U"http://",U"https://",U"www.",U"　"}))return true;
 if(V(U"\"“”‘’'「」『』[【<〈《※■□◆◇▶▷●○（(").find(t.front())!=V::npos)return true;
 if(t.find_first_of(U"\"“”「」『』")!=V::npos)return true;
 for(size_t i=0;i<t.size();++i)if(t[i]==U'‘'||t[i]==U'’'||t[i]==39){
  bool word=(i>0&&(latin(t[i-1])||digit(t[i-1])))&&
   ((i+1<t.size()&&latin(t[i+1]))||t[i-1]==U's'||t[i-1]==U'S');
  if(!word)return true;
 }
 size_t k=0;while(k<t.size()&&digit(t[k]))++k;
 if(k&&k<t.size()&&V(U".):、").find(t[k])!=V::npos)return true;
 size_t c=t.find_first_of(U":：");if(c!=V::npos&&c<14)return true;
 size_t letters=0;for(auto ch:t)letters+=latin(ch)||han(ch)||kana(ch)||hg(ch);
 if(letters<3||t.size()>8192)return true;
 // Short isolated dramatic beats must not become ordinary prose.
 if(t.size()<(east(l)?7:17)&&closed(t))return true;
 auto detected=language(t);
 return detected!=Lang::Unknown&&detected!=l;
}
inline bool foreignShift(V x,Lang l){
 if(l==Lang::English)return prefix(lower(x),{U"meanwhile,",U"meanwhile ",U"the next day",U"that night",U"days later",U"at the same time",U"hours later",U"the following ",U"elsewhere,",U"later that "});
 if(l==Lang::Japanese)return prefix(x,{U"一方",U"翌日",U"その夜",U"数日後",U"その頃",U"同じ頃",U"翌朝",U"しばらくして"});
 return prefix(x,{U"与此同时",U"同時",U"第二天",U"次日",U"那天晚上",U"几天后",U"幾天後",U"此时",U"此時",U"另一边",U"另一邊",U"翌日"});
}
inline bool foreignLink(V x,Lang l){
 if(l==Lang::English)return prefix(lower(x),{U"he ",U"she ",U"they ",U"it ",U"his ",U"her ",U"their ",U"that ",U"those ",U"there ",U"inside ",U"then ",U"therefore ",U"however ",U"and ",U"the same "});
 if(l==Lang::Japanese)return prefix(x,{U"彼は",U"彼女は",U"彼らは",U"そこ",U"その",U"それ",U"そして",U"そこで",U"そのため"});
 return prefix(x,{U"他",U"她",U"那里",U"那裡",U"那个",U"那個",U"他们",U"他們",U"因此",U"于是",U"於是",U"然后",U"然後",U"这",U"這"});
}
inline std::vector<U> foreignWords(V s,Lang l){
 std::vector<U> r;
 if(l==Lang::English){for(size_t i=0;i<s.size();){if(!latin(s[i])){++i;continue;}size_t j=i;while(j<s.size()&&latin(s[j]))++j;U w=lower(s.substr(i,j-i));if(w.size()>3&&!one(w,{U"that",U"this",U"there",U"they",U"with",U"from",U"were",U"have",U"been",U"into",U"then",U"their",U"them",U"said",U"when",U"what",U"would",U"could"})){if(w.size()>5&&w.back()==U's')w.pop_back();r.push_back(std::move(w));}i=j;}}
 else for(size_t i=1;i<s.size();++i){if((han(s[i-1])&&han(s[i]))||(l==Lang::Japanese&&((han(s[i-1])&&kana(s[i]))||(kana(s[i-1])&&han(s[i]))))){U w{s[i-1],s[i]};if(!one(w,{U"他们",U"他們",U"她们",U"她們",U"一个",U"一個",U"两人",U"兩人",U"彼女",U"彼ら",U"二人",U"自己",U"没有",U"沒有",U"已经",U"已經"}))r.push_back(std::move(w));}}
 if(l==Lang::Japanese)for(size_t i=0;i<s.size();++i)if(han(s[i])&&V(U"人日時前後中一二三上下来出入彼私年").find(s[i])==V::npos)r.push_back(U(1,s[i]));
 std::sort(r.begin(),r.end());r.erase(std::unique(r.begin(),r.end()),r.end());return r;
}
inline bool foreignOverlap(V x,V y,Lang l){
 auto a=foreignWords(x,l),b=foreignWords(y,l);size_t i=0,j=0;while(i<a.size()&&j<b.size()){if(a[i]==b[j])return true;if(a[i]<b[j])++i;else ++j;}return false;
}
inline std::vector<Line> foreignLines(const U& s,Lang lang){
 std::vector<Line> ls;auto series=chapseries::detect(s);char32_t quote=0;
 for(size_t a=0;a<s.size();){
  size_t b=s.find(U'\n',a);if(b==U::npos)b=s.size();size_t x=a,y=b;
  while(x<y&&ws(s[x]))++x;while(y>x&&ws(s[y-1]))--y;
  if(x<y){
   V t(s.data()+x,y-x);
   bool hard=foreignProtected(t,lang,series)||quote!=0||(x>a&&(x-a>=2||s[a]==U'\t'));
   for(auto c:t){if(quote){if(c==quote)quote=0;}else if(c==U'"')quote=U'"';else if(c==U'“')quote=U'”';else if(c==U'「')quote=U'」';else if(c==U'『')quote=U'』';}
   Line line{x,y,hard,0,hard};line.sentences=int(foreignUnits(s,line,ls.size(),lang).size());ls.push_back(line);
  }a=b==s.size()?b:b+1;
 }
 return ls;
}
#include "restore_context.h"
inline Result foreignProcess(const U& raw,Mode mode,bool wantmap,Lang lang){
 auto ls=foreignLines(raw,lang);std::vector<Edit> wrap;
 // Repeat-width evidence inside existing paragraphs, not just two stray lines.
 for(size_t a=0;a<ls.size();){
  if(ls[a].hard){++a;continue;}size_t b=a+1;
  while(b<ls.size()&&!ls[b].hard&&nls(raw,ls[b-1].b,ls[b].a)==1)++b;
  if(b-a>=2){
   size_t width=0;for(size_t i=a;i+1<b;++i)width=std::max(width,ls[i].b-ls[i].a);
   size_t global=0,exact=0,blocks=0;
   const auto lo=a>24?a-24:0,hi=std::min(ls.size(),b+24);
   for(size_t i=lo;i+1<hi;++i)if(!ls[i].hard&&!ls[i+1].hard&&nls(raw,ls[i].b,ls[i+1].a)==1){
      auto w=ls[i].b-ls[i].a;if(w>=14&&w<=width&&w+size_t(east(lang)?1:12)>=width){++global;exact+=w==width;if(i==lo||nls(raw,ls[i-1].b,ls[i].a)>=2)++blocks;}
   }
   bool fixed=global>=3&&exact*4>=global*3;
   bool ragged=global>=size_t(mode==Mode::Smart?5:3)&&exact*2<global&&blocks>=2;
   if((east(lang)&&fixed)||ragged){
    for(size_t i=a+1;i<b;++i){V x=part(raw,ls[i-1]),y=part(raw,ls[i]);
      if(x.size()<14||x.size()+size_t(east(lang)?1:12)<width||foreignShift(y,lang))continue;
      if(closed(x)&&!(east(lang)&&fixed&&x.size()==width))continue;
      bool cjk=east(lang)&&!latin(x.back())&&!latin(y.front())&&!digit(x.back())&&!digit(y.front());
      if(east(lang)&&!cjk)continue;
      wrap.push_back({ls[i-1].b,ls[i].a,cjk?U"":U" "});
    }
   }
  }a=b;
 }
 auto stage=apply(raw,wrap,wantmap);if(stage.stats.rejected)return stage;
 const U& s=stage.text;ls=foreignLines(s,lang);std::vector<Edit> edits;size_t mixedScanned=0;
 for(size_t a=0;a<ls.size();){
  if(ls[a].hard||!closed(part(s,ls[a]))){++a;continue;}
  if(a>=mixedScanned){
   size_t end=a+1;unsigned shapes=1u<<std::min(ls[a].sentences,5);
   while(end<ls.size()&&!ls[end].hard&&ls[end].sentences>=1&&ls[end].sentences<=5&&closed(part(s,ls[end]))&&nls(s,ls[end-1].b,ls[end].a)<=2){shapes|=1u<<ls[end].sentences;++end;}
   mixedScanned=end;
   if((shapes&(shapes-1))&&end-a>=size_t(mode==Mode::Smart?15:6)&&ls[a].sentences<=5){
    std::vector<Unit> u;size_t displaced=0,strong=0,singles=0;
    for(size_t j=a;j<end;++j){singles+=ls[j].sentences==1;auto z=foreignUnits(s,ls[j],j,lang);u.insert(u.end(),z.begin(),z.end());}
    for(size_t j=1;j<u.size();++j){auto p=u[j-1],q=u[j];V x(s.data()+p.a,p.b-p.a),y(s.data()+q.a,q.b-q.a);
      displaced+=p.line==q.line&&foreignShift(y,lang);
      strong+=p.line!=q.line&&!foreignShift(y,lang)&&(foreignLink(y,lang)||foreignOverlap(x,y,lang))&&(ls[p.line].sentences==1||ls[q.line].sentences==1);
    }
    if(displaced>=size_t(mode==Mode::Smart?3:2)||(singles*3>=end-a&&strong>=size_t(mode==Mode::Smart?7:4))){
     for(size_t j=1;j<u.size();++j){auto p=u[j-1],q=u[j];V x(s.data()+p.a,p.b-p.a),y(s.data()+q.a,q.b-q.a);bool old=p.line!=q.line;
      bool transition=foreignShift(y,lang),conn=foreignLink(y,lang)||foreignOverlap(x,y,lang);
      bool join=old&&!transition&&conn&&(displaced>=2||ls[p.line].sentences==1||ls[q.line].sentences==1);
      bool split=!old&&transition;
      if((join||split)&&onlyws(s,p.b,q.a))edits.push_back({p.b,q.a,join?(east(lang)?U"":U" "):U"\n\n"});
      else if(old&&!conn&&mode==Mode::Full&&nls(s,p.b,q.a)==1)edits.push_back({p.b,q.a,U"\n\n"});
     }
     a=end;continue;
    }
   }
  }
  size_t b=a+1;int count=ls[a].sentences;
  while(b<ls.size()&&!ls[b].hard&&closed(part(s,ls[b]))&&ls[b].sentences==count&&nls(s,ls[b-1].b,ls[b].a)<=2)++b;
  size_t len=b-a;
  if(count>3){
   if(mode==Mode::Full&&count>=12&&len==1){
    auto u=foreignUnits(s,ls[a],a,lang);
    size_t transitions=0;for(size_t j=1;j<u.size();++j)transitions+=foreignShift(V(s.data()+u[j].a,u[j].b-u[j].a),lang);
    auto br=transitions*8<u.size()?contextualBreaks(s,u,lang):std::vector<char>{};
    for(size_t j=1;j<u.size();++j){auto p=u[j-1],q=u[j];
     V x(s.data()+p.a,p.b-p.a),y(s.data()+q.a,q.b-q.a);
     if((!br.empty()?br[j]:(foreignShift(y,lang)||(!foreignLink(y,lang)&&!foreignOverlap(x,y,lang))))&&onlyws(s,p.b,q.a))
      edits.push_back({p.b,q.a,U"\n\n"});
    }
   }
   a=b;continue;
  }
  if(count<1){a=b;continue;}
  bool dense=len>=size_t(mode==Mode::Smart?15:7)&&count==1;
  if(count>1&&len>=size_t(mode==Mode::Smart?10:6)){
   size_t displaced=0;for(size_t j=a;j<b;++j){auto u=foreignUnits(s,ls[j],j,lang);for(size_t k=1;k<u.size();++k)if(foreignShift(V(s.data()+u[k].a,u[k].b-u[k].a),lang))++displaced;}
   dense=displaced>=size_t(mode==Mode::Smart?2:2);
  }
  if(!dense&&count==1&&len>=4&&mode==Mode::Smart){
   std::vector<Unit> u;for(size_t j=a;j<b;++j){auto z=foreignUnits(s,ls[j],j,lang);u.insert(u.end(),z.begin(),z.end());}
   auto scores=contextScores(s,u,lang);size_t strong=0;for(size_t k=1;k<u.size();++k)strong+=scores[k]<-1.9;
   if(strong>=3&&strong*2>=u.size()-1){for(size_t k=1;k<u.size();++k)if(scores[k]<-1.9){auto p=u[k-1],q=u[k];if(onlyws(s,p.b,q.a))edits.push_back({p.b,q.a,east(lang)?U"":U" "});}a=b;continue;}
  }
  bool weak=mode==Mode::Full&&count==1&&len>=2;
  if(!dense&&!weak){
   if(mode==Mode::Full&&count>=2&&len>=7){bool single=true;for(size_t j=a+1;j<b;++j)single&=nls(s,ls[j-1].b,ls[j].a)==1;
     if(single)for(size_t j=a+1;j<b;++j)edits.push_back({ls[j-1].b,ls[j].a,U"\n\n"});}
   a=b;continue;
  }
  std::vector<Unit> u;for(size_t j=a;j<b;++j){auto z=foreignUnits(s,ls[j],j,lang);u.insert(u.end(),z.begin(),z.end());}
  size_t transitions=0;for(size_t j=1;j<u.size();++j)transitions+=foreignShift(V(s.data()+u[j].a,u[j].b-u[j].a),lang);
  if(dense&&count==1&&transitions*8<u.size()){
    auto br=contextualBreaks(s,u,lang);
    for(size_t j=1;j<u.size();++j){auto p=u[j-1],q=u[j];U sep=br[j]?U"\n\n":east(lang)?U"":U" ";
      if(onlyws(s,p.b,q.a)&&s.compare(p.b,q.a-p.b,sep)!=0)edits.push_back({p.b,q.a,sep});}
    a=b;continue;
  }
  size_t paragraphStart=0;
  for(size_t j=1;j<u.size();++j){
   auto p=u[j-1],q=u[j];bool old=p.line!=q.line;V x(s.data()+p.a,p.b-p.a),y(s.data()+q.a,q.b-q.a);
   bool shift=foreignShift(y,lang), overlap=foreignOverlap(x,y,lang), link=foreignLink(y,lang);
   if(!overlap&&j>=2&&paragraphStart<=j-2){auto w=u[j-2];overlap=foreignOverlap(V(s.data()+w.a,w.b-w.a),y,lang);}
   bool join=!shift&&(overlap||link);
   if(!dense&&!old)continue;
   if(!dense&&!overlap&&!link){paragraphStart=j;continue;}
   if(j-paragraphStart>=7||q.b-u[paragraphStart].a>size_t(east(lang)?260:600))join=false;
   if(!old&&!shift&&(!dense||join))continue;
   if(!join)paragraphStart=j;
   if(!dense&&!join)continue;
   U sep=join?(east(lang)?U"":U" "):U"\n\n";
   if(s.compare(p.b,q.a-p.b,sep)!=0&&onlyws(s,p.b,q.a))edits.push_back({p.b,q.a,sep});
  }
  a=b;
 }
 auto out=apply(s,edits,wantmap);
 if(out.stats.rejected||!invariant(raw,out.text)){out=apply(raw,{},wantmap);out.stats.rejected=true;return out;}
 if(wantmap){
  for(auto& p:out.map){if(p<0||size_t(p)>=stage.map.size()){out=apply(raw,{},wantmap);out.stats.rejected=true;return out;}p=stage.map[p];}
  for(size_t i=0;i<out.text.size();++i)if(!ws(out.text[i])&&(out.map[i]<0||size_t(out.map[i])>=raw.size()||raw[out.map[i]]!=out.text[i])){out=apply(raw,{},wantmap);out.stats.rejected=true;return out;}
 }
 out.stats.lines=raw.empty()?0:int(std::count(raw.begin(),raw.end(),U'\n')+1);out.stats.edits=int(edits.size()+wrap.size());out.stats.joined=int(wrap.size());
 return out;
}
