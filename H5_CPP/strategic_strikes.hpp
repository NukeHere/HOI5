#pragma once
#include "air_missions.hpp"
#include <deque>
#include <cstdint>
#include <cmath>
#include <array>

namespace hoi5 {
enum class StrikePlatform { ground, air };
enum class StrikePhase { preparing, approaching, missiles, finished, cancelled };
enum class StrikeResult { pending, success, partial, failed };
inline constexpr const auto& strikeCategories=airTargetCategories;
inline constexpr std::array<int,4> strategicWeapons{4,5,6,7};
inline std::string_view strikePhaseName(StrikePhase phase) {
    switch(phase) {
        case StrikePhase::preparing:return "Подготовка";case StrikePhase::approaching:return "Выход на рубеж пуска";
        case StrikePhase::missiles:return "Ракеты в полёте";case StrikePhase::finished:return "Завершён";
        case StrikePhase::cancelled:return "Отменён";
    } return "";
}
inline std::string_view strikeResultName(StrikeResult result) {
    switch(result) {case StrikeResult::success:return "Успешно";case StrikeResult::partial:return "Частично успешно";
        case StrikeResult::failed:return "Неуспешно";default:return "Выполняется";}
}
// Shared by the projectile pose and its explosion. Native terrain units;
// stable throughout flight, independent of render frame and combat RNG.
inline std::array<double,2> strategicImpactOffset(int strike,unsigned projectile,int tile,unsigned campaign){
    std::uint64_t h=std::uint64_t(campaign)^std::uint64_t(strike+1)*0x9e3779b97f4a7c15ull^
        std::uint64_t(projectile+1)*0xbf58476d1ce4e5b9ull^std::uint64_t(tile+1)*0x94d049bb133111ebull;
    h=(h^(h>>30))*0xbf58476d1ce4e5b9ull;h=(h^(h>>27))*0x94d049bb133111ebull;h^=h>>31;
    const double angle=double(h&0xffffff)/16777216.*6.283185307179586;
    const double radius=22.*std::sqrt(double((h>>24)&0xffffff)/16777216.);
    return {std::cos(angle)*radius,std::sin(angle)*radius};
}
struct MissileBattery {
    int id{},owner{},tile{};
    double health=1.,movementHours{};
    std::deque<int> route;
};
struct StrategicOrder {
    int owner{},source=-1,origin=-1,weapon=4,count=1;
    StrikePlatform platform=StrikePlatform::ground;
    std::vector<int> targets;
    unsigned categories=1u<<2;
    bool nuclear{},repeat{};
    int interval=168,maximumVolleys=4;
};
struct StrategicStrike {
    int id{};
    StrategicOrder order;
    StrikePhase phase=StrikePhase::preparing;
    StrikeResult result=StrikeResult::pending;
    double created{},finished{},preparation=6.,routeProgress{},routeDistance{},repeatAt{};
    int sourceBase=-1,aircraftType=-1,carrierCount{},survivingCarriers{},current=-1;
    int launched{},intercepted{},arrived{},carrierLosses{},troopLosses{},parent=-1;
    double buildingDamage{},civilianLosses{};
    bool payloadHeld=true;
    std::string reason;
    std::vector<int> affectedTargets;
    std::vector<AirSalvo> projectiles;
    bool active() const {return phase!=StrikePhase::finished && phase!=StrikePhase::cancelled;}
};
struct StrategicOperations {
    double hours{};
    int nextBattery=1,nextStrike=1;
    std::vector<MissileBattery> batteries;
    std::deque<StrategicStrike> strikes;
};
}
