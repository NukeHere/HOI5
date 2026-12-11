#pragma once

#include <algorithm>
#include <deque>
#include <map>
#include <string_view>
#include <tuple>

namespace hoi5 {

enum class FlowKind { output, consumption, import, export_ };
using FlowKey = std::tuple<FlowKind,std::string_view,int>;

struct FlowSample {
    double observedHour, elapsedHours;
    std::map<FlowKey,double> totals;
};

struct FlowLedger {
    std::map<int,std::map<FlowKey,double>> totals;
    std::map<int,double> hours;
    std::map<int,std::deque<FlowSample>> samples;

    void record(int country,FlowKind kind,std::string_view resource,double amount,int partner = -1) {
        totals[country][{kind,resource,partner}] += amount;
    }

    void advance(int country,double amount) { hours[country] += amount; }

    void sample(int country,double now) {
        auto& history = samples[country];
        if (history.empty() || now-history.back().observedHour >= 24.) {
            history.push_back({now,hours[country],totals[country]});
            if (history.size() > 10) history.pop_front();
        }
    }

    std::pair<std::map<FlowKey,double>,double> rates(int country,double now) {
        sample(country,now);
        return observedRates(country,now);
    }
    std::pair<std::map<FlowKey,double>,double> observedRates(int country,double now) const {
        std::map<FlowKey,double> result;
        const double elapsed=visitObservedRates(country,now,[&](const FlowKey& key,double amount){result.emplace(key,amount);});
        return {std::move(result),elapsed};
    }
    // Read selected rates directly: fiscal checks need trade totals, not a
    // freshly allocated copy of every historical production/consumption key.
    template<class Visitor>
    double visitObservedRates(int country,double now,Visitor visitor,bool tradeOnly=false,double minimumHours=0.) const {
        const auto found=samples.find(country);const auto elapsedHours=hours.find(country);const auto current=totals.find(country);
        if(found==samples.end() || found->second.empty() || elapsedHours==hours.end() || current==totals.end())return 0.;
        const auto& history = found->second;
        const auto baseline = std::ranges::find_if(history,[&](const auto& entry) {
            return entry.observedHour >= now-168.;
        });
        const auto& first = baseline == history.end() ? history.front() : *baseline;
        const double elapsed = elapsedHours->second-first.elapsedHours;
        if (elapsed <= 0) return 0.;
        if (elapsed < minimumHours)return elapsed;
        for (const auto& [key,amount] : current->second) {
            if(tradeOnly && std::get<0>(key)!=FlowKind::import && std::get<0>(key)!=FlowKind::export_)continue;
            const auto old = first.totals.find(key);
            visitor(key,(amount-(old == first.totals.end() ? 0. : old->second))*720./elapsed);
        }
        return elapsed;
    }
};

struct BotDependency { double share, stockDays; int observedHour; };

}
