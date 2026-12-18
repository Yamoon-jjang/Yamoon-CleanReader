#pragma once
#include "continuation_repair.h"
// Ordinary automatic cleanup only: clear East Asian word/sentence fragments.
// The recovery engine does not call this function and no shared rule changes.
inline std::vector<continuation_repair::Gap> normalEastFragmentGaps(const std::u32string& src) {
    using continuation_repair::Gap; using continuation_repair::V;
    struct Row {size_t a,b;};
    std::vector<Row> rows;std::vector<Gap> gaps;
    const auto series=chapseries::detect(src);
    for(size_t a=0;a<src.size();) {
        size_t n=src.find(U'\n',a);if(n==std::u32string::npos)n=src.size();
        size_t x=a,y=n;while(x<y&&continuation_repair::ws(src[x]))++x;
        while(y>x&&continuation_repair::ws(src[y-1]))--y;
        if(x<y)rows.push_back({x,y});
        a=n==src.size()?n:n+1;
    }
    auto kana=[](char32_t c){return (c>=0x3041&&c<=0x309f)||(c>=0x30a1&&c<=0x30ff);};
    auto katakana=[](char32_t c){return c>=0x30a1&&c<=0x30fa;};
    for(size_t i=1;i<rows.size();++i){
        Row l=rows[i-1],r=rows[i];V a(src.data()+l.a,l.b-l.a),b(src.data()+r.a,r.b-r.a);
        size_t nl=0;for(size_t j=l.b;j<r.a;++j)nl+=src[j]==U'\n';
        if(!nl||nl>3||continuation_repair::structural(a,series)||continuation_repair::structural(b,series)||
           continuation_repair::terminal(a)||continuation_repair::quoteStart(b)||continuation_repair::quoteEnd(a))continue;
        size_t east=0,jp=0,ko=0,lat=0;
        for(char32_t c:a){east+=continuation_repair::fragmentEast(c);jp+=kana(c);ko+=continuation_repair::hg(c);lat+=(c>=U'A'&&c<=U'Z')||(c>=U'a'&&c<=U'z');}
        if(ko||lat||!continuation_repair::fragmentEast(a.back()))continue;
        // A period occupying its own CJK physical row or a katakana long
        // vowel marker cannot begin a separate normal prose paragraph.
        bool punctuation=east>=4&&(b==U"。"||b==U"！"||b==U"？");
        bool lengthMark=katakana(a.back())&&b.front()==U'ー'&&b.size()>=2&&katakana(b[1]);
        bool ending=jp>=2&&east>=6&&kana(a.back())&&
          (b==U"た。"||b==U"った。"||b==U"ていた。"||b==U"でいた。"||b==U"なかった。"||
           b==U"ました。"||b==U"ません。"||b==U"た！"||b==U"た？");
        if(punctuation||lengthMark||ending)gaps.push_back({l.b,r.a});
    }
    return gaps;
}
