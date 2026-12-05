#pragma once
#include "prototype_core.hpp"
#include <map>
#include <span>
namespace hoi5::visual {
struct FlightInput {std::uint64_t id{};Point from,to;double start{},duration{};int circles=-1;bool helicopter=false;};
struct FlightPose {Point position,forward;bool visible{};};
struct FlightRoute {
    Point forward,side,center,entry,exit;
    double radius{},tangent{},angle{},arc{},length{},duration{};
    bool local{};
};
inline FlightRoute flightRoute(const FlightInput& flight){
    const double dx=flight.to.x-flight.from.x,dy=flight.to.y-flight.from.y,distance=std::hypot(dx,dy);
    std::uint64_t random=flight.id;random^=random>>33;random*=0xff51afd7ed558ccdull;random^=random>>33;
    const int circles=flight.helicopter?0:flight.circles<0?int(random&3):std::clamp(flight.circles,0,3);
    FlightRoute route;route.local=distance<.1;route.forward=route.local?Point{1,0}:Point{dx/distance,dy/distance};route.side={-route.forward.y,route.forward.x};
    route.radius=route.local?8:std::min(flight.helicopter?12.:18.,distance*.2);
    route.center={flight.to.x-route.forward.x*route.radius,flight.to.y-route.forward.y*route.radius};
    if(route.local){route.arc=2*std::numbers::pi*(circles+1);route.length=route.radius*route.arc;}
    else {
        const double centerDistance=distance-route.radius,q=route.radius/centerDistance,s=std::sqrt(1-q*q);
        route.angle=std::acos(-q);route.arc=2*route.angle+circles*2*std::numbers::pi;route.tangent=std::sqrt(centerDistance*centerDistance-route.radius*route.radius);
        route.entry={route.center.x-route.radius*(q*route.forward.x+s*route.side.x),route.center.y-route.radius*(q*route.forward.y+s*route.side.y)};
        route.exit={route.center.x+route.radius*(-q*route.forward.x+s*route.side.x),route.center.y+route.radius*(-q*route.forward.y+s*route.side.y)};
        route.length=2*route.tangent+route.radius*route.arc;
    }
    route.duration=std::max(std::max(flight.duration,.001),route.length/(flight.helicopter?38.:64.));return route;
}
inline double flightVisualDuration(const FlightInput& flight){return flightRoute(flight).duration;}
inline FlightPose flightPose(const FlightInput& flight,double seconds){
    const auto route=flightRoute(flight);const double t=(seconds-flight.start)/route.duration;
    if(t<0||t>=1)return {};
    const double distance=t*route.length;
    if(!route.local&&distance<route.tangent){const double f=distance/route.tangent;return {{flight.from.x+(route.entry.x-flight.from.x)*f,flight.from.y+(route.entry.y-flight.from.y)*f},{(route.entry.x-flight.from.x)/route.tangent,(route.entry.y-flight.from.y)/route.tangent},true};}
    if(route.local||distance<=route.tangent+route.radius*route.arc){
        const double angle=route.local?t*route.arc:-route.angle+(distance-route.tangent)/route.radius,c=std::cos(angle),s=std::sin(angle);
        return {{route.center.x+route.radius*(route.forward.x*c+route.side.x*s),route.center.y+route.radius*(route.forward.y*c+route.side.y*s)},
                {-route.forward.x*s+route.side.x*c,-route.forward.y*s+route.side.y*c},true};
    }
    const double f=(distance-route.tangent-route.radius*route.arc)/route.tangent;
    return {{route.exit.x+(flight.from.x-route.exit.x)*f,route.exit.y+(flight.from.y-route.exit.y)*f},{(flight.from.x-route.exit.x)/route.tangent,(flight.from.y-route.exit.y)/route.tangent},true};
}
class FlightHistory {
public:
    static constexpr double interval=.05;
    struct Record {FlightInput flight;std::array<std::deque<SmokePoint>,2> strips;long long last=-1;};
    std::map<std::uint64_t,Record> records;
    double previous=-1;
    void update(double seconds,std::span<const FlightInput> flights){
        if(seconds<previous)records.clear();previous=seconds;
        for(const auto& flight:flights){
            if(flight.duration<=0||seconds<flight.start||seconds>flight.start+flightVisualDuration(flight)+TrailHistory::lifetime)continue;
            if(!records.contains(flight.id)){
                const auto target=hexAt(flight.to),origin=hexAt(flight.from);int arriving=0,departing=0;
                for(const auto& [id,record]:records)if(record.flight.helicopter==flight.helicopter){arriving+=hexAt(record.flight.to)==target;departing+=hexAt(record.flight.from)==origin;}
                // Representative visuals only; all gameplay aircraft/missions
                // remain in the simulation. Two planes and one helicopter per target.
                if(arriving>=(flight.helicopter?1:2)||departing>=(flight.helicopter?1:4))continue;
            }
            auto [entry,inserted]=records.try_emplace(flight.id);if(inserted){entry->second.flight=flight;entry->second.last=static_cast<long long>(std::ceil(flight.start/interval))-1;}
        }
        while(records.size()>128){const auto oldest=std::min_element(records.begin(),records.end(),[](const auto& a,const auto& b){return a.second.flight.start<b.second.flight.start;});records.erase(oldest);}
        for(auto it=records.begin();it!=records.end();){
            auto& record=it->second;const auto& flight=record.flight;
            const double duration=flightVisualDuration(flight);
            if(seconds>flight.start+duration+TrailHistory::lifetime){it=records.erase(it);continue;}
            const auto target=static_cast<long long>(std::floor(std::min(seconds,flight.start+duration)/interval));
            const auto first=std::max({record.last+1,static_cast<long long>(std::ceil(flight.start/interval)),target-static_cast<long long>(std::ceil(TrailHistory::lifetime/interval))});
            for(auto sample=first;!flight.helicopter&&sample<=target;++sample){
                const double birth=sample*interval;const auto pose=flightPose(flight,birth);if(!pose.visible)continue;
                for(int engine=0;engine<2;++engine){
                    const double offset=(engine*2-1)*3.;
                    record.strips[engine].push_back({pose.position.x-pose.forward.x*18-pose.forward.y*offset,
                        pose.position.y-pose.forward.y*18+pose.forward.x*offset,birth});
                }
            }
            record.last=target;
            for(auto& strip:record.strips)while(!strip.empty()&&seconds-strip.front().birth>TrailHistory::lifetime)strip.pop_front();
            ++it;
        }
    }
};
}
