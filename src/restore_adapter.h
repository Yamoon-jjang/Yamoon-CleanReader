// Adapter boundary: no UI state, no TidyOptions, no legacy engine execution.
#pragma once
#include "engine.h"
#include "paragraph_restore.h"
#include "restore_layout.h"
inline std::u32string RestoreDocument(const std::u32string& text, const std::vector<size_t>& bounds,
                                      paragraph_restore::Mode mode, TidyReport* report, std::vector<int>* map,
                                      paragraph_restore::Stats* stats=nullptr) {
    using namespace paragraph_restore;
    U out; if(map)map->clear(); Stats sum;
    auto append=[&](size_t a,size_t b,bool restore){
        auto r=process(text.substr(a,b-a),restore?mode:Mode::Off,map!=nullptr);
        if(restore&&mode!=Mode::Off){
            if(legacyFixedWidthDocument(text.substr(a,b-a)))r=formatLegacySpacing(std::move(r),map!=nullptr);
            r=formatRecoveredSentences(std::move(r),map!=nullptr);
        }
        bool seen=false;int gap=0;for(auto c:r.text){if(c==U'\n'){++gap;continue;}if(ws(c))continue;if(!seen||gap)++sum.paragraphs;seen=true;gap=0;}
        out+=r.text;
        if(map)for(int i:r.map)map->push_back(i+int(a));
        sum.edits+=r.stats.edits;sum.joined+=r.stats.joined;
        sum.unsupported|=r.stats.unsupported;sum.rejected|=r.stats.rejected;
    };
    // Merged files never share a recovery context. Retain their original delimiters.
    bool valid=bounds.size()>1&&bounds.front()==0;
    for(size_t i=1;i<bounds.size()&&valid;++i)
        valid=bounds[i]>=bounds[i-1]+3&&bounds[i]<=text.size()&&text.compare(bounds[i]-3,3,U"\n\n\n")==0;
    if(valid){
        for(size_t i=0;i<bounds.size();++i){
            size_t b=i+1<bounds.size()?bounds[i+1]-3:text.size();
            append(bounds[i],b,true);
            if(i+1<bounds.size())append(b,b+3,false);
        }
    }else if(bounds.size()>1){
        append(0,text.size(),false);sum.rejected=true;
    }else append(0,text.size(),true);
    sum.lines=text.empty()?0:int(std::count(text.begin(),text.end(),U'\n')+1);
    if(report){*report=TidyReport{};report->inLines=sum.lines;report->outParas=sum.paragraphs;int nonempty=0;bool content=false;for(auto c:text){if(c==U'\n'){if(content)++nonempty;content=false;}else if(!ws(c))content=true;}if(content)++nonempty;report->textLines=nonempty;report->joined=sum.joined>0;}
    if(stats)*stats=sum;
    return out;
}

