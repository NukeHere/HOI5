#pragma once

#include <span>

#include "market_data.hpp"
#include <deque>
#include <unordered_map>

namespace hoi5 {

struct Market {
    static double orderStep(std::string_view key,bool shift=false,bool control=false) {
        constexpr std::string_view individual[]{"tank","old_ifv","old_light_artillery","old_light_aa_artillery","ships",
            "light_fighter","multirole_fighter","fighter_bomber","cas_aircraft","attack_helicopter","strategic_bomber",
            "manpads_team","short_range_aa","medium_range_sam","long_range_sam","radar_unit","missile_launcher","nuclear_warhead",
            "tactical_cruise_missile","small_ballistic_missile","heavy_strategic_missile","bunker_buster"};
        constexpr std::string_view medium[]{"gold","silver","uranium","old_at_missiles","light_guided_missile",
            "short_air_to_air_missile","medium_air_to_air_missile","anti_air_ammo","guided_bomb","glide_bomb"};
        const bool piece=std::find(std::begin(individual),std::end(individual),key)!=std::end(individual);
        const bool moderate=std::find(std::begin(medium),std::end(medium),key)!=std::end(medium);
        const double base=piece ? 10. : moderate ? 100. : 1000.;
        return control ? base/10. : shift ? base*10. : base;
    }
    static bool recoveryResource(std::string_view key) {
        return key == "food" || key == "consumer_goods" || key == "fertilizer" || key == "construction_goods" || key == "steel" ||
            key == "machinery" || key == "refined_fuel";
    }
    static bool armyEquipment(std::string_view key) {
        constexpr std::string_view equipment[]{"tank","old_ifv","old_light_artillery","old_light_aa_artillery","ships",
            "light_fighter","multirole_fighter","fighter_bomber","cas_aircraft","attack_helicopter","strategic_bomber",
            "manpads_team","short_range_aa","medium_range_sam","long_range_sam","radar_unit","missile_launcher",
            "nuclear_warhead"};
        return std::ranges::find(equipment,key)!=std::end(equipment);
    }
    static double startingExternalCapacity(double scale) {
        return 8000.*std::max(.5,scale);
    }
    static double externalTradeFactor(int hours) {
        return std::pow(1.05,std::max(0.,double(hours))/(365.*24.));
    }
    static double externalResourceFactor(std::string_view,int hours) {return externalTradeFactor(hours);}
    static constexpr double weeklyFraction = 7./30.;
    static constexpr double buyMarkup = 1.08, sellMarkdown = .92;
    static constexpr double sellCapacityMultiplier = 2.;
    Stockpile prices, previousPrices, shocks;
    std::vector<Stockpile> countryPrices, countryPreviousPrices, countryShocks, countryDemand, countrySupply;
    std::size_t revision = 0;
    Stockpile demand, supply, externalDemand, externalSupply;
    std::map<std::string_view,std::deque<double>> history;
    std::vector<MarketOrder> contracts;
    std::vector<MarketOrder> unfilled;
    MarketPlan last;

    double base(std::string_view key) const { return value(TRADE_BASE_PRICES,key,60); }
    double price(std::string_view key) const { return std::max(.01,value(prices,key,base(key))); }
    double previousPrice(std::string_view key) const { return std::max(.01,value(previousPrices,key,base(key))); }
    double priceChange(std::string_view key) const { return price(key)/previousPrice(key)-1; }

    double unitPrice(std::string_view key,bool buy) const { return price(key)*(buy ? buyMarkup : sellMarkdown); }
    double countryPrice(int country,std::string_view key) const {
        return country >= 0 && country < int(countryPrices.size())
            ? std::max(.01,value(countryPrices[country],key,price(key))) : price(key);
    }
    double unitPrice(int country,std::string_view key,bool buy) const {
        return countryPrice(country,key)*(buy ? buyMarkup : sellMarkdown);
    }

    double contractAmount(int country,std::string_view resource,bool buy) const {
        double amount = 0.;
        for (const auto& order : contracts)
            if (order.country == country && order.resource == resource && order.buy == buy &&
                std::isfinite(order.amount) && order.amount > 0) amount += order.amount;
        return amount;
    }

