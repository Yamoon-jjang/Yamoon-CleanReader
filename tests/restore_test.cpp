#include "../src/restore_adapter.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace paragraph_restore;
static void check(const U& s,Mode mode){
 auto r=process(s,mode,true);
 assert(!r.stats.rejected);
 assert(invariant(s,r.text));
 assert(r.map.size()==r.text.size());
 assert(std::is_sorted(r.map.begin(),r.map.end()));
 for(size_t i=0;i<r.text.size();++i)if(!ws(r.text[i])) assert(r.map[i]>=0&&size_t(r.map[i])<s.size()&&s[r.map[i]]==r.text[i]);
 auto no=process(s,mode,false);assert(no.text==r.text&&no.map.empty());
 assert(process(s,Mode::Off).text==s);
 assert(process(r.text,mode,false).text==r.text);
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
  assert(o==formatRecoveredSentences(process(normal,m),true).text+U"\n\n\n"+formatRecoveredSentences(process(many,m),true).text);
  assert(map.size()==o.size()&&std::is_sorted(map.begin(),map.end()));
  assert(RestoreDocument(combined,{0,1},m,&rep,&map,&stats)==combined&&stats.rejected);
 }
 // Direct punctuation, multilingual scene isolation and randomized Unicode/whitespace stress.
 const std::vector<U> fragments={
 U"007’s code was 3.14.",U"James' book was here.",U"Don't touch it.",U"Dr. Lee met Mr. Fox.",U"U.S.A. and e.g. are abbreviations.",UR"("He said, ‘Really?’")",U"“A quote with \n an embedded line.”",
 U"그는 조용히 말했다.",U"민수는 역으로 향했다.",U"한편 바람이 불었다.",U"제13화 새 길",U"「本当？」",U"図書館には古い本があった。",U"翌日、彼は町に行った。",U"村庄下起了雪。",U"与此同时他回去了。",U"【状态】",U"HP: 100/100",U"***",U"…",U"**bold**",U"https://example.org/a.b",U"🧭\u200B\u200D\u00A0",U"　",U"₩3,000",U"《書名》",U"（注）",U"※",U"12\" screen"};
 const std::vector<U> gaps={U" ",U"\n",U"\n\n",U"\n \n",U"\r\n",U"\r\n\r\n",U"\n\n\n",U"\t",U""};
 std::mt19937 rng(7302);
 for(int n=0;n<1000;++n){U s;int count=1+rng()%45;for(int i=0;i<count;++i){s+=fragments[rng()%fragments.size()];s+=gaps[rng()%gaps.size()];}for(auto mode:{Mode::Full,Mode::Smart})check(s,mode);}
 U en,zh,ja;for(int i=0;i<12;++i){en+=U"The clock in the station was ticking.\n\nThe station clock had been there for years.\n\nShe watched it carefully from the bench.\n\nMeanwhile, the wind rose over the village.\n\n";zh+=U"花园被雨水打湿了。\n\n水滴落进花园里的池塘。\n\n那里一个人也没有。\n\n";ja+=U"彼は図書館の廊下を歩いた。\n\n図書館の窓から日差しが入った。\n\n彼は図書館で古い本を読んだ。\n\n";}
 for(auto mode:{Mode::Full,Mode::Smart}){
  auto e=process(en,mode),z=process(zh,mode),j=process(ja,mode);assert(e.text!=en&&z.text!=zh&&j.text!=ja);
  U multilingual=en+U"\n\n\n"+zh+U"\n\n\n"+ja+U"\n\n\n"+many;
  check(multilingual,mode);
  TidyReport rep;std::vector<int> map;Stats stats;
  auto output=RestoreDocument(multilingual,{0,en.size()+3,en.size()+3+zh.size()+3,en.size()+3+zh.size()+3+ja.size()+3},mode,&rep,&map,&stats);
  assert(output==formatRecoveredSentences(e,true).text+U"\n\n\n"+formatRecoveredSentences(z,true).text+U"\n\n\n"+formatRecoveredSentences(j,true).text+U"\n\n\n"+formatRecoveredSentences(process(many,mode),true).text);
  assert(invariant(multilingual,output)&&std::is_sorted(map.begin(),map.end()));
 }
 // v2.7.1: real-world style broken clauses, arbitrary gaps and quote protection.
 {
 U a=U"그는 오래된 지도에 그려진 길을 찾아 깊은 숲으로",b=U"천천히 걸음을 옮겼다.";
 U c=U"오래된 나무들 사이에서 발견한 희미한 불빛을",d=U"지켜보며 조심스럽게 다가갔다.";
 for(int n:{1,2,3,6}){
  U gap(n,U'\n'),input=a+gap+b+U"\n\n"+c+gap+d;
  for(auto m:{Mode::Full,Mode::Smart}){
   auto r=RestoreDocument(input,{},m,nullptr,nullptr);
   assert(r.find(a+U" "+b)!=U::npos&&r.find(c+U" "+d)!=U::npos);
   check(input,m);
  }
  if(n>=2){auto r=TidyProcess(input,{},nullptr);assert(r.find(a+U" "+b)!=U::npos&&r.find(c+U" "+d)!=U::npos);}
 }
 U quotedGap=U"“나는 오래전부터 당신에게 꼭 전하고 싶었던 이야기를\n\n지금 이 자리에서 모두 털어놓으려 합니다. 하지만 시간이 없군요.”\n\n그녀는 잠시 침묵했다.";
 for(auto m:{Mode::Full,Mode::Smart}){
  auto r=RestoreDocument(quotedGap,{},m,nullptr,nullptr);
  assert(r.find(U"이야기를 지금")!=U::npos&&r.find(U"합니다. 하지만")!=U::npos);
 }
 U quotedRows=U"“그는 잠시 멈췄다.\n나는 기다렸다. 시간이 흘렀다.\n드디어 돌아왔다.”";
 assert(formatRecoveredSentences(apply(quotedRows,{},true),true).text==quotedRows);
 U uniformBase;for(int k=0;k<4;++k)uniformBase+=U"민수는 산길에 도착했다.\n그는 산길을 따라 걸었다.\n그는 산길 주위를 살폈다.\n한편 지연은 강에 도착했다.\n지연은 강물을 바라보았다.\n그녀는 강물 소리를 들었다.\n";
 for(auto m:{Mode::Full,Mode::Smart}){
  auto expected=RestoreDocument(uniformBase,{},m,nullptr,nullptr);
  for(int n:{2,3}){U broken;for(auto ch:uniformBase){broken+=ch;if(ch==U'\n')broken.append(n-1,U'\n');}
   auto out=RestoreDocument(broken,{},m,nullptr,nullptr);
   while(!out.empty()&&out.back()==U'\n')out.pop_back();
   U expect=expected;while(!expect.empty()&&expect.back()==U'\n')expect.pop_back();
   assert(out==expect);}
 }
 }
 std::cout<<"24 basic + 2000 randomized Unicode/punctuation integrity/map/no-map/OFF checks, multilingual recovery and merged-file isolation PASS\n";
}

