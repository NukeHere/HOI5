#include "../ai_strategy.hpp"
#include <iostream>
#include <stdexcept>
int main() {
    using namespace hoi5;
    const auto check=[](bool pass,const char* why){if(!pass)throw std::runtime_error(why);};
    StrategicPersonality first,second,other;
    first.generate(918273,1);second.generate(918273,1);other.generate(918273,2);
    check(first.values==second.values,"personality must survive seeded replay");
    check(first.values!=other.values,"neighbours must not receive identical personality");
    for(unsigned seed=0;seed<1000;++seed) {
        first.generate(seed,seed%15);
        for(double value:first.values)check(std::isfinite(value) && value>=0 && value<=1,"invalid personality");
    }
    StrategicMemory brief,longLived;brief.grievance=longLived.grievance=1.;
    brief.decay(8760,0.);longLived.decay(8760,1.);
    check(brief.grievance<longLived.grievance && brief.grievance>0.,"grievance persistence should depend on character");
    const auto before=brief.grievance;brief.decay(8760,0.);check(brief.grievance==before,"same-hour review must not decay twice");
    check(!strategicMaySwitch(100,110) && strategicMaySwitch(100,120),"hysteresis must reject small fluctuations");
    StrategicCampaign campaign;
    for(int i=0;i<10000;++i)campaign.record({i,1,2,3,4,StrategicReason::selected,0.});
    check(campaign.events.size()==8192 && campaign.events.back().hour==9999,"diagnostic history must stay bounded");
    check(strategicNames.size()==std::size_t(StrategicKind::count),"catalog mismatch");
    std::cout<<"strategy personality, memory, hysteresis and bounded history passed\n";
}