    bool changeContract(int country,std::string_view resource,bool buy,double delta,double monthlyLimit) {
        if (country < 0 || !TRADE_BASE_PRICES.contains(resource) || !std::isfinite(delta) || delta == 0) return false;
        contracts = normalizedContracts();
        bool changed = false;
        if (delta > 0) {
            const auto opposite = std::ranges::find_if(contracts,[&](const auto& order) {
                return order.country == country && order.resource == resource && order.buy != buy;
            });
            if (opposite != contracts.end()) {
                const double cancelled = std::min(delta,opposite->amount);
                opposite->amount -= cancelled;
                delta -= cancelled;
                if (opposite->amount <= 0) contracts.erase(opposite);
                changed = cancelled > 0;
            }
            double used = 0.;
            for (const auto& contract : contracts)
                if (contract.country == country && contract.buy == buy) used += contract.amount;
            delta = std::min(delta,std::max(0.,monthlyLimit-used));
        }
        if (delta == 0) return changed;
        auto existing = std::find_if(contracts.begin(),contracts.end(),[&](const MarketOrder& order) {
            return order.country == country && order.resource == resource && order.buy == buy;
        });
        if (existing == contracts.end()) {
            if (delta <= 0) return changed;
            contracts.push_back({country,resource,buy,delta});
        } else {
            existing->amount += delta;
            if (existing->amount <= 0) contracts.erase(existing);
        }
        return true;
    }

    std::vector<MarketOrder> normalizedContracts() const {
        std::vector<MarketOrder> normalized;
        using Key=std::tuple<int,std::string_view,bool>;
        struct Hash {
            std::size_t operator()(const Key& key) const {
                return std::hash<std::string_view>{}(std::get<1>(key)) ^
                    (std::size_t(std::get<0>(key))*0x9e3779b9u) ^ std::size_t(std::get<2>(key));
            }
        };
        std::unordered_map<Key,std::size_t,Hash> indices;
        indices.reserve(contracts.size());normalized.reserve(contracts.size());
        for (const auto& contract : contracts) {
            if (contract.country < 0 || !TRADE_BASE_PRICES.contains(contract.resource) ||
                !std::isfinite(contract.amount) || contract.amount <= 0) continue;
            const auto key = std::tuple{contract.country,contract.resource,contract.buy};
            const auto [entry,inserted] = indices.try_emplace(key,normalized.size());
            if (inserted) normalized.push_back(contract);
            else normalized[entry->second].amount += contract.amount;
        }
        return normalized;
    }

    void updatePriceBook(Stockpile& current,Stockpile& previous,Stockpile& shockBook,
                         const Stockpile& bookDemand,const Stockpile& bookSupply) {
        previous = current;
        Stockpile next;
        for (const auto& [key, baseline] : TRADE_BASE_PRICES) {
            const double totalDemand = value(bookDemand,key), totalSupply = value(bookSupply,key);
            const double imbalance = (totalDemand-totalSupply)/std::max(1.,std::min(totalDemand,totalSupply));
            const double cap = MARKET_MAX_WEEKLY_PRICE_MOVE;
            const double move = cap*std::tanh(imbalance*MARKET_PRICE_ELASTICITY*
                value(MARKET_RESOURCE_VOLATILITY,key,1)/cap);
            double& shock = shockBook[key];
            shock = std::clamp(shock*MARKET_SHOCK_DECAY + move*std::max(0.,MARKET_SHOCK_FACTOR-1),-cap,cap);
            const double target = baseline*std::max(.25,1+move+shock);
            const double old = std::max(.01,value(current,key,baseline));
            next[key] = std::clamp(old+(target-old)*MARKET_PRICE_SMOOTHING,baseline*.25,baseline*4);
        }
        current = next;
        auto linked = current;
        for (const auto& [key, sources] : linkedPrices) {
            if (!current.contains(key)) continue;
            double pressure = 0;
            for (const auto& [source, weight] : sources)
                pressure += (value(current,source,value(previous,source,base(source)))/base(source)-1)*weight;
            const double baseline = base(key);
            linked[key] = std::clamp(current[key]+baseline*pressure*MARKET_LINKED_PRICE_SMOOTHING,
                baseline*.25,baseline*4);
        }
        current = std::move(linked);
    }

    void updatePrices(const std::vector<MarketOrder>& orders, const Stockpile& quotas) {
        demand = supply = externalDemand = externalSupply = quotas;
        for (const auto& order : orders)
            (order.buy ? demand : supply)[order.resource] += order.amount;
        updatePriceBook(prices,previousPrices,shocks,demand,supply);
        for (const auto& [key,current] : prices) {
            auto& series = history[key];
            series.push_back(current);
            if (series.size() > 16) series.pop_front();
        }
        ++revision;
    }

