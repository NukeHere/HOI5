#include "../production_step.hpp"
#include <random>
#include <iostream>
#include <stdexcept>
int main() {
    std::mt19937 rng(918273);std::uniform_real_distribution<double> quantity(0.,1000.);
    for(int test=0;test<200;++test) {
        hoi5::Production model;model.nationalPlan=test%2;
        hoi5::ProductionLine a;a.recipe="consumer_goods";a.plannedUnits=100.;a.inputs={{"steel",300.}};a.outputs={{"consumer_goods",600.}};
        hoi5::ProductionLine b;b.recipe="tank";b.plannedUnits=2.;b.inputs={{"steel",200.}};b.outputs={{"tank",20.},{"spare_parts",30.}};
        model.lines={a,b};model.passive[hoi5::raw].outputs={{"iron_ore",400.}};
        model[hoi5::raw].outputs={{"iron_ore",400.}};
        hoi5::Stockpile capacity,opening,reserve;
        for(auto bucket:hoi5::storageBuckets)capacity[bucket]=quantity(rng);
        for(auto key:{"iron_ore","steel","tank","consumer_goods","spare_parts","vehicle:1"})opening[key]=quantity(rng);
        reserve["steel"]=quantity(rng);reserve["tank"]=quantity(rng);
        auto expected=opening;hoi5::Stockpile held,buckets;
        for(auto [key,amount]:reserve){const double n=std::min(amount,hoi5::value(expected,key));expected[key]-=n;held[key]=n;buckets[hoi5::storageBucket(key)]+=n;}
        hoi5::runProduction(model,expected,6,[&](auto key,double amount){const double n=std::min(amount,std::max(0.,hoi5::freeStorage(capacity,expected,key)-hoi5::value(buckets,hoi5::storageBucket(key))));expected[key]+=n;return n;});
        for(auto [key,amount]:held)expected[key]+=amount;
        const auto actual=hoi5::calculateProductionStep(model,capacity,opening,reserve,6);
        for(auto [key,amount]:expected)if(std::abs(amount-hoi5::value(actual.stocks,key))>1e-7)throw std::runtime_error("Storage optimization changed production output");
        for(auto [key,amount]:actual.stocks)if(std::abs(amount-hoi5::value(expected,key))>1e-7)throw std::runtime_error("Unexpected production stock");
    }
    std::cout<<"200 constrained national/passive production cases match reference storage accounting\n";
}
