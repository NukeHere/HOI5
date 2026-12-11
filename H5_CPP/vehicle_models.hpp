#pragma once
#include "research_models.hpp"
#include "air_data.hpp"
#include <stdexcept>
#include <tuple>
#include <cstdlib>
#include <charconv>
#include <mutex>

namespace hoi5 {
enum class VehicleKind { tank, ifv, airborne, apc, lightFighter, multirole, strike, attackHelicopter };
inline bool isAircraftModel(VehicleKind kind) {return kind>=VehicleKind::lightFighter && kind<=VehicleKind::attackHelicopter;}
inline int aircraftModelPlatform(VehicleKind kind) {return int(kind)-int(VehicleKind::lightFighter);}
inline int aircraftModelType(VehicleKind kind) {return kind==VehicleKind::attackHelicopter?4:aircraftModelPlatform(kind);}
inline VehicleKind aircraftModelKind(int type) {return type==4?VehicleKind::attackHelicopter:VehicleKind(int(VehicleKind::lightFighter)+type);}
inline constexpr std::array<int,4> configuredAircraftTypes{0,1,2,4};
struct VehicleDesign {
    VehicleKind kind{};
    int chassis=1, armor=1, roof=0, engine=1, gun=1, atgm=0;
    bool reactive=false, topAttack=false;
    bool operator==(const VehicleDesign&) const = default;
};
struct VehiclePerformance {
    double softAttack{}, frontAttack{}, topAttack{}, frontPiercing{}, topPiercing{};
    double frontArmor{}, topArmor{}, speed{}, fuel{}, reliability{};
};
struct VehicleRecipe {
    int id{}, parent{};
    std::string name;
    VehicleDesign design;
    VehiclePerformance stats;
    std::map<std::string,double> resources;
    double money{}, work{};
};
struct AircraftModelPerformance {
    double thrust{}, range{}, detection{}, maneuver{}, reliability{}, emptyMass{}, takeoffLimit{}, payload{}, ew{};
    int missiles{};
    bool guidedMissiles{}, bombs{};
};
inline AircraftModelPerformance aircraftModelPerformance(const VehicleDesign& d) {
    const int type=aircraftModelType(d.kind);
    const int engines=d.reactive?2:1;
    const bool helicopter=aircraftTypes[type].helicopter;
    const double empty=(helicopter?5.4:8.+type*2.7)+.9*(engines-1)-.6*(d.chassis-1)+.15*(d.armor-1+d.roof)+.3*d.topAttack;
    const double thrust=(helicopter?6.2:type==0?9.5:12.)*(1.+.18*(d.engine-1))*engines;
    const double structural=(helicopter?9.6:12.+type*5.)+1.4*(d.chassis-1);
    const double limit=std::min(structural,thrust*1.52);
    const int missiles=2+2*d.atgm+(helicopter?0:type*2);
    const bool guided=d.gun==2 || d.gun==4 || (helicopter && d.gun>2);
    const bool bombs=!helicopter && d.gun>=3;
    const double weapons=missiles*.3+(bombs?(type==0?1.:2.):0.);
    return {thrust,aircraftTypes[type].range*(1.+.07*(d.chassis-1)+.055*(d.engine-1)-.05*(engines-1))-.15*(weapons-.6),
        .42+.13*d.roof+.09*d.topAttack,
        std::clamp(.65+.09*(d.chassis-1)+.15*(thrust/(empty+weapons)-1.)-.04*(helicopter?0:type),.40,1.25),
        std::clamp(.80+.04*(d.engine-1)+.08*(engines-1)-.015*d.atgm,.60,.99),
        empty,limit,weapons,.10+.16*(d.armor-1),missiles,guided,bombs};
}
inline std::string aircraftDesignError(const VehicleDesign& d,const ResearchState& research) {
    const int type=aircraftModelType(d.kind);
    if(type==4 && !research.completed.contains("helicopters1"))return "Требуются ударные вертолёты I";
    if(type>0 && type!=4 && !research.completed.contains("aviation2"))return "Требуется авиация II";
    if(type==0 && d.gun>=3 && !d.topAttack)return "Для бомб на лёгкой платформе нужна бортовая электроника II";
    for(const auto& [branch,level,baseline]:std::array<std::tuple<std::string_view,int,int>,8>{{
        {"airframe",d.chassis,1},{"airborneew",d.armor,1},{"airborneradar",d.roof,0},
        {"jetengines",d.engine,1},{"airweapons",d.gun,1},{"airhardpoints",d.atgm,0},
        {"twinjets",int(d.reactive),0},{"avionics",d.topAttack?2:1,1}}}) {
        if(level<=baseline)continue;
        const auto id=std::string(branch)+std::to_string(level);
        if(!research.completed.contains(id)) {
            const auto* technology=researchTechnology(id);
            return "Требуется: "+(technology?technology->name:id);
        }
    }
    const auto stats=aircraftModelPerformance(d);
    if(stats.emptyMass+stats.payload>stats.takeoffLimit)return "Превышена допустимая взлётная масса";
    return {};
}
inline std::string vehicleDesignError(const VehicleDesign& d,const ResearchState& research) {
    if(d.kind<VehicleKind::tank || d.kind>VehicleKind::attackHelicopter || d.chassis<1 || d.chassis>3 ||
       d.armor<1 || d.armor>3 || d.roof<0 || d.roof>2 || d.engine<1 || d.engine>3 ||
       d.gun<1 || d.gun>4 || d.atgm<0 || d.atgm>2)return "Недопустимые комплектующие";
    if(isAircraftModel(d.kind))return aircraftDesignError(d,research);
    if(d.kind==VehicleKind::airborne && (d.armor>1 || d.roof>1 || d.gun>2))return "Превышена допустимая масса БМД";
    if(d.kind==VehicleKind::apc && d.gun>1)return "Шасси БТР не поддерживает это орудие";
    if(d.armor>d.chassis || std::min(d.gun,3)>d.chassis)return "Требуется более совершенное шасси";
    const auto missing=[&](std::string prefix,int level,int baseline) {
        return level>baseline && !research.completed.contains(prefix+std::to_string(level));
    };
    for(const auto& [branch,level,baseline]:std::vector<std::tuple<std::string,int,int>>{
        {"chassis",d.chassis,1},{"armor",d.armor,1},{"roof",d.roof,0},{"engines",d.engine,1},
        {"gun",d.gun,1},{"atgm",d.atgm,0},{"reactive",d.reactive?1:0,0},{"topattack",d.topAttack?1:0,0}})
        if(missing(branch,level,baseline)) {
            const auto* t=researchTechnology(branch+std::to_string(level));
            return "Требуется: "+(t?t->name:branch);
        }
    if(d.topAttack && !d.atgm)return "Для атаки сверху требуется установка ПТУР";
    return {};
}
inline VehicleRecipe makeVehicleRecipe(int id,int parent,std::string name,const VehicleDesign& d,
                                       const ResearchState& research,bool legacyCosts=false,bool legacyChassis=false,bool legacyMaterials=false) {
    const auto error=vehicleDesignError(d,research);
    if(!error.empty())throw std::invalid_argument(error);
    if(id<=0 || name.empty() || name.size()>160)throw std::invalid_argument("Недопустимое имя модели");
    if(isAircraftModel(d.kind)) {
        const auto air=aircraftModelPerformance(d);
        const double size=d.kind==VehicleKind::attackHelicopter?.76:1.+.33*aircraftModelType(d.kind);
        const double engines=d.reactive?2.:1.;
        VehicleRecipe result{id,parent,std::move(name),d,{}, {},0,0};
        result.stats.speed=air.maneuver;
        result.stats.reliability=air.reliability;
        result.resources={{"steel",size*(32.+d.atgm*2.)},{"machinery",16.*engines*d.engine},
            {"electronics",size*(8.+d.roof*4.+d.armor*2.)}};
        if(d.chassis>1)result.resources["composite_materials"]=size*7.*(d.chassis-1);
        if(d.topAttack || d.roof>0 || d.armor>1)result.resources["advanced_electronics"]=size*(2.+d.roof+d.armor);
        if(d.roof==2 && d.topAttack)result.resources["high_speed_electronics"]=2.*size;
        result.money=size*125000.+engines*35000.*d.engine+9000.*(d.roof+d.armor+d.atgm);
        result.work=size*(10.+d.chassis+d.armor+d.roof+d.atgm)+4.*engines*d.engine;
        if(!legacyMaterials) {
            result.resources["bauxite"]+=size*(8.+3.*d.chassis);
            result.resources["nickel"]+=engines*d.engine*1.5;
            result.resources["alloying_additives"]+=engines*d.engine*2.;
            if(d.chassis>1)result.resources["graphite"]+=size*2.*(d.chassis-1);
        }
        return result;
    }
    const double size=d.kind==VehicleKind::tank?1.:d.kind==VehicleKind::ifv?.6:d.kind==VehicleKind::airborne?.4:.45;
    VehicleRecipe r{id,parent,std::move(name),d,{}, {},0,0};
    auto& s=r.stats;
    s.softAttack=(d.kind==VehicleKind::tank?8.:12.)*(1.+.2*(d.gun-1));
    s.frontAttack=12.*size*d.gun+6*d.atgm;
    s.topAttack=d.topAttack?8.*d.atgm:0.;
    s.frontPiercing=20.*d.gun+8*d.atgm;s.topPiercing=d.topAttack?12.:1.;
    s.frontArmor=(20.*d.armor+(d.reactive?8.:0.))*size;
    s.topArmor=(4.+5*d.roof)*size;
    s.speed=std::clamp(1.5+.3*d.engine-.12*(d.armor-1)-.08*d.roof,.5,3.);
    s.fuel=size*(1.+.15*d.engine+.12*d.armor);
    s.reliability=std::clamp(1.-.03*d.atgm-.02*d.roof-.02*(d.armor-1),.6,1.);
    r.resources={{"steel",size*(24.+6*d.armor)},{"machinery",size*(8.+4*d.engine)},
                 {"electronics",size*4.+3*d.atgm+(d.topAttack?4.:0.)}};
    r.resources["steel"]+=size*(3*(d.gun-1)+2*d.roof);
    if(d.armor==3)r.resources["chemicals"]+=5*size;
    if(d.reactive)r.resources["chemicals"]+=3*size;
    r.money=size*(6000.+1500*d.armor+1500*d.engine+1000*d.gun)+2500*d.atgm+1000*d.roof;
    r.work=size*(5.+d.armor+d.engine+d.gun)+d.atgm+d.roof;
    if(!legacyCosts && !legacyChassis && d.chassis>1) {
        const double upgrade=d.chassis-1;
        s.frontArmor+=size*upgrade*3.;
        s.speed=std::min(3.,s.speed+.10*upgrade);
        s.reliability=std::min(1.,s.reliability+.015*upgrade);
        s.fuel+=size*.06*upgrade;
        r.resources["steel"]+=size*4.*upgrade;
        r.resources["machinery"]+=size*2.*upgrade;
        r.work+=size*.8*upgrade;
        r.money+=size*750.*upgrade;
    }
    if(!legacyCosts) {
        if(d.armor==3) {
            r.resources["composite_materials"]+=6*size;
            r.work+=size;
        }
        if(d.reactive) {
            r.resources["composite_materials"]+=3*size;
            r.resources["steel"]+=4*size;
            r.money+=1800*size;
            r.work+=1.5*size;
        }
        if(d.engine>=2 || d.atgm>=1) {
            r.resources["advanced_electronics"]+=size*(d.engine>=2?2.:0.)+2.*d.atgm;
            r.work+=.6*size+.35*d.atgm;
        }
        if(d.chassis==3 || d.topAttack) {
            r.resources["high_speed_electronics"]+=size*(d.chassis==3?3.:0.)+(d.topAttack?2.:0.);
            r.work+=1.2*size+(d.topAttack?.8:0.);
        }
    }
    if(!legacyMaterials && !legacyCosts) {
        if(d.armor>=2) {
            r.resources["alloying_additives"]+=size*2.*(d.armor-1);
            r.resources["nickel"]+=size*(d.armor-1);
        }
        if(d.roof>0) {
            r.resources["bauxite"]+=size*2.*d.roof;
            r.resources["zinc"]+=size*.5*d.roof;
            r.resources["composite_materials"]+=size*d.roof;
        }
    }
    return r;
}
inline const VehiclePerformance& baselineVehiclePerformance(VehicleKind kind) {
    static const std::array<VehiclePerformance,4> values=[] {
        std::array<VehiclePerformance,4> result;
        for(int i=0;i<4;++i) {
            VehicleDesign design;design.kind=VehicleKind(i);
            result[i]=makeVehicleRecipe(1,0,"base",design,ResearchState{}).stats;
        }
        return result;
    }();
    return values[std::size_t(kind)];
}
struct VehicleModelRegistry {
    int nextId=1;
    std::vector<VehicleRecipe> recipes;
    int create(std::string name,const VehicleDesign& d,const ResearchState& research,int parent=0) {
        if(parent && std::ranges::none_of(recipes,[&](const auto& r){return r.id==parent;}))
            throw std::invalid_argument("Исходная модель не найдена");
        auto recipe=makeVehicleRecipe(nextId,parent,std::move(name),d,research);
        recipes.push_back(std::move(recipe));return nextId++;
    }
    const VehicleRecipe* find(int id) const {
        // IDs are append-only in normal campaigns. Retain the linear fallback
        // for sparse imported/test registries without changing serialized data.
        static const bool legacyLookup=std::getenv("HOI5_LEGACY_VEHICLE_LOOKUP")!=nullptr;
        if(!legacyLookup && id>0 && std::size_t(id)<=recipes.size() && recipes[std::size_t(id)-1].id==id)
            return &recipes[std::size_t(id)-1];
        for(const auto& r:recipes)if(r.id==id)return &r;
        return nullptr;
    }
};
inline std::string_view vehicleFamily(VehicleKind kind) {
    return isAircraftModel(kind)?aircraftTypes[aircraftModelType(kind)].key:kind==VehicleKind::tank?"tank":"old_ifv";
}
inline constexpr std::array<std::string_view,6> modeledEquipment{"tank","old_ifv","light_fighter","multirole_fighter","fighter_bomber","attack_helicopter"};
inline std::string vehicleKindName(VehicleKind kind) {
    if(isAircraftModel(kind))return std::string(aircraftNames[aircraftModelType(kind)]);
    switch(kind){case VehicleKind::tank:return "Танк";case VehicleKind::ifv:return "БМП";case VehicleKind::airborne:return "БМД";default:return "БТР";}
}
// Model quantities are tracked independently of the generic equipment family.
struct VehicleInventory { std::map<int,double> models; };
struct VehicleLine {int model{};double power{},actual{},moneySpent{};std::string limit;};
inline bool vehicleUpgrade(std::string_view key) {return key.starts_with("upgrade:");}
inline int vehicleRecipeId(std::string_view key) {
    constexpr std::string_view prefix="vehicle:";
    if(vehicleUpgrade(key))key.remove_prefix(8);
    else if(key.starts_with(prefix))key.remove_prefix(prefix.size());
    else return 0;
    int id{};
    auto [end,error]=std::from_chars(key.data(),key.data()+key.size(),id);
    return error==std::errc{} && end==key.data()+key.size() && id>0?id:0;
}
inline std::string_view vehicleRecipeKey(int id,bool upgrade=false) {
    static std::map<std::pair<int,bool>,std::string> keys;
    static std::mutex mutex;
    const std::lock_guard lock(mutex);
    auto [it,inserted]=keys.try_emplace({id,upgrade});
    if(inserted)it->second=(upgrade?"upgrade:":"vehicle:")+std::to_string(id);
    return it->second;
}
inline const VehicleRecipe* vehicleUpgradeSource(const VehicleModelRegistry& registry,const VehicleRecipe& target) {
    const auto* source=registry.find(target.parent);
    return source && source->design.kind==target.design.kind?source:nullptr;
}
inline double vehicleUpgradeMaterial(const VehicleRecipe* source,std::string_view key,double amount) {
    if(!source)return amount;
    const auto previous=source->resources.find(std::string(key));
    return std::max(0.,amount-(previous==source->resources.end()?0.:previous->second));
}
struct VehicleOffer {
    int quantity{};
    double price{}; // Zero uses the market valuation at the time of sale.
};
struct VehicleCountry {std::set<int> owned;VehicleInventory stock;std::vector<VehicleLine> lines;};
inline double vehicleCount(const VehicleModelRegistry& registry,const VehicleInventory& stock,std::string_view family) {
    double total=0;for(auto [id,count]:stock.models)if(const auto* r=registry.find(id);r && vehicleFamily(r->design.kind)==family)total+=std::max(0.,count);
    return total;
}
inline void scaleVehicleFamily(const VehicleModelRegistry& registry,VehicleInventory& stock,std::string_view family,double factor) {
    for(auto& [id,count]:stock.models)if(const auto* r=registry.find(id);r && vehicleFamily(r->design.kind)==family)count*=std::clamp(factor,0.,1.);
}
// The model ledger is a subset of the generic stock. Untagged units are old equipment.
inline void reconcileVehicles(const VehicleModelRegistry& registry,VehicleInventory& stock,std::string_view family,double generic) {
    const double count=vehicleCount(registry,stock,family);
    if(count>std::max(0.,generic) && count>0)scaleVehicleFamily(registry,stock,family,std::max(0.,generic)/count);
}
inline void transferVehicles(const VehicleModelRegistry& registry,VehicleInventory& from,VehicleInventory& to,
                             std::string_view family,double amount,double genericBefore) {
    reconcileVehicles(registry,from,family,genericBefore);
    const double ratio=genericBefore>0?std::clamp(amount/genericBefore,0.,1.):0.;
    for(auto& [id,count]:from.models)if(const auto* r=registry.find(id);r && vehicleFamily(r->design.kind)==family) {
        const double moved=count*ratio;to.models[id]+=moved;count-=moved;
    }
}
inline double produceVehicles(const VehicleRecipe& recipe,double power,double hours,double freeCapacity,
                              double& money,std::map<std::string,double>& resources,VehicleInventory& stock) {
    if(!std::isfinite(power) || !std::isfinite(hours) || !std::isfinite(money) ||
       !std::isfinite(freeCapacity) || !std::isfinite(recipe.work) || !std::isfinite(recipe.money) ||
       power<=0 || hours<=0 || recipe.work<=0 || recipe.money<=0)return 0;
    double count=std::min({power*hours/(720.*recipe.work),std::max(0.,money)/recipe.money,std::max(0.,freeCapacity)});
    for(const auto& [key,need]:recipe.resources)if(need>0) {
        const auto it=resources.find(key);const double available=it==resources.end()?0.:it->second;
        if(!std::isfinite(available))return 0;
        count=std::min(count,std::max(0.,available)/need);
    }
    if(count<=0)return 0;
    for(const auto& [key,need]:recipe.resources)resources[key]=std::max(0.,resources[key]-need*count);
    money=std::max(0.,money-recipe.money*count);stock.models[recipe.id]+=count;return count;
}
inline VehiclePerformance vehicleContribution(const VehicleModelRegistry& registry,const VehicleInventory& inventory,
                                              VehicleKind kind,double required) {
    VehiclePerformance result{};if(required<=0)return result;
    double total=0;
    for(const auto& [id,count]:inventory.models)if(const auto* r=registry.find(id);r && r->design.kind==kind)
        total+=std::max(0.,count);
    const double denominator=std::max(required,total);
    for(const auto& [id,count]:inventory.models)if(const auto* r=registry.find(id);r && r->design.kind==kind) {
        const double weight=std::max(0.,count)/denominator;
        for(auto field:{&VehiclePerformance::softAttack,&VehiclePerformance::frontAttack,&VehiclePerformance::topAttack,
            &VehiclePerformance::frontPiercing,&VehiclePerformance::topPiercing,&VehiclePerformance::frontArmor,
            &VehiclePerformance::topArmor,&VehiclePerformance::speed,&VehiclePerformance::fuel,&VehiclePerformance::reliability})
            result.*field+=r->stats.*field*weight;
    }
    return result;
}
}
