#include "../src/paragraph_restore.h"
#include <iostream>
#include <iterator>
#include <codecvt>
#include <locale>
int main(int argc,char**argv){
 std::wstring_convert<std::codecvt_utf8<char32_t>,char32_t> cv;
 std::string bytes((std::istreambuf_iterator<char>(std::cin)),{});
 auto s=cv.from_bytes(bytes);
 auto mode=argc>1&&std::string(argv[1])=="smart"?paragraph_restore::Mode::Smart:paragraph_restore::Mode::Full;
 auto r=paragraph_restore::process(s,mode,true);
 if(r.stats.rejected)return 2;
 if(r.map.size()!=r.text.size()||!std::is_sorted(r.map.begin(),r.map.end()))return 3;
 std::cout<<cv.to_bytes(r.text);
}
