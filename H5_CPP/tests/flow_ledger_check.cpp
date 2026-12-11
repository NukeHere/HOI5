#include "../ai_flow.hpp"
#include <cmath>
#include <stdexcept>
int main() {
    const auto require=[](bool ok){if(!ok)throw std::runtime_error("Observed flow-rate regression");};
    hoi5::FlowLedger ledger;ledger.sample(1,0.);
    ledger.advance(1,168.);
    ledger.record(1,hoi5::FlowKind::output,"food",720.);
    ledger.record(1,hoi5::FlowKind::import,"iron_ore",168.,2);
    ledger.record(1,hoi5::FlowKind::export_,"chemicals",84.,3);
    int count=0;double imports=0.,exports=0.;
    const double hours=ledger.visitObservedRates(1,168.,[&](const auto& key,double rate) {
        ++count;if(std::get<0>(key)==hoi5::FlowKind::import)imports+=rate;else exports+=rate;
    },true,120.);
    require(hours==168. && count==2 && imports==720. && exports==360.);
    const auto all=ledger.observedRates(1,168.);
    require(all.first.size()==3 && std::abs(all.first.at({hoi5::FlowKind::output,"food",-1})-720.*720./168.)<1e-9);
    count=0;require(ledger.visitObservedRates(1,168.,[&](const auto&,double){++count;},true,200.)==168. && count==0);
    require(ledger.visitObservedRates(2,168.,[&](const auto&,double){++count;})==0. && count==0);
    hoi5::FlowLedger fresh;fresh.sample(1,0.);
    require(fresh.observedRates(1,0.).first.empty());
}
