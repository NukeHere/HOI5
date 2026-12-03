#include "../vehicle_models.hpp"
#include <iostream>
#include <stdexcept>
void check(bool value,const char* message) { if(!value)throw std::runtime_error(message); }
int main() {
    using namespace hoi5;
    try {
        ResearchState r;
        for(const auto& t:researchCatalog())for(const auto& p:t.prerequisites)
            check(researchTechnology(p)!=nullptr,"Missing prerequisite");
        std::set<std::string> reached;
        for(std::size_t pass=0;pass<researchCatalog().size();++pass)
            for(const auto& t:researchCatalog())if(std::ranges::all_of(t.prerequisites,[&](const auto& p){return reached.contains(p);}))reached.insert(t.id);
        check(reached.size()==researchCatalog().size(),"Research dependency cycle");
        ResearchState exclusive;exclusive.completed.insert("layout1");
        check(exclusive.start(0,"concentration1"),"Cannot select exclusive branch");
        check(!exclusive.start(1,"dispersion1") && exclusive.exclusiveConflict("dispersion1"),"Opposing branch remained available");
        exclusive.slots[0].hours=24*20;const double earlyFee=exclusive.exclusiveSwitchFee("dispersion1");
        exclusive.slots[0].hours=24*40;check(exclusive.exclusiveSwitchFee("dispersion1")>earlyFee,"Switch fee does not grow with progress");
        double poor=1;check(!exclusive.switchExclusiveBranch(1,"dispersion1",poor) && poor==1 && exclusive.slots[0].hours==24*40,"Unfunded switch changed state");
        exclusive.completed.insert("concentration1");exclusive.slots[0]={"concentration2",24*10,false};
        const double fee=exclusive.exclusiveSwitchFee("dispersion1");double funds=1000000;
        check(exclusive.switchExclusiveBranch(1,"dispersion1",funds),"Paid switch failed");
        check(funds==1000000-fee && !exclusive.completed.contains("concentration1") && exclusive.slots[0].technology.empty() && exclusive.slots[1].technology=="dispersion1","Paid switch did not remove upgrades and projects");
        check(exclusive.exclusiveConflict("concentration1"),"Old branch unlocked after paid switch");
        check(!r.start(0,"electronics2"),"Prerequisite bypass");
        check(r.start(0,"electronics1"),"Cannot start");
        check(!r.start(1,"electronics1"),"Duplicate research");
        double budget=0;r.advance(24,budget);
        check(r.slots[0].fundingPaused && r.slots[0].hours==0,"Funding pause");
        budget=-500;r.advance(24,budget);check(budget==-500,"Research erased treasury debt");
        check(researchTechnology("electronics1")->dailyCost==5000. && r.plannedExpense(720.)==150000.,
            "Base research and budget projection disagree");
        budget=researchTechnology("electronics1")->dailyCost;r.advance(24,budget);
        check(r.slots[0].hours==24 && budget==0,"Research payment");
        check(!r.start(0,"materials1"),"Replacement without confirmation");
        check(r.start(0,"materials1",true) && r.slots[0].hours==0,"Replacement reset");
        budget=1e9;r.advance(24000,budget);
        check(r.completed.contains("materials1") && r.slots[0].technology.empty(),"Completion");
        for(const auto& t:researchCatalog())r.completed.insert(t.id);
        VehicleModelRegistry registry;VehicleDesign base;
        const int old=registry.create("Т-1",base,r);
        auto upgraded=base;upgraded.chassis=3;upgraded.armor=3;upgraded.gun=3;
        upgraded.atgm=2;upgraded.topAttack=true;upgraded.reactive=true;
        const int modern=registry.create("Т-1М",upgraded,r,old);
        check(registry.find(old)->design.armor==1,"Editing changed existing model");
        check(registry.find(modern)->money>registry.find(old)->money,"Upgrade price");
        const auto modernRecipe=registry.find(modern);
        check(modernRecipe->work>registry.find(old)->work && modernRecipe->resources.contains("advanced_electronics") &&
            modernRecipe->resources.contains("high_speed_electronics"),"Modern modules must require specialized inputs and more work");
        const auto legacyRecipe=makeVehicleRecipe(modern,old,"old costs",upgraded,r,true);
        check(!legacyRecipe.resources.contains("high_speed_electronics") && legacyRecipe.work<modernRecipe->work,
            "Legacy blueprint cost compatibility");
        auto reinforced=base;
        reinforced.chassis=2;
        const auto stronger=makeVehicleRecipe(102,old,"Chassis II",reinforced,r);
        const auto former=makeVehicleRecipe(102,old,"Legacy chassis II",reinforced,r,false,true);
        const auto& original=*registry.find(old);
        check(stronger.stats.frontArmor>original.stats.frontArmor && stronger.stats.speed>original.stats.speed &&
            stronger.work>original.work && stronger.resources.at("steel")>original.resources.at("steel") &&
            former.stats.frontArmor==original.stats.frontArmor,"Chassis II should give a tradeoff and retain legacy formulas");
        ResearchState full;
        full.completeTechnologyCatalog();
        check(full.allTechnologiesCompleted() && !full.exclusiveConflict("concentration1") &&
            !full.exclusiveConflict("dispersion1"),"Sandbox research should unlock both policy branches");
        VehicleInventory mixed;mixed.models={{old,228},{modern,12}};
        auto stats=vehicleContribution(registry,mixed,VehicleKind::tank,240);
        const double expected=registry.find(old)->stats.frontArmor*.95+registry.find(modern)->stats.frontArmor*.05;
        check(std::abs(stats.frontArmor-expected)<1e-9,"Weighted 5 percent equipment");
        mixed.models={{modern,12}};
        stats=vehicleContribution(registry,mixed,VehicleKind::tank,240);
        check(std::abs(stats.frontArmor-registry.find(modern)->stats.frontArmor*.05)<1e-9,"Missing equipment gives full stats");
        std::map<std::string,double> resources;VehicleInventory output;budget=1e9;
        check(produceVehicles(*registry.find(old),100,720,100,budget,resources,output)==0,"Produced without resources");
        resources={{"steel",300},{"machinery",120},{"electronics",40}};budget=registry.find(old)->money*2;
        check(std::abs(produceVehicles(*registry.find(old),100,720,100,budget,resources,output)-2)<1e-9,"Money limit");
        check(budget==0 && output.models[old]==2,"Payment or output");
        VehicleInventory transferred;const auto before=output.models[old];
        transferVehicles(registry,output,transferred,"tank",1,2);
        check(output.models[old]+transferred.models[old]==before && transferred.models[old]==1,"Transfer duplicated vehicle models");
        reconcileVehicles(registry,output,"tank",.5);check(output.models[old]==.5,"Model stock exceeded generic stock");
        auto airborne=upgraded;airborne.kind=VehicleKind::airborne;
        check(!vehicleDesignError(airborne,r).empty(),"Airborne mass limit");
        for(auto kind:{VehicleKind::tank,VehicleKind::ifv,VehicleKind::airborne,VehicleKind::apc}) {
            auto d=base;d.kind=kind;check(vehicleDesignError(d,ResearchState{}).empty(),"Baseline vehicle unavailable");
            const auto expected=makeVehicleRecipe(1,0,"base",d,ResearchState{}).stats;
            const auto cached=baselineVehiclePerformance(kind);
            check(cached.frontArmor==expected.frontArmor && cached.frontAttack==expected.frontAttack && cached.fuel==expected.fuel,"Cached baseline changed vehicle characteristics");
        }
        VehicleModelRegistry sparse;
        sparse.recipes={*registry.find(modern),*registry.find(old)};
        check(sparse.find(old) && sparse.find(old)->id==old && sparse.find(modern) && sparse.find(modern)->id==modern,
              "Fast registry lookup must retain sparse/reordered compatibility");
        std::cout<<"Research and vehicle model checks passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
