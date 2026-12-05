#pragma once
#include "prototype_core.hpp"
#include <map>
namespace hoi5::visual {
struct GroundScar {std::uint64_t id{};Point position;int kind=1;double birth{};};
inline double blastRadius(int kind){return kind==2?135.:kind==3?56.:21.;}
struct WorldVisualState {
    std::uint64_t nextId=1,revision{};
    std::map<int,std::vector<GroundScar>> scars;
    std::deque<GroundScar> effects;
    void record(int tile,Point position,int kind,double seconds){
        GroundScar impact{nextId++,position,std::clamp(kind,1,3),seconds};
        scars[tile].push_back(impact);effects.push_back(impact);++revision;
        while(!effects.empty()&&(seconds-effects.front().birth>60||effects.size()>128))effects.pop_front();
    }
};
}
