#include "../src/restore_adapter.h"
#include <cassert>
#include <iostream>
using namespace paragraph_restore;
static void check(const U& s,Mode mode){
 auto r=process(s,mode,true);
 assert(!r.stats.rejected);
 assert(invariant(s,r.text));
 assert(r.map.size()==r.text.size());
 assert(std::is_sorted(r.map.begin(),r.map.end()));
 for(size_t i=0;i<r.text.size();++i)if(!ws(r.text[i])) assert(r.map[i]>=0&&size_t(r.map[i])<s.size()&&s[r.map[i]]==r.text[i]);
 auto no=process(s,mode,false);assert(no.text==r.text&&no.map.empty());
}
int main(){
 U normal=U"제1화 숲길\n\n하늘은 맑았다. 구름이 천천히 흘렀다.\n\n소년은 길을 걸었다. 그는 고개를 들었다.\n\n\"안녕?\"\n\n아무도 없었다.\n\n문이 열렸다.\n\n고요했다.\n\n[상태창]\n이름: 철수\n체력: 50\n***\n";
 U broken=U"민수는 숲길에 도착했다.\n\n민수는 숲길을 따라 걸었다.\n\n그는 숲길 주변을 살폈다.\n\n한편 지연은 강에 도착했다.\n\n지연은 강을 바라보았다.\n\n그녀는 강물을 살폈다.\n\n";
 U many;for(int i=0;i<8;++i)many+=broken;
 U grouped;for(int i=0;i<12;++i)grouped+=U"민수는 숲길에 도착했다. 그는 숲길을 걸었다.\n\n그는 숲길을 살폈다. 한편 지연은 강에 도착했다.\n\n지연은 강을 보았다. 그녀는 강물을 살폈다.\n\n";
 U quoted=U"\"그는 길을 걸었다.\n\n그는 길을 살폈다.\n\n그는 길을 돌았다.\n\n그는 천천히 내려왔다.\"\n\n";
 U lang=U"This is an English paragraph.\n\nThis is the next one.\n\n";
 U lang2=U"これは日本語の文章です。\n\n这是一段中文。\n\n";
 U mixed=normal+U"\n\n\n"+many+U"\n\n\n"+normal;
 U zw=normal+U"\n\n\n그는 조\u200B용했다.\n\n그녀는 고개를 끄덕였다.";
 U wrap=U"아침에 민수는 조용히 정류\n장으로 향했다. 그는 조금 늦\n었다.\n\n";
 U crlf=normal;for(size_t i=0;i<crlf.size();++i)if(crlf[i]==U'\n'){crlf.insert(i,1,U'\r');++i;}
 for(auto m:{Mode::Full,Mode::Smart}){
  for(auto s:{normal,broken,many,grouped,quoted,lang,lang2,mixed,zw,wrap,crlf,U{}})check(s,m);
  assert(process(normal,m).text==normal);
  assert(process(lang,m).text==lang);
  assert(process(lang2,m).text==lang2);
  assert(process(normal+quoted,m).text==normal+quoted);
  auto r=process(many,m);assert(r.text!=many);
  assert(r.text.find(U"\n\n한편 지연")!=U::npos);
  auto gr=process(grouped,m);assert(gr.text!=grouped);
  assert(gr.text.find(U"\n\n한편 지연")!=U::npos);
  TidyReport rep;Stats stats;std::vector<int> map;
  U combined=normal+U"\n\n\n"+many;
  auto o=RestoreDocument(combined,{0,normal.size()+3},m,&rep,&map,&stats);
  assert(o==normal+U"\n\n\n"+process(many,m).text);
  assert(map.size()==o.size()&&std::is_sorted(map.begin(),map.end()));
  assert(RestoreDocument(combined,{0,1},m,&rep,&map,&stats)==combined&&stats.rejected);
 }
 std::cout<<"24 input/mode integrity-map checks (including no-map comparison), normal and structured text, CJK/English gate, repeated groups, merged-file boundaries PASS\n";
}