    template<class TradeAllowed,class ExternalAccess>
    void updateCountryPrices(const std::vector<MarketOrder>& orders,const Stockpile& quotas,int countries,
                             TradeAllowed allowed,ExternalAccess externalAccess) {
        countryPrices.resize(countries);
        countryPreviousPrices.resize(countries);
        countryShocks.resize(countries);
        countryDemand.resize(countries);
        countrySupply.resize(countries);
        for (int country = 0; country < countries; ++country) {
            auto& localDemand = countryDemand[country];
            auto& localSupply = countrySupply[country];
            localDemand.clear();
            localSupply.clear();
            if (externalAccess(country)) localDemand = localSupply = quotas;
            for (const auto& order : orders) {
                if (order.country != country && !allowed(country,order.country)) continue;
                (order.buy ? localDemand : localSupply)[order.resource] += order.amount;
            }
            updatePriceBook(countryPrices[country],countryPreviousPrices[country],countryShocks[country],
                localDemand,localSupply);
        }
    }

    template<class Tile>
    static std::vector<double> monthlyCapacity(const std::vector<Tile>& tiles,
                                               const std::vector<StartingProfile>& countries) {
        struct Capacity {
            double supply{}, logistics{};
            int land{};
        };
        std::vector<Capacity> totals(countries.size());
        for (const auto& tile : tiles) {
            if (tile.owner < 0 || tile.water) continue;
            auto& total = totals[tile.owner];
            ++total.land;
            total.supply += tile.supply;
            const auto area = [&](Building building) {
                return tile.buildings[building].area*tile.buildings[building].health;
            };
            total.logistics += area(port)*90000 + area(warehouse)*22000 + area(supplyDepot)*12000
                + (area(city)+area(village)*.5)*8000;
        }
        std::vector<double> result(countries.size());
        for (std::size_t i = 0; i < countries.size(); ++i) {
            const auto& t = totals[i];
            const double scale = std::max(.5,countries[i].scale);
            const double logistics = (8000*scale+t.logistics)*(.35+.65*std::clamp(t.supply/std::max(1,t.land),0.,1.));
            result[i] = std::min(logistics,160000*scale);
        }
        return result;
    }

