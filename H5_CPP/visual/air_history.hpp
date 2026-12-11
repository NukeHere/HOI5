#pragma once
#include "prototype_core.hpp"
#include <map>
#include <span>
namespace hoi5::visual {
enum class FlightManeuver { normal,strafing,hover,intercept };
struct FlightInput {
    std::uint64_t id{};
    Point from,to;
    double start{},duration{};
    int circles=-1;
    bool helicopter=false;
    std::array<unsigned char,3> paint{255,255,255};
    bool falling=false;
    FlightManeuver maneuver=FlightManeuver::normal;
};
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
inline double flightVisualDuration(const FlightInput& flight){return flight.falling || flight.maneuver!=FlightManeuver::normal?flight.duration:flightRoute(flight).duration;}
inline FlightPose flightPose(const FlightInput& flight,double seconds){
    if(flight.falling) {
        const double t=(seconds-flight.start)/std::max(.001,flight.duration);
        if(t<0. || t>=1.)return {};
        const double side=(flight.id&1)?1.:-1.,drift=flight.helicopter?10.:22.;
        const Point position{flight.to.x+side*drift*(t-1.),flight.to.y+32.*(1-t*t)};
        const double length=std::hypot(drift,64.*t);
        return {position,{side*drift/length,-64.*t/length},true};
    }
    if(flight.maneuver!=FlightManeuver::normal) {
        const double t=(seconds-flight.start)/std::max(.001,flight.duration);
        if(t<0. || t>=1.)return {};
        const double dx=flight.to.x-flight.from.x,dy=flight.to.y-flight.from.y;
        const double length=std::max(.001,std::hypot(dx,dy));
        const Point forward=length<=.001?Point{1,0}:Point{dx/length,dy/length};
        const Point side{-forward.y,forward.x};
        const auto interpolate=[](Point a,Point b,double f) {
            return Point{std::lerp(a.x,b.x,f),std::lerp(a.y,b.y,f)};
        };
        if(flight.maneuver==FlightManeuver::intercept) {
            const Point launch{flight.to.x-forward.x*36,flight.to.y-forward.y*36};
            const Point approach{std::lerp(flight.from.x,launch.x,.55)+side.x*18,
                std::lerp(flight.from.y,launch.y,.55)+side.y*18};
            const double p=std::min(t/.62,1.);
            if(t<=.62) {
                const auto a=interpolate(flight.from,approach,p),b=interpolate(approach,launch,p);
                const double aiming=std::clamp((t-.34)/.24,0.,1.);
                const auto heading=interpolate({b.x-a.x,b.y-a.y},{forward.x*length,forward.y*length},aiming);
                const double speed=std::max(.001,std::hypot(heading.x,heading.y));
                return {interpolate(a,b,p),{heading.x/speed,heading.y/speed},true};
            }
            const double q=(t-.62)/.38;
            return {{launch.x+forward.x*q*56+side.x*q*q*38,launch.y+forward.y*q*56+side.y*q*q*38},
                {forward.x+side.x*q,forward.y+side.y*q},true};
        }
        const bool hover=flight.maneuver==FlightManeuver::hover;
        const double sweep=hover?43.:24.;
        constexpr double altitude=8.;
        const Point entry{flight.to.x-forward.x*sweep,flight.to.y-forward.y*sweep+altitude};
        const Point exit=hover?entry:Point{flight.to.x+forward.x*sweep,flight.to.y+forward.y*sweep+altitude};
        if(t<.34) {
            double progress=t/.34;
            if(hover)progress=1.-(1.-progress)*(1.-progress);
            return {interpolate(flight.from,entry,progress),forward,true};
        }
        if(t<=.78)return {interpolate(entry,exit,(t-.34)/.44),forward,true};
        const double q=(t-.78)/.22;
        if(hover) {
            // Withdraw on the approach side after the last missile arrives.
            const double travel=q*q;
            const double heading=2.15*q*q*(3.-2.*q);
            return {{exit.x+(-forward.x*34.+side.x*36.)*travel,
                     exit.y+(-forward.y*34.+side.y*36.)*travel},
                    {forward.x*std::cos(heading)+side.x*std::sin(heading),
                     forward.y*std::cos(heading)+side.y*std::sin(heading)},true};
        }
        const Point departure{exit.x+forward.x*43+side.x*22,exit.y+forward.y*43+side.y*22};
        return {interpolate(exit,departure,q),forward,true};
    }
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
inline Point helicopterHardpoint(const FlightPose& pose,int shot) {
    const double side=shot%2?-6.5:6.5;
    return {pose.position.x-pose.forward.y*side,pose.position.y+pose.forward.x*side};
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
            if(!flight.falling && !records.contains(flight.id)){
                const auto target=hexAt(flight.to),origin=hexAt(flight.from);int arriving=0,departing=0;
                for(const auto& [id,record]:records)if(!record.flight.falling&&record.flight.helicopter==flight.helicopter){arriving+=hexAt(record.flight.to)==target;departing+=hexAt(record.flight.from)==origin;}
                // Representative visuals only; all gameplay aircraft/missions
                // remain in the simulation. Three planes and two helicopters per target.
                if(arriving>=(flight.helicopter?2:3)||departing>=(flight.helicopter?2:5))continue;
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
            for(auto sample=first;!flight.falling&&!flight.helicopter&&sample<=target;++sample){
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
