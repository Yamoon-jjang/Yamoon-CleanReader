#include "../src/restore_adapter.h"
#include <iostream>
#include <iterator>
#include <codecvt>
#include <locale>
int main(int argc,char**argv){
 std::wstring_convert<std::codecvt_utf8<char32_t>,char32_t> cv;
 std::string bytes((std::istreambuf_iterator<char>(std::cin)),{});
 auto s=cv.from_bytes(bytes);
 auto mode=argc>1&&std::string(argv[1])=="smart"?paragraph_restore::Mode::Smart:argc>1&&std::string(argv[1])=="off"?paragraph_restore::Mode::Off:paragraph_restore::Mode::Full;
 std::vector<int> map;paragraph_restore::Stats stats;
 auto text=RestoreDocument(s,{},mode,nullptr,&map,&stats);
 auto no=RestoreDocument(s,{},mode,nullptr,nullptr);
 if(stats.rejected||text!=no||!paragraph_restore::invariant(s,text))return 4;
 if(map.size()!=text.size()||!std::is_sorted(map.begin(),map.end()))return 3;
 for(size_t i=0;i<text.size();++i)if(!paragraph_restore::ws(text[i])&&(map[i]<0||size_t(map[i])>=s.size()||s[map[i]]!=text[i]))return 5;
 std::cout<<cv.to_bytes(text);
}