    template<class Tile, class TradeAllowed, class TradePriority, class ExternalAccess, class ExportLimit>
    void execute(const std::vector<Tile>& tiles,std::vector<StartingProfile>& countries,
                 std::vector<Stockpile>& stocks,const std::vector<Stockpile>& capacities,
                 int rotation,TradeAllowed allowed,TradePriority priority,ExternalAccess externalAccess,ExportLimit exportLimit,
                 double fraction = weeklyFraction,bool reprice = true,std::span<const double> recoveryCredit = {},
                 int campaignHours = 0,std::function<double(int,std::string_view)> sellable = {},
                 std::span<const double> startingExternal = {},
                 std::function<bool(int,std::string_view)> mayBuy = {}) {
        const auto monthly = monthlyCapacity(tiles,countries);
        const auto externalBase=[&](int owner) {
            if(startingExternal.empty())return startingExternalCapacity(countries[owner].scale);
            return owner<int(startingExternal.size())?startingExternal[owner]:0.;
        };
        std::array<double,2> externalCapacity{};
        std::vector<std::array<double,2>> externalLimits(countries.size());
        std::vector<std::array<double,2>> limits(countries.size());
        std::vector<double> budgets;
        std::vector<Stockpile> availableStorage(countries.size());
        for (std::size_t i = 0; i < countries.size(); ++i) {
            const double limit = monthly[i]*fraction;
            limits[i] = {sellCapacityMultiplier*limit*exportLimit(int(i)),limit};
            if (externalAccess(int(i))) {
                const double capacity=std::min(monthly[i],std::max(externalBase(int(i)),monthly[i]*.35));
                externalLimits[i]={capacity*sellCapacityMultiplier*std::clamp(exportLimit(int(i)),0.,1.),capacity};
                for(int direction=0;direction<2;++direction)
                    externalCapacity[direction]+=externalLimits[i][direction]*weeklyFraction;
            }
            budgets.push_back(std::max(0.,countries[i].budget));
            for (const auto& [bucket,amount] : capacities[i]) availableStorage[i][bucket] = amount;
            for (const auto& [key,amount] : stocks[i]) availableStorage[i][storageBucket(key)] -= amount;
            for (auto& [bucket,amount] : availableStorage[i]) amount = std::max(0.,amount);
        }
        std::vector<MarketOrder> orders;
        std::vector<double> creditUsed(countries.size());
        for (const auto& contract : normalizedContracts()) {
            const int i = contract.country;
            if (i >= int(countries.size())) continue;
            const auto key = contract.resource;
            if(contract.buy && mayBuy && !mayBuy(i,key))continue;
            auto& capacity = limits[i][contract.buy];
            auto& space = availableStorage[i][storageBucket(key)];
            const double purchasePrice = unitPrice(i,key,true);
            const double credit = recoveryResource(key) && i < int(recoveryCredit.size()) ?
                std::max(0.,recoveryCredit[i]-creditUsed[i]) : 0.;
            double amount = std::min(contract.amount*fraction,capacity);
            amount = contract.buy ? std::min({amount,space,(budgets[i]+credit)/purchasePrice})
                                  : std::min(amount,sellable?std::min(value(stocks[i],key),sellable(i,key)):value(stocks[i],key));
            if (amount <= 0) continue;
            orders.push_back({i,key,contract.buy,amount});
            capacity -= amount;
            space += contract.buy ? -amount : amount;
            if (contract.buy) {
                const double cost = amount*purchasePrice;
                creditUsed[i] += std::max(0.,cost-budgets[i]);
                budgets[i] = std::max(0.,budgets[i]-cost);
            }
        }
        std::array<Stockpile,2> requested,quota;
        for(const auto& order:orders)
            if(externalAccess(order.country))requested[order.buy][order.resource]+=order.amount;
        // Match light demand in full and approach the ceiling smoothly under heavier demand.
        const auto respond=[](double demand,double maximum) {
            if(maximum<=0.)return 0.;
            const double threshold=maximum*.75;
            if(demand<=threshold)return demand;
            const double excess=demand-threshold,headroom=maximum-threshold;
            return threshold+headroom*excess/(headroom+excess);
        };
        Stockpile weeklyQuota;
        for (const auto& [key, basePrice] : TRADE_BASE_PRICES) {
            for(int direction=0;direction<2;++direction) {
                const double raw=externalCapacity[direction]*3.*std::max(.05,value(MARKET_RESOURCE_RARITY,key,.45))*.55;
                const double ceiling=(key=="advanced_electronics"?std::min(40.,raw*.03):
                    key=="high_speed_electronics" || key=="composite_materials"?0.:raw)*externalResourceFactor(key,campaignHours);
                weeklyQuota[key]=std::max(weeklyQuota[key],ceiling);
                quota[direction][key]=respond(value(requested[direction],key),ceiling*fraction/weeklyFraction);
            }
        }
        if (reprice) {
            auto posted=normalizedContracts();
            std::erase_if(posted,[&](const auto& order){
                return order.country>=int(countries.size()) || (order.buy && mayBuy && !mayBuy(order.country,order.resource));
            });
            for(auto& order:posted)order.amount*=weeklyFraction;
            updatePrices(posted,weeklyQuota);
            updateCountryPrices(posted,weeklyQuota,int(countries.size()),allowed,externalAccess);
        }
        MarketRules rules;
        rules.allowed = allowed;
        rules.priority = priority;
        rules.externalAccess = externalAccess;
        rules.externalLimit = [&](int owner,bool buy) {
            return externalLimits[owner][buy]*fraction*externalResourceFactor("coal",campaignHours);
        };
        rules.price = [&](auto key,int buyer,int seller) {
            return (countryPrice(buyer,key)+countryPrice(seller,key))*.5;
        };
        rules.externalPrice = [&](auto key,bool buy,int country) { return unitPrice(country,key,buy); };
        rules.budget = [&](int i) { return std::max(0.,countries[i].budget); };
        rules.credit = [&](int i,auto key) {
            return recoveryResource(key) && i < int(recoveryCredit.size()) ? recoveryCredit[i] : 0.;
        };
        rules.stock = [&](int i,auto key) { return value(stocks[i],key); };
        rules.freeStorage = [&](int i,auto key) { return freeStorage(capacities[i],stocks[i],key); };
        rules.bucket = storageBucket;
        rules.externalSupply = quota[true];
        rules.externalDemand = quota[false];
        last = clearMarket(orders,rules,rotation);
        unfilled.clear();
        for (std::size_t i = 0; i < orders.size(); ++i)
            if (last.remaining[i] > 1e-6) {
                auto order = orders[i];
                order.amount = last.remaining[i];
                unfilled.push_back(order);
            }
        for (const auto& fill : last.fills) {
            if (fill.seller) {
                stocks[*fill.seller][fill.resource] -= fill.amount;
                countries[*fill.seller].budget += fill.amount*fill.price;
            }
            if (fill.buyer) {
                stocks[*fill.buyer][fill.resource] += fill.amount;
                countries[*fill.buyer].budget -= fill.amount*fill.price;
            }
        }
    }
};

}
