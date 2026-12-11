#include "../ai_exports.hpp"
#include "../market_clearing.hpp"
#include <iostream>
#include <stdexcept>
int main() {
    const auto check=[](bool pass,const char* why){if(!pass)throw std::runtime_error(why);};
    auto plan=hoi5::exportPortfolio({{"gold",100.,1000.,0.,100.},{"food",20.,1.,20.,100.}},20.,20.);
    check(hoi5::value(plan,"food")==20. && hoi5::value(plan,"gold")==0.,"Outside gold buyer displaced another country's food demand");
    plan=hoi5::exportPortfolio({{"gold",100.,1000.,0.,0.},{"food",20.,1.,10.,0.}},20.,20.);
    check(hoi5::value(plan,"gold")==0. && hoi5::value(plan,"food")==10.,"Unsellable stock occupied export capacity");
    plan=hoi5::exportPortfolio({{"gold",100.,1000.,0.,100.},{"food",20.,1.,10.,100.}},100.,5.);
    check(hoi5::value(plan,"food")==10. && hoi5::value(plan,"gold")==5.,"Shared external transport cap was spent per resource");
    hoi5::MarketRules rules;
    rules.allowed=[](int a,int b){return a!=b;};rules.priority=[](int,int){return 0;};
    rules.price=[](auto,int,int){return 1.;};rules.externalPrice=[](auto,bool,int){return 1.;};
    rules.budget=[](int){return 1e6;};rules.stock=[](int,auto){return 100.;};
    rules.freeStorage=[](int,auto){return 1e6;};rules.bucket=[](auto){return "raw";};rules.externalAccess=[](int){return true;};
    rules.externalDemand["food"]=1e6;rules.externalSupply["food"]=1e6;
    const std::vector<hoi5::MarketOrder> orders{{0,"food",true,60.},{1,"food",false,100.},{2,"food",true,60.}};
    auto cleared=hoi5::clearMarket(orders,rules,0);
    double local[3]{},outside=0.;bool externalSeen=false;
    for(const auto& fill:cleared.fills) {
        if(fill.buyer && fill.seller){check(!externalSeen,"External market executed ahead of country deals");local[*fill.buyer]+=fill.amount;}
        else {externalSeen=true;outside+=fill.amount;}
    }
    check(local[0]==50. && local[2]==50. && outside==20.,"Domestic scarcity was not shared before outside backfill");
    std::cout<<"Country-first clearing, proportional shortage sharing and demand-backed export portfolios passed\n";
}
