#pragma once

#include "starting_economy.hpp"
#include <functional>
#include <optional>

namespace hoi5 {

struct MarketOrder {
    int country;
    std::string_view resource;
    bool buy;
    double amount;
};

struct MarketFill {
    std::optional<int> buyer, seller;
    std::string_view resource;
    double amount, price;
};

struct MarketPlan {
    std::vector<MarketFill> fills;
    std::vector<double> remaining;
};

struct MarketRules {
    std::function<bool(int,int)> allowed;
    std::function<int(int,int)> priority;
    std::function<double(std::string_view,int,int)> price;
    std::function<double(std::string_view,bool,int)> externalPrice;
    std::function<double(int)> budget;
    std::function<double(int,std::string_view)> credit;
    std::function<double(int,std::string_view)> stock, freeStorage;
    std::function<std::string_view(std::string_view)> bucket;
    std::function<bool(int)> externalAccess;
    Stockpile externalSupply, externalDemand;
    std::function<double(int,bool)> externalLimit;
};

inline MarketPlan clearMarket(std::span<const MarketOrder> orders, const MarketRules& rules, int rotation) {
    MarketPlan plan;
    std::map<int,double> wallets;
    std::map<std::pair<int,bool>,double> externalRemaining;
    std::map<std::pair<int,std::string_view>,double> stocks, storage;
    struct Sides { std::vector<std::size_t> buys, sells; };
    std::map<std::string_view,Sides> resources;
    for (std::size_t index = 0; index < orders.size(); ++index) {
        const auto& order = orders[index];
        plan.remaining.push_back(std::max(0.,order.amount));
        wallets.try_emplace(order.country,rules.budget(order.country));
        if(rules.externalLimit)externalRemaining.try_emplace({order.country,order.buy},rules.externalLimit(order.country,order.buy));
        stocks.try_emplace({order.country,order.resource},std::max(0.,rules.stock(order.country,order.resource)));
        storage.try_emplace({order.country,rules.bucket(order.resource)},
                            std::max(0.,rules.freeStorage(order.country,order.resource)));
        auto& sides = resources[order.resource];
        (order.buy ? sides.buys : sides.sells).push_back(index);
    }
    if (wallets.empty()) return plan;
    const int count = static_cast<int>(wallets.size());
    std::map<int,int> rank;
    int index = 0;
    for (const auto& [country, money] : wallets) rank[country] = (index++ - rotation % count + count) % count;

    using OrderIndex = std::optional<std::size_t>;
    const auto transfer = [&](OrderIndex buy, OrderIndex sell, double amount, double price) {
        if (price <= 0 || !std::isfinite(price)) return 0.;
        const auto resource = orders[buy ? *buy : *sell].resource;
        const auto bucket = rules.bucket(resource);
        std::optional<int> buyer, seller;
        if (buy) {
            buyer = orders[*buy].country;
            const double credit = rules.credit ? rules.credit(*buyer,resource) : 0.;
            amount = std::min({amount, plan.remaining[*buy], (wallets[*buyer]+credit) / price, storage[{*buyer,bucket}]});
        }
        if (sell) {
            seller = orders[*sell].country;
            amount = std::min({amount, plan.remaining[*sell], stocks[{*seller,resource}]});
        }
        if (amount <= 1e-9) return 0.;
        if (buy) {
            plan.remaining[*buy] -= amount;
            wallets[*buyer] -= amount * price;
            storage[{*buyer,bucket}] -= amount;
            stocks[{*buyer,resource}] += amount;
        }
        if (sell) {
            plan.remaining[*sell] -= amount;
            wallets[*seller] += amount * price;
            storage[{*seller,bucket}] += amount;
            stocks[{*seller,resource}] -= amount;
        }
        plan.fills.push_back({buyer,seller,resource,amount,price});
        return amount;
    };
    const auto quota = [](const Stockpile& values, std::string_view resource) {
        const auto found = values.find(resource);
        return found == values.end() ? 0. : std::max(0.,found->second);
    };
    // Each seller shares available stock among compatible buyers in proportion
    // to their outstanding orders. More restricted routes are settled first.
    for (auto& [resource,sides] : resources) {
        struct RouteSet {
            std::size_t seller;
            std::vector<std::size_t> buyers;
        };
        std::vector<RouteSet> routes;
        for(auto seller:sides.sells) {
            auto& route=routes.emplace_back(RouteSet{seller,{}});
            for(auto buyer:sides.buys)
                if(rules.allowed(orders[buyer].country,orders[seller].country))route.buyers.push_back(buyer);
            std::ranges::sort(route.buyers,[&](auto a,auto b) {
                const int from=orders[seller].country;
                return std::pair{-rules.priority(orders[a].country,from),rank[orders[a].country]}<
                       std::pair{-rules.priority(orders[b].country,from),rank[orders[b].country]};
            });
        }
        std::ranges::sort(routes,[&](const auto& a,const auto& b) {
            return std::pair{a.buyers.size(),rank[orders[a.seller].country]}<
                   std::pair{b.buyers.size(),rank[orders[b.seller].country]};
        });
        const auto bucket=rules.bucket(resource);
        for(const auto& route:routes) {
            const int from=orders[route.seller].country;
            double remaining=std::min(plan.remaining[route.seller],stocks[{from,resource}]);
            const auto distribute=[&] {
                double demand=0.;
                for(auto buyer:route.buyers) {
                    const int to=orders[buyer].country;
                    const double price=rules.price(resource,to,from);
                    if(price<=0 || !std::isfinite(price))continue;
                    const double credit=rules.credit?rules.credit(to,resource):0.;
                    demand+=std::max(0.,std::min({plan.remaining[buyer],storage[{to,bucket}],(wallets[to]+credit)/price}));
                }
                if(demand<=1e-9)return;
                const double share=std::min(1.,remaining/demand);
                for(auto buyer:route.buyers) {
                    const int to=orders[buyer].country;
                    const double price=rules.price(resource,to,from);
                    if(price<=0 || !std::isfinite(price))continue;
                    const double credit=rules.credit?rules.credit(to,resource):0.;
                    const double demand=std::max(0.,std::min({plan.remaining[buyer],storage[{to,bucket}],(wallets[to]+credit)/price}));
                    remaining-=transfer(buyer,route.seller,demand*share,price);
                }
            };
            distribute();
        }
    }
    const auto externalFill=[&](std::size_t index,double quotaLeft) {
        const auto& order=orders[index];
        if(!rules.externalAccess(order.country))return 0.;
        auto remaining=externalRemaining.find({order.country,order.buy});
        const double amount=remaining==externalRemaining.end()?quotaLeft:std::min(quotaLeft,remaining->second);
        const double price=rules.externalPrice(order.resource,order.buy,order.country);
        const double filled=order.buy?transfer(index,{},amount,price):transfer({},index,amount,price);
        if(remaining!=externalRemaining.end())remaining->second-=filled;
        return filled;
    };
    for(auto& [resource,sides]:resources) {
        const auto compare = [&](auto a, auto b) { return rank[orders[a].country] < rank[orders[b].country]; };
        std::stable_sort(sides.sells.begin(),sides.sells.end(),compare);
        std::stable_sort(sides.buys.begin(),sides.buys.end(),compare);
        double demand=quota(rules.externalDemand,resource);
        const double supply=quota(rules.externalSupply,resource);
        const auto buyable=[&](std::size_t buyer) {
            const int country=orders[buyer].country;
            if(!rules.externalAccess(country))return 0.;
            const double price=rules.externalPrice(resource,true,country);
            if(price<=0 || !std::isfinite(price))return 0.;
            const double credit=rules.credit?rules.credit(country,resource):0.;
            double need=std::min({plan.remaining[buyer],storage[{country,rules.bucket(resource)}],(wallets[country]+credit)/price});
            if(auto cap=externalRemaining.find({country,true});cap!=externalRemaining.end())
                need=std::min(need,cap->second);
            return std::max(0.,need);
        };
        double needed=0.;
        for(auto buyer:sides.buys)needed+=buyable(buyer);
        const double share=needed>0.?std::min(1.,supply/needed):0.;
        for(auto buyer:sides.buys)externalFill(buyer,buyable(buyer)*share);
        for(auto seller:sides.sells)demand-=externalFill(seller,demand);
    }
    return plan;
}

}
