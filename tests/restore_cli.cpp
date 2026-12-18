#include "../src/paragraph_restore.h"
#include <iostream>
#include <iterator>
#include <codecvt>
#include <locale>
int main(int argc,char**argv){
 std::wstring_convert<std::codecvt_utf8<char32_t>,char32_t> cv;
 std::string bytes((std::istreambuf_iterator<char>(std::cin)),{});
 auto s=cv.from_bytes(bytes);
 auto mode=argc>1&&std::string(argv[1])=="smart"?paragraph_restore::Mode::Smart:argc>1&&std::string(argv[1])=="off"?paragraph_restore::Mode::Off:paragraph_restore::Mode::Full;
 auto r=paragraph_restore::process(s,mode,true);
 if(r.stats.rejected)return 2;
 auto no=paragraph_restore::process(s,mode,false);if(no.text!=r.text||!no.map.empty()||!paragraph_restore::invariant(s,r.text))return 4;
 for(size_t i=0;i<r.text.size();++i)if(!paragraph_restore::ws(r.text[i])&&(r.map[i]<0||size_t(r.map[i])>=s.size()||s[r.map[i]]!=r.text[i]))return 5;
 if(r.map.size()!=r.text.size()||!std::is_sorted(r.map.begin(),r.map.end()))return 3;
 std::cout<<cv.to_bytes(r.text);
}
