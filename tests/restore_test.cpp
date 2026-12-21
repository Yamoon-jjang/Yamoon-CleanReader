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
 // v2.8.2 production recovery: exact paragraph transfer across the
 // ordinary fallback, and the final independent boundary decision.
 {
  const U raw=U"항구의 불빛은 어두웠다. 다음 날 시장에는 사람들이 모였다.";
  size_t a=raw.find(U". ")+1;
  auto independent=apply(raw,{{a,a+1,U"\n\n"}},true);
  auto transferred=preserveIndependentParagraphWitnesses(raw,independent,apply(raw,{},true));
  assert(transferred.text==independent.text&&invariant(raw,transferred.text));
  const U expected=U"기록원은 붉은 봉투를 발견했다.\n봉투 안에 낡은 사진이 들어 있었다.\n\n"
    U"한편 항구에서는 배가 출발을 기다렸다.\n항구의 배는 짐을 실은 뒤 불빛을 밝혔다.\n\n"
    U"다음 날 연구소에 담당자가 도착했다.\n담당자는 연구소의 잠긴 문을 열었다.\n";
  U flat;for(char32_t ch:expected){if(ch==U'\n'){if(!flat.empty()&&flat.back()!=U' ')flat+=U' ';}else flat+=ch;}
  flat.back()=U'\n';
  std::vector<int> map;
  auto restored=RestoreDocument(flat,{},Mode::Full,nullptr,&map);
  assert(restored==expected&&recoveryParagraphAnchors(restored).size()==2);
  assert(invariant(flat,restored)&&map.size()==restored.size()&&std::is_sorted(map.begin(),map.end()));
  assert(RestoreDocument(expected,{},Mode::Full,nullptr,nullptr)==expected);
 }

 // v2.7.5 supplementary: common exact-gap evidence in the independent
 // recovery engine, without disturbing surrounding valid paragraph boundaries.
 {
  const std::vector<std::pair<U,U>> samples={
    {U"쓰러진 사람은 리오가 아닌 졸개였다.\n\n그는 오른손을 붙잡은채로 흙 바닥을 뒹굴고\n\n있었다.\n\n다음 날에는 비가 내렸다.\n",
     U"쓰러진 사람은 리오가 아닌 졸개였다.\n\n그는 오른손을 붙잡은채로 흙 바닥을 뒹굴고 있었다.\n\n다음 날에는 비가 내렸다.\n"},
    {U"The station was unusually quiet that morning.\n\nShe searched the old map for the name of the\n\nvillage.\n\nA train finally arrived at the platform.\n",
     U"The station was unusually quiet that morning.\n\nShe searched the old map for the name of the village.\n\nA train finally arrived at the platform.\n"},
    {U"列車慢慢駛離車站。\n\n他站在窗前，望着远处的\n\n山峦。\n\n街道上的商販紛紛打開了店門。\n",
     U"列車慢慢駛離車站。\n\n他站在窗前，望着远处的山峦。\n\n街道上的商販紛紛打開了店門。\n"},
    {U"彼女は古い地図を手に取った。\n\n彼女は窓の外を見ながら\n\n友人の到着を待っていた。\n\n遠くで鐘の音が聞こえた。\n",
     U"彼女は古い地図を手に取った。\n\n彼女は窓の外を見ながら友人の到着を待っていた。\n\n遠くで鐘の音が聞こえた。\n"}
  };
  for(const auto& sample:samples)for(auto mode:{Mode::Full,Mode::Smart}){
   std::vector<int> map;auto got=RestoreDocument(sample.first,{},mode,nullptr,&map);
   assert(got==sample.second&&invariant(sample.first,got));
   assert(map.size()==got.size()&&std::is_sorted(map.begin(),map.end()));
   assert(RestoreDocument(sample.first,{},mode,nullptr,nullptr)==got);
   assert(process(sample.first,mode).text==sample.second);
  }
  U multilingual;
  for(size_t i=1;i<samples.size();++i){
   multilingual+=U"한글 문단은 그대로 보존한다.\n\n";
   multilingual+=samples[i].first;
   multilingual+=U"\n";
  }
  for(auto mode:{Mode::Full,Mode::Smart}){
   auto out=RestoreDocument(multilingual,{},mode,nullptr,nullptr);
   assert(out.find(U"the village.")!=U::npos&&out.find(U"远处的山峦。")!=U::npos&&out.find(U"見ながら友人")!=U::npos);
   assert(invariant(multilingual,out));
  }
  for(const U& tail:{U"있었고",U"있어.",U"있나?.."})for(auto mode:{Mode::Full,Mode::Smart}){
   U a=U"그는 오른손을 붙잡은채로 흙 바닥을 뒹굴고";
   U raw=a+U"\n\n"+tail;
   assert(RestoreDocument(raw,{},mode,nullptr,nullptr)==a+U" "+tail);
  }
  // Reference replacement used for heavily damaged documents must retain
  // the already-confirmed original-source gap without changing other edges.
  {
   U raw=U"그는 오른손을 붙잡은채로 흙 바닥을 뒹굴고\n\n 있었다.\n\n다음 날에는 비가 내렸다.";
   TidyOptions refOpt{};refOpt.shortProgressiveRepair=false;
   Result ref;ref.text=TidyProcess(raw,refOpt,nullptr,&ref.map);
   assert(ref.text.find(U"뒹굴고\n\n있었다.")!=U::npos);
   auto candidates=RestoreAdditionalClauseEdits(raw);assert(candidates.size()==1);
   auto fixed=applyAdditionalEdges(raw,ref,candidates);
   U expected=ref.text;auto i=expected.find(U"뒹굴고\n\n있었다.");
   expected.replace(i+3,2,U" ");
   assert(fixed.text==expected&&invariant(raw,fixed.text));
   assert(fixed.map.size()==fixed.text.size()&&std::is_sorted(fixed.map.begin(),fixed.map.end()));
  }
  // The same grammatical categories must survive independent full/smart
  // recovery, including a second sentence on the physical continuation row.
  const std::vector<std::pair<U,U>> clauses={
   {U"그녀는 창가에 쌓인 낡은 상자를 거칠게 밀쳐",U"버렸다."},
   {U"그는 가방에서 오래된 편지를 조심스럽게 꺼내",U"보았다."},
   {U"그는 어두운 방에서 오래된 물건을 조심스럽게 집어",U"들었다."},
   {U"그는 마을 언덕 위의 아름다운 야경을 바라보고",U"싶었다."},
   {U"그는 오래된 지도에 표시된 작은 마을을 찾지",U"못했다."},
   {U"그는 도서관에서 가져온 오래된 책을 마저 읽고",U"말았다."},
   {U"그녀는 아침부터 마당에 떨어진 작은 물건을",U"주웠다."},
   {U"그는 맑은 날씨에 바람을 맞으며 들판을 뛰어다니기",U"시작했다."}
  };
  for(const auto& [a,b]:clauses)for(auto mode:{Mode::Full,Mode::Smart}){
   for(const U& extra:{U"",U" 다음 문장이 이어졌다."}){
    U raw=a+U"\n\n "+b+extra;
    auto out=RestoreDocument(raw,{},mode,nullptr,nullptr);
    assert(out.find(a+U" "+b)!=U::npos&&invariant(raw,out));
   }
  }
  const U hyphen=U"The station was unusually quiet that morning.\n\nThe well-\n\nknown guide had arrived earlier.\n\nThe train was leaving the station.\n";
  for(auto mode:{Mode::Full,Mode::Smart})assert(RestoreDocument(hyphen,{},mode,nullptr,nullptr).find(U"The well-known guide")!=U::npos);
 }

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
  assert(o==RestoreDocument(normal,{},m,nullptr,nullptr)+U"\n\n\n"+RestoreDocument(many,{},m,nullptr,nullptr));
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
  assert(output==RestoreDocument(en,{},mode,nullptr,nullptr)+U"\n\n\n"+RestoreDocument(zh,{},mode,nullptr,nullptr)+U"\n\n\n"+RestoreDocument(ja,{},mode,nullptr,nullptr)+U"\n\n\n"+RestoreDocument(many,{},mode,nullptr,nullptr));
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
 // Test2: short auxiliary continuation, and full-document legacy width precedence.
 {
 U split=U"오래된 가방 속에서 발견한 물건을 조심스럽게 만져\n\n보았다.";
 auto tidy=TidyProcess(split,{},nullptr);assert(tidy.find(U"만져 보았다.")!=U::npos);
 for(auto m:{Mode::Full,Mode::Smart}) {
   auto r=RestoreDocument(split,{},m,nullptr,nullptr);assert(r.find(U"만져 보았다.")!=U::npos);
 }
 U legacy=U"漢字 標題\n\n\n";
 U lead=U"  그는 오래된 지도에 그려진 길을 찾아 깊은 숲으로";
 int width=0;for(auto c:lead)width+=hg(c)||han(c)?2:1;
 assert(width<65);lead.append(65-width,U' ');
 for(int k=0;k<120;++k)legacy+=lead+U"\n조심스럽게 걸어갔다. 나무 사이에는 등불이 흔들리고 있었다.\n";
 // Short suffix inside an actually measured physical wrap, plus a
 // padded continuation with extra blank rows and a genuine scene boundary.
 U cutLead=U"  그는 오래된 지도에 그려진 길을 찾아 소리를 질러 댔";
 int cutWidth=0;for(auto c:cutLead)cutWidth+=hg(c)||han(c)?2:1;
 assert(cutWidth<=65);cutLead.insert(6,65-cutWidth,U' ');
 legacy+=cutLead+U"\n다.\n"+lead+U"\n\n\n조심스럽게 걸어갔다.\n"+
         U"  그날의 일은 여기서 끝났다.\n\n\n제2화 새 길\n";
 assert(legacyFixedWidthDocument(legacy));
 // The independent byte-width detector must inspect the original rows.
 assert(!physicalWrapEdits(legacy,Mode::Full,language(legacy)).empty());

 for(auto m:{Mode::Full,Mode::Smart}){
   auto r=RestoreDocument(legacy,{},m,nullptr,nullptr);
   assert(r!=legacy&&invariant(legacy,r)&&r.find(U"숲으로 조심스럽게 걸어갔다.")!=U::npos);
   assert(r.find(U"질러 댔다.")!=U::npos);
   assert(r.find(U"숲으로 조심스럽게 걸어갔다.")!=U::npos);
   // v2.8.3: 복구 결과의 모양은 일반 정리 기본 설정과 같음 (회차 제목 앞은 빈 줄)
   assert(r.find(U"끝났다.\n\n제2화")!=U::npos||r.find(U"끝났다.\n\n\n제2화")!=U::npos);
 }
 }
 // Mixed scripts, protected grapheme clusters, nested wrappers, and symbol rows.
 {
 const std::vector<U> samples={
 U"그는 조\u200B용했다.\uFEFF 그녀는 돌아왔다. 👩‍💻 👍🏽 ❤️ 🇰🇷 1️⃣ (^_^) ㅋㅋ",
 U"《책》 〈제목〉 【상태】 ［항목］ ｛정보｝ 〔주석〕 〖기록〗 『「대화」』",
 U"“그는 ‘괜찮아?’라고 물었다.” James’ book. 007’s code. Dr. Lee paid $3.14.",
 U"◆ ◆ ◆\n※ 참고\n① 첫째\n② 둘째\n| 이름 | 점수 |\n@name https://example.org/a.b",
 U"{{\n    제1권\n}}\n[[\n    제2장\n]]\n【\n    제3화\n】",
 U"그는 길을 걷다가\n\n\n문을 열었다.\n\n「こんにちは！」\n她说：“你好！”"
 };
 for(auto& sample:samples)for(auto m:{Mode::Full,Mode::Smart}){
  check(sample,m);
  auto actual=RestoreDocument(sample,{},m,nullptr,nullptr);
  assert(invariant(sample,actual));
  for(auto token:{U"👩‍💻",U"👍🏽",U"❤️",U"🇰🇷",U"1️⃣",U"007’s",U"3.14",U"(^_^)"}){
   if(sample.find(token)!=U::npos)assert(actual.find(token)!=U::npos);
  }
 }
 for(auto& sample:samples){
  auto actual=TidyProcess(sample,{},nullptr);
  for(auto token:{U"👩‍💻",U"👍🏽",U"❤️",U"🇰🇷",U"1️⃣",U"007’s",U"3.14",U"(^_^)"})
   if(sample.find(token)!=U::npos)assert(actual.find(token)!=U::npos);
 }
 }
 // Independent physical fragments: exact retained spaces, multilingual
 // codepoint rows, local fixed-width fragments and manual-option isolation.
 {
 const std::vector<U> texts={
 U"새벽녘에 유리 공방에서 작은 나침반을 발견했다.",
 U"The brass instrument clicked twice behind the shutters.",
 U"夜明け前に岬の測候所に着いた。窓には薄い灰色の砂が積もっていた。",
 U"遠方的山影逐漸消失在白霧裡，旅人靜靜等候潮水退去。"};
 for(auto& plain:texts){
  U broken;for(auto c:plain){if(!broken.empty())broken+=U"\r\n";broken+=c;}
  auto cuts=continuation_repair::characterRows(broken);assert(cuts.size()==plain.size()-1);
  std::vector<Edit> e;for(auto g:cuts)e.push_back({g.a,g.b,U""});
  assert(apply(broken,e,true).text==plain);
  for(auto m:{Mode::Full,Mode::Smart}){
   auto restored=RestoreDocument(broken,{},m,nullptr,nullptr);
   assert(invariant(broken,restored)&&restored.find(U"\r\n")==U::npos);
   check(broken,m);
  }
  auto normal=TidyProcess(broken,{},nullptr);assert(invariant(plain,normal));
 }
 U cjk=U"夜明け前に岬の測候所に着いた窓には薄い灰色の砂が積もっていた彼女は小さく息を吐いた。それから古い手紙を机の上に置き静かに外の景色を眺めた。";
 U cut;for(size_t i=0;i<cjk.size();i+=12){if(i)cut+=U"\n\n";cut+=cjk.substr(i,12);}
 auto gaps=continuation_repair::fixedShortRows(cut);assert(!gaps.empty());
 std::vector<Edit> cuts;for(auto g:gaps)cuts.push_back({g.a,g.b,U""});
 assert(apply(cut,cuts,true).text==cjk);
 U poem=U"봄\n바\n람\n\n별\n빛\n\n길\n끝";
 assert(continuation_repair::characterRows(poem).empty()&&continuation_repair::fixedShortRows(poem).empty());
 U words=U"싱\n싱\n한\n \n과\n일\n";
 assert(continuation_repair::characterRows(words).empty());
 }
 // v2.7.1 ordinary-only CJK fragment fix; explicit preserve options must
 // not activate the extra preflight and recovery retains its prior rules.
 {
 const std::vector<std::pair<U,U>> rows={
 {U"彼女は小さく息を吐い\n\nた。",U"彼女は小さく息を吐いた。"},
 {U"机にはまだ古い地図があっ\n\n\nた。",U"机にはまだ古い地図があった。"},
 {U"ペ\n\nージを開いた。",U"ページを開いた。"},
 {U"遠方的山影逐漸消失在白霧裡\n\n。",U"遠方的山影逐漸消失在白霧裡。"}};
 for(auto& p:rows){std::vector<int> map;auto out=TidyProcess(p.first,{},nullptr,&map);
  assert(out.find(p.second)!=U::npos&&invariant(p.first,out)&&map.size()==out.size());
 }
 U normal=U"彼女は窓を開けた。\n\n雨が降った。";
 auto out=TidyProcess(normal,{},nullptr);assert(out.find(U"開けた。\n\n雨")!=U::npos);
 }
 // 일정 폭으로 잘린 글(줄마다 빈 줄 포함)은 문장 중간 끊김이 남지 않고, 문장마다 빈 줄인 글은 이 경로를 타지 않음
 for(auto sep:{U"\n",U"\n\n"}){
  U prose=U"바닷가 마을의 작은 우체국에는 창구가 하나뿐이었다. 민서는 매일 아침 그 창구를 열고 먼지를 털었다. 편지를 부치러 오는 사람은 하루에 서너 명이 전부였다. 그래도 그녀는 한 번도 문을 늦게 연 적이 없었다. 그날은 비가 조금 내리고 있었다. 낡은 우산을 든 노인이 천천히 안으로 들어왔다. 손에는 빛이 바랜 봉투 한 장이 들려 있었다.",cut;prose+=U" "+U(prose);
  for(size_t i=0;i<prose.size();i+=16){U l=prose.substr(i,16);while(!l.empty()&&l.back()==U' ')l.pop_back();while(!l.empty()&&l.front()==U' ')l.erase(0,1);if(!cut.empty())cut+=sep;cut+=l;}
  assert(restore_fixed::widthCut(cut));
  for(auto mode:{Mode::Full,Mode::Smart}){std::vector<int> map;auto out=RestoreDocument(cut,{},mode,nullptr,&map);
   assert(restore_fixed::measure(out).open<=2&&restore_fixed::measure(cut).open>=15&&invariant(cut,out)&&map.size()==out.size());
   assert(RestoreDocument(cut,{},mode,nullptr,nullptr)==out);}
 }
 assert(!restore_fixed::widthCut(U(U"비가 왔다.\n\n문을 열었다.\n\n그는 웃었다.\n\n밤이 깊었다.\n\n불을 껐다.\n\n잠이 들었다.\n\n새가 울었다.\n\n아침이 왔다.\n\n길을 나섰다.\n\n해가 떴다.\n\n바람이 불었다.")));
 // v2.7.2: preserve paragraph edges and invisible glyphs; only fix selected padded joins.
 {
  U broken=U"바닷바람에 낡은 등대의 창틀이 덜컹거렸\t\n다. 유리에는 밤새 소금기가 내려앉아 뿌\n\n\n옇게 변해 있었다.\t\n 윤서는 젖은 천으로 유리를 닦\n\n\n으며 멀리 떠 있는 배의 불빛을 세었다. 예상\n\u3000보다 한 척이 적었다.\n\n지하 작업실의 발전기는 일주\n\n일 전부터 불규칙한 소리를 냈다. 정비 일지에\n는 원인을 찾지 못했다는\n\u3000 기록이 남아 있었다.\n\n윤서는 계기판을 가만히 내려다보\n았다. 전압이 서서히 떨\n\n\n어지고 있었다. 그녀는 여분의 배\t\n터리를 꺼내 연결했다.\n\n그런데 무전기에서 웅웅\n\u3000거리는 잡음이 들려왔다. 윤서는 볼륨\t\n을 낮추고 안테나의 각도를 바꾸었다. 잡\t\n음 사이로 알아들을 수 없는 말이 \n\u3000섞여 흘러나왔다.\n\n기상 관측소에는 전날 밤 도착한\n\n\n 자료가 쌓여 있었\n\n다. 자료에는 바\n\n\n람의 방향이 갑자기 \n바뀐 시간이 표시되어 있었다. 관측원은\n\n 그 시간을 지도\n\u3000 위에 옮겨 적었다.\n\n서쪽 창고의 문은 반쯤 열린 \n\n상태였다.\n\n창고 안쪽에는 오래된 밧줄과 기름통이 놓여\t\n 있었다. 밧줄의 한\n쪽 끝은 아직 젖어 \n\n\n있었다. 그 흔적은 사다리 밑에서 \n\u3000끊어졌다.\n\n오후가 되자 바다의 색이 조금씩 \n\u3000달라졌다. 회색이었던 \n\n파도가 푸른빛을 되찾았다.\n\n등대에 돌아온 윤서는 따뜻한 국물\n\n\n을 한 모금 마셨다. 찬바람을 맞은 손이 \n\n조금씩 풀렸다. 그녀\n\n는 책상에 남겨 둔 기록을 다시 펼쳤다\n\n. 기록에는 여전히 설명할 수 없는\n 빈칸이 있었다.\n\n이튿날 구조대가 작은 선착장에 \n도착했다. 구조대원들은 바닥에 장비를 내려놓\n\n고 상황을 물었다.\n\n등대지기와 구조대원은 해\n\n안선을 따라 걸으며\n\n 밤새 남은 흔적을 \n\u3000조사했다. 조수의 높이가 낮아지자 바위\t\n 사이에서 작은 금속 조각이 드러났다. 그 조\n\u3000각에는 선박의 번호가 희미하게 \n\n\n새겨져 있었다.\n\n모든 기록을 정리한 뒤 윤서는 마지막 페이\n지에 날짜를 적었다. 그날의 보고서는 평소보\n\n\n다 두 장이나 길었다.";
  auto tidy=TidyProcess(broken,TidyOptions{},nullptr);
  for(const auto* word:{U"덜컹거렸다.",U"볼륨을",U"잡음 사이로",U"그 조각에는"})
   assert(tidy.find(word)!=U::npos);
  for(auto mode:{Mode::Full,Mode::Smart}){
   for(int variant=0;variant<2;++variant){
    U src=broken;
    if(variant){auto at=src.find(U"잡\t\n");assert(at!=U::npos);src.insert(at+2,1,0x200b);}
    std::vector<int> map;Stats st;auto out=RestoreDocument(src,{},mode,nullptr,&map,&st);
    assert(!st.rejected&&restore_fixed::sameText(src,out));
    assert(out==RestoreDocument(src,{},mode,nullptr,nullptr));
    assert(map.size()==out.size()&&std::is_sorted(map.begin(),map.end()));
    assert(std::count(out.begin(),out.end(),0x200b)==std::count(src.begin(),src.end(),0x200b));
    assert(out.find(U"덜컹거렸다.")!=U::npos&&out.find(U"볼륨을")!=U::npos&&out.find(U"그 조각에는")!=U::npos);
    if(!variant)assert(out.find(U"잡음 사이로")!=U::npos);
   }
  }
 }
 // Physical-margin evidence is learned from unrelated intact tokens,
 // not a title-specific dictionary. Weak-ending syllables, genuine
 // grammatical spaces, and explicit scene breaks are tested independently.
 {
  U raw;std::vector<size_t> cuts,protectedEdges;
  auto width=[](const U& t){int n=0;for(auto c:t)n+=hg(c)?2:1;return n;};
  auto left=[&](const U& tail){
   U p=U"새벽부터 사람들은 오래된 마을을 지나며";
   while(width(p+U" "+tail)<74)p+=U" 또";
   return U" "+p+U" "+tail;
  };
  auto row=[&](const U& t){raw+=t+U"\n\n";};
  for(int i=0;i<25;++i){
   for(int k=0;k<4;++k){row(left(U"기록을"));row(U" 살펴보았다.");}
   const U l=i%2?U"다":U"가까",r=i%2?U"른":U"운";
   raw+=left(l);cuts.push_back(raw.size());raw+=U"\n\n "+r+U" 장소를 찾아갔다.\n\n";
   row(U" 그들은 "+l+r+U" 장소에 표시를 남겼다.");
   if(i%5==0){
    for(const auto& pair:std::vector<std::pair<U,U>>{{U"군인",U"들로"},{U"학생",U"에게서"},{U"나무",U"로만"}}){
     raw+=left(pair.first);cuts.push_back(raw.size());raw+=U"\n\n "+pair.second+U" 보이는 모양을 살펴보았다.\n\n";
     row(U" 문서에는 "+pair.first+pair.second+U" 기록된 흔적이 남아 있었다.");
    }
    for(const auto& pair:std::vector<std::pair<U,U>>{{U"한",U"명"},{U"두",U"마리"}}){
     raw+=left(pair.first);protectedEdges.push_back(raw.size());raw+=U"\n\n "+pair.second+U" 있었다.\n\n";
     row(U" 기록에는 "+pair.first+U" "+pair.second+U" 남아 있었다.");
    }
    raw+=left(U"갈");protectedEdges.push_back(raw.size());raw+=U"\n\n 수 있는 곳을 확인했다.\n\n";
    row(U" 그곳은 갈 수 있는 장소였다.");
    for(const auto& pair:std::vector<std::pair<U,U>>{{U"큰",U"손이었다."},{U"지난",U"지 오래였다."},{U"좋아진",U"게 분명했다."}}){
     raw+=left(pair.first);protectedEdges.push_back(raw.size());raw+=U"\n\n "+pair.second+U"\n\n";
    }

    raw+=left(l);protectedEdges.push_back(raw.size());raw+=U"\n\n\n "+r+U" 장소를 찾아갔다.\n\n";
   }
  }
  auto collected=TidyCollectBoundaryEvidence(raw);
  auto evidence=collected.additional;
  // Each physical edge is present in the same original-coordinate plan.
  for(auto p:collected.physical)assert(std::any_of(evidence.begin(),evidence.end(),
      [&](auto g){return g.a==p.a&&g.b==p.b&&g.space==p.space&&g.breakOnly==p.breakOnly;}));
  auto has=[&](size_t p){return std::any_of(evidence.begin(),evidence.end(),[&](auto e){return e.a==p&&!e.space;});};
  for(size_t p:cuts)assert(has(p));
  for(size_t p:protectedEdges)assert(!has(p));
  auto verify=[&](const U& result,const std::vector<int>& map){
   assert(invariant(raw,result)&&map.size()==result.size());
   for(size_t p:cuts){
    auto at=std::find(map.begin(),map.end(),int(p-1));
    assert(at!=map.end()&&at+1!=map.end()&&*(at+1)==int(p+3));
   }
  };
  for(int split=0;split<3;++split)for(int blank=0;blank<3;++blank){
   TidyOptions opt;opt.splitMode=split;opt.blankMode=blank;std::vector<int> map;
   auto result=TidyProcess(raw,opt,nullptr,&map);verify(result,map);
   assert(result==TidyProcess(raw,opt,nullptr));
  }
  for(auto mode:{Mode::Full,Mode::Smart}){
   std::vector<int> map;auto result=RestoreDocument(raw,{},mode,nullptr,&map);verify(result,map);
  }
 }
 // Document-internal evidence for unfamiliar (non-dictionary) surface forms.
 // Exactly two independent unbroken witnesses are sufficient at a verified
 // margin when both fragments are otherwise not independent words.
 {
  U raw;std::vector<size_t> cuts;
  auto width=[](const U& t){int n=0;for(auto c:t)n+=hg(c)?2:1;return n;};
  auto row=[&](const U& t){raw+=U" "+t+U"\n\n";};
  auto wrap=[&](const U& tail,const U& r){
   U l=U"새벽부터 사람들은 오래된 마을을 지나며";
   while(width(l+U" "+tail)<75)l+=U" 또";
   raw+=U" "+l+U" "+tail;cuts.push_back(raw.size());raw+=U"\n\n "+r+U" 길을 지나갔다.\n\n";
  };
  for(int i=0;i<55;++i){
   // Sustained physical margin with independent finished rows.
   U l=U"새벽부터 사람들은 오래된 마을을 지나며";
   while(width(l+U" 기록을")<75)l+=U" 또";
   row(l+U" 기록을");row(U"살펴보았다.");
   if(i==15||i==35){
    wrap(U"레프탄",U"티온즈");
    row(U"그들은 레프탄티온즈 이름을 확인했다.");
   }
   if(i%5==0){row(U"표본 레프탄 이름은 따로 기록했다.");row(U"표본 티온즈 이름은 따로 기록했다.");}
  }
  auto e=TidyCollectBoundaryEvidence(raw);
  for(size_t p:cuts)assert(std::any_of(e.physical.begin(),e.physical.end(),
     [&](auto g){return g.a==p&&!g.space;}));
  for(int split=0;split<3;++split)for(int blank=0;blank<3;++blank){
   TidyOptions opt;opt.splitMode=split;opt.blankMode=blank;
   std::vector<int> m;auto result=TidyProcess(raw,opt,nullptr,&m);
   assert(invariant(raw,result)&&m.size()==result.size());
   for(size_t p:cuts){auto at=std::find(m.begin(),m.end(),int(p-1));assert(at!=m.end()&&at+1!=m.end()&&*(at+1)==int(p+3));}
  }
 }
 // An incomplete tense-marked syllable survives arbitrary physical
 // indentation. This evidence is shared by both engines and all paragraph
 // layout policies, but cannot cross a deliberately wider scene break.
 {
  U raw=U"그날 사람들은 오랫동안 소식이 오기를 기다리고 있었   \n      고, 마침내 편지가 도착했다.\n\n";
  size_t cut=raw.find(U"   \n");
  auto evidence=TidyCollectBoundaryEvidence(raw);
  assert(std::any_of(evidence.additional.begin(),evidence.additional.end(),[&](auto g){return g.a==cut&&!g.space&&!g.breakOnly;}));
  auto check=[&](const U& out){assert(invariant(raw,out)&&out.find(U"있었고,")!=U::npos);};
  for(int split=0;split<3;++split)for(int blank=0;blank<3;++blank){
   TidyOptions opt;opt.splitMode=split;opt.blankMode=blank;
   check(TidyProcess(raw,opt,nullptr));
  }
  for(auto mode:{Mode::Full,Mode::Smart})check(RestoreDocument(raw,{},mode,nullptr,nullptr));
  U scene=U"그날 사람들은 오랫동안 소식이 오기를 기다리고 있었\n\n\n고, 마침내 편지가 도착했다.";
  auto safe=TidyCollectBoundaryEvidence(scene);
  assert(std::none_of(safe.additional.begin(),safe.additional.end(),[](auto g){return !g.space&&!g.breakOnly;}));
 }
 // Existing mixed-layout prose is not evidence of lost paragraph breaks.
 // The same-mode second pass must preserve the complete layout.
 {
  std::mt19937 layoutRng(987);
  const std::vector<U> words={U"조용히",U"천천히",U"작은",U"길을",U"따라",U"오래된",U"나무를",U"바라보며",U"잠시",U"생각을",U"정리하고",U"주변을",U"살피며"};
  U clean;
  for(int i=0;i<32;++i){
   int sentences=1+layoutRng()%5;
   for(int j=0;j<sentences;++j){
    clean+=U"그는";
    int n=2+layoutRng()%14;
    for(int k=0;k<n;++k)clean+=U" "+words[layoutRng()%words.size()];
    clean+=U" 걸었다.\n";
   }
   if(i!=31)clean+=U"\n";
  }
  for(int split=0;split<3;++split)for(int blank=0;blank<3;++blank){
   TidyOptions opt;opt.splitMode=split;opt.blankMode=blank;
   auto first=TidyProcess(clean,opt,nullptr);
   assert(first==clean&&TidyProcess(first,opt,nullptr)==first);
  }
  for(auto mode:{Mode::Full,Mode::Smart}){
   std::vector<int> map;auto first=RestoreDocument(clean,{},mode,nullptr,&map);
   assert(first==clean&&RestoreDocument(first,{},mode,nullptr,nullptr)==first);
   assert(map.size()==first.size()&&std::is_sorted(map.begin(),map.end()));
  }
 }
 // Canonical sentence-line output can have sustained single-line groups
 // and bracketed dialogue. Its source profile must not reinterpret those
 // groups as missing paragraph gaps on a second pass.
 {
  std::mt19937 rng(19);
  const std::vector<U> words={U"천천히",U"조용히",U"작은",U"길을",U"따라",U"오래된",U"나무를",U"바라보며",U"잠시",U"생각을",U"정리하고",U"주변을",U"살피며"};
  U clean;
  for(int i=0;i<520;++i){
   U line=U"그는";
   int n=3+rng()%22;
   for(int k=0;k<n;++k)line+=U" "+words[rng()%words.size()];
   line+=U" 걸었다.";
   if(i%3==0)line=U"["+line+U"]";
   clean+=line+U"\n";
   if(i>=250&&i<519)clean+=U"\n";
  }
  for(int blank=0;blank<3;++blank){
   TidyOptions opt;opt.blankMode=blank;
   std::vector<int> map;
   auto first=TidyProcess(clean,opt,nullptr,&map);
   assert(first==clean&&TidyProcess(first,opt,nullptr)==first);
   assert(map.size()==first.size()&&std::is_sorted(map.begin(),map.end()));
  }
 }
 // A badly torn region must not dictate the formatting of an already
 // complete sentence-line region elsewhere in the same source.
 {
  std::mt19937 rng(123);
  const std::vector<U> words={U"조용히",U"천천히",U"작은",U"길을",U"따라",U"오래된",U"나무를",U"바라보며",U"잠시",U"생각을",U"정리하고",U"주변을",U"살피며"};
  U damaged,clean,interior;
  for(int i=0;i<50;++i)damaged+=U"가\n\n 도\n록\n 서\n\n";
  for(int i=0;i<100;++i){
   U row=U"그는";
   int n=4+rng()%11;
   for(int j=0;j<n;++j)row+=U" "+words[rng()%words.size()];
   row+=U" 걸었다.\n";if(i%3==0)row+=U"\n";
   clean+=row;if(i>=20&&i<80)interior+=row;
  }
  U source=damaged+clean+damaged;
  TidyOptions opt;opt.blankMode=2;
  auto first=TidyProcess(source,opt,nullptr);
  assert(invariant(source,first)&&first.find(interior)!=U::npos);
  assert(TidyProcess(first,opt,nullptr)==first);
 }
 std::cout<<"24 basic + 2000 randomized Unicode/punctuation integrity/map/no-map/OFF checks, multilingual recovery and merged-file isolation PASS\n";
}


