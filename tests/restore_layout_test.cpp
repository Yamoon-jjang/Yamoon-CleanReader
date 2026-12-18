#include "../src/engine.cpp"  // RestoreDocument가 일반 엔진 결과와 견주므로 함께 빌드
#include "../src/restore_adapter.h"
#include <cassert>
#include <iostream>
using namespace paragraph_restore;
int main(){
 struct C {U in,expected;};
 const std::vector<C> c={
 {U"그는 문을 열었다. 바람이 불었다.\n\n그녀는 떠났다. 다시 돌아왔다.",U"그는 문을 열었다.\n바람이 불었다.\n\n그녀는 떠났다.\n다시 돌아왔다."},
 {U"그는 문을 열었다.바람이 불었다.",U"그는 문을 열었다.\n바람이 불었다."},
 {U"왔나? 그렇다! 우리는 출발했다.",U"왔나?\n그렇다!\n우리는 출발했다."},
 {U"그는 3.14를 적었다. 다시 보았다.",U"그는 3.14를 적었다.\n다시 보았다."},
 {U"她推开门。风吹了进来。",U"她推开门。\n风吹了进来。"},
 {U"彼は扉を開けた。風が吹いてきた。",U"彼は扉を開けた。\n風が吹いてきた。"},
 {U"Dr. Kim wrote 3.14. He smiled.",U"Dr. Kim wrote 3.14.\nHe smiled."},
 {U"Mr. A. visited the U.S.A. He returned.",U"Mr. A. visited the U.S.A. He returned."},
 {U"James' book was here. Don't touch it.",U"James' book was here.\nDon't touch it."},
 {U"007’s code was checked. He went home.",U"007’s code was checked.\nHe went home."},
 {U"“그래.” 그는 말했다. 뒤돌아섰다.",U"“그래.” 그는 말했다.\n뒤돌아섰다."},
 {U"[나를 구해줘! 그냥 내버려두지 마…….] ",U"[나를 구해줘! 그냥 내버려두지 마…….] "},
 {U"그는 (잠시 멈췄다.) 다시 걸었다. 고개를 들었다.",U"그는 (잠시 멈췄다.) 다시 걸었다.\n고개를 들었다."},
 {U"그는 <고전(古典)>을 읽었다. 다시 책을 덮었다.",U"그는 <고전(古典)>을 읽었다.\n다시 책을 덮었다."},
 {U"그는 조\u200B용했다.\uFEFF 그녀는 돌아왔다.",U"그는 조\u200B용했다.\uFEFF\n그녀는 돌아왔다."},
 {U"그는 👩‍💻와 인사했다. 친구는 👍🏽를 보냈다.",U"그는 👩‍💻와 인사했다.\n친구는 👍🏽를 보냈다."},
 {U"그는 【《책（초판）》】을 펼쳤다. 다시 덮었다.",U"그는 【《책（초판）》】을 펼쳤다.\n다시 덮었다."},
 {U"彼は『「本当？」』と答えた。彼女は笑った。",U"彼は『「本当？」』と答えた。\n彼女は笑った。"},
 {U"她读了《书名（新版）》！然后回家。",U"她读了《书名（新版）》！\n然后回家。"},
 {U"그는… 잠시 침묵했다. 그리고 떠났다.",U"그는… 잠시 침묵했다.\n그리고 떠났다."},
 {U"그는... 잠시 침묵했다. 그리고 떠났다.",U"그는... 잠시 침묵했다.\n그리고 떠났다."},
 {U"Chapter 1. The Beginning",U"Chapter 1. The Beginning"},
 {U"1. 항목입니다. 설명입니다.",U"1. 항목입니다. 설명입니다."},
 {U"https://example.org/test. 다음 내용.",U"https://example.org/test. 다음 내용."},
 {U"status: Ready. Waiting.",U"status: Ready. Waiting."},
 {U"{\"content\": \"Hello. World.\"}",U"{\"content\": \"Hello. World.\"}"},
 {U"그는 문을 열었다. “다음 내용",U"그는 문을 열었다. “다음 내용"},
 {U"***\n\n{{제1권}}\n\n문장입니다. 끝입니다.",U"***\n\n{{제1권}}\n\n문장입니다.\n끝입니다."},
 {U"문장입니다.\r\n\r\n다음 문장이다. 마지막 문장이다.",U"문장입니다.\r\n\r\n다음 문장이다.\n마지막 문장이다."}
 };
 for(auto& x:c){auto r=formatRecoveredSentences(apply(x.in,{},true),true);if(r.text!=x.expected){std::cerr<<"failed case "<<(&x-&c[0])<<"\n";return 2;}
 assert(invariant(x.in,r.text));assert(r.map.size()==r.text.size()&&std::is_sorted(r.map.begin(),r.map.end()));
 for(size_t i=0;i<r.text.size();++i)if(!ws(r.text[i]))assert(x.in[r.map[i]]==r.text[i]);
 assert(formatRecoveredSentences(apply(r.text,{},false),false).text==r.text);}
 for(auto m:{Mode::Full,Mode::Smart}){U s=c[0].in;std::vector<int> map;TidyReport rep;
 auto expected=formatRecoveredSentences(process(s,m),true).text;
 assert(RestoreDocument(s,{},m,&rep,&map)==expected);
 assert(RestoreDocument(s,{},Mode::Off,nullptr,nullptr)==s);}
 std::cout<<c.size()<<" sentence layout cases and adapter/isolation/map/idempotence PASS\n";
}

