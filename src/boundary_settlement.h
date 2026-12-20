// A bounded canonical boundary policy shared by the two independent engines.
// Only validated whitespace changes may advance a state. A two- or
// multi-state cycle has one deterministic representative; an unproved or
// over-budget sequence retains the first accepted engine result.
#pragma once
#include <algorithm>
#include <cstddef>
#include <vector>
#include <utility>
namespace boundary_settlement {
// Paragraph-versus-sentence line layout is not identifiable from an isolated
// excerpt. Require a substantial document context before re-evaluating the
// presentation of an already reconstructed result. Small inputs retain the
// original single reconstruction and all its deliberately protected gaps.
template<class Text,class Space>
bool hasDocumentContext(const Text& text,Space space){
    size_t rows=0;bool content=false;
    for(auto c:text){
        if(c==U'\n'){if(content&&++rows>=100)return true;content=false;}
        else if(!space(c))content=true;
    }
    return content&&rows>=99;
}
template<class Text,class Space>
bool sameContent(const Text& a,const Text& b,Space space){
    size_t i=0,j=0;
    for(;;){
        while(i<a.size()&&space(a[i]))++i;
        while(j<b.size()&&space(b[j]))++j;
        if(i==a.size()||j==b.size())return i==a.size()&&j==b.size();
        if(a[i++]!=b[j++])return false;
    }
}
template<class State,class Step>
State settle(State first,Step step){
    std::vector<State> history;
    history.push_back(std::move(first));
    constexpr size_t maxStates=6;
    for(size_t pass=1;pass<=maxStates;++pass){
        State next;
        if(!step(history.back(),next))return std::move(history.front());
        if(next.text==history.back().text)return std::move(history.back());
        for(size_t i=0;i<history.size();++i)if(next.text==history[i].text){
            // All states in the cycle have identical non-space content.
            // Prefer fewer newlines, then lexicographic order, independently
            // of which of its states was the input on this invocation.
            auto less=[](const State& a,const State& b){
                auto x=std::count(a.text.begin(),a.text.end(),U'\n');
                auto y=std::count(b.text.begin(),b.text.end(),U'\n');
                return x!=y?x<y:a.text<b.text;
            };
            auto best=std::min_element(history.begin()+i,history.end(),less);
            return std::move(*best);
        }
        if(pass==maxStates)break;
        history.push_back(std::move(next));
    }
    return std::move(history.front());
}
}
