#pragma once
#include "starting_economy.hpp"
#include <algorithm>
#include <vector>
namespace hoi5 {
struct ExportOpportunity {
    std::string_view resource;
    double available{},price{},countryDemand{},externalDemand{};
};
// Countries reserve transport first; the outside world can use only the rest.
inline Stockpile exportPortfolio(std::vector<ExportOpportunity> opportunities,double capacity,double externalCapacity) {
    Stockpile result;
    std::ranges::sort(opportunities,[](const auto& a,const auto& b) {
        return a.price!=b.price?a.price>b.price:a.resource<b.resource;
    });
    double remaining=std::max(0.,capacity),outside=std::max(0.,externalCapacity);
    for(const auto& offer:opportunities) {
        const double amount=std::max(0.,std::min({offer.available,offer.countryDemand,remaining}));
        if(amount>0){result[offer.resource]+=amount;remaining-=amount;}
    }
    for(const auto& offer:opportunities) {
        const double amount=std::max(0.,std::min({offer.available-value(result,offer.resource),offer.externalDemand,remaining,outside}));
        if(amount>0){result[offer.resource]+=amount;remaining-=amount;outside-=amount;}
    }
    return result;
}
}
