#pragma once
#include "research_models.hpp"
#include <stdexcept>
#include <tuple>
#include <cstdlib>

namespace hoi5 {
enum class VehicleKind { tank, ifv, airborne, apc };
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
inline std::string vehicleDesignError(const VehicleDesign& d,const ResearchState& research) {
    if(d.kind<VehicleKind::tank || d.kind>VehicleKind::apc || d.chassis<1 || d.chassis>3 ||
       d.armor<1 || d.armor>3 || d.roof<0 || d.roof>2 || d.engine<1 || d.engine>3 ||
       d.gun<1 || d.gun>4 || d.atgm<0 || d.atgm>2)return "Недопустимые комплектующие";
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
                                       const ResearchState& research) {
    const auto error=vehicleDesignError(d,research);
    if(!error.empty())throw std::invalid_argument(error);
    if(id<=0 || name.empty() || name.size()>160)throw std::invalid_argument("Недопустимое имя модели");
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
inline std::string_view vehicleFamily(VehicleKind kind) { return kind==VehicleKind::tank?"tank":"old_ifv"; }
inline std::string vehicleKindName(VehicleKind kind) {
    switch(kind){case VehicleKind::tank:return "Танк";case VehicleKind::ifv:return "БМП";case VehicleKind::airborne:return "БМД";default:return "БТР";}
}
// Model quantities are tracked independently of the generic equipment family.
struct VehicleInventory { std::map<int,double> models; };
struct VehicleLine {int model{};double power{},actual{},moneySpent{};std::string limit;};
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
