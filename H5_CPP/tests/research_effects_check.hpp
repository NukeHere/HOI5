#pragma once
inline int checkResearchEffects() {
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    const auto close=[](double a,double b){return std::abs(a-b)<1e-7*std::max(1.,std::abs(b));};
    auto world=generateWorld(20,2,188277,1);world.ensureResearch();
    const auto baseline=world.research[0].completed;
    for(const std::string_view key:{"tactical_cruise_missile","small_ballistic_missile","heavy_strategic_missile","nuclear_warhead"}) {
        world.capacities[0][hoi5::storageBucket(key)]=1e8;
        const auto technology=World::recipeResearch(key);
        check(!technology.empty() && !world.canAcquireResource(0,key),"Starting strategic technology restriction missing");
        check(!world.changeResourceContract(0,key,true,1.,1e8),"Locked item accepted as a purchase");
        check(world.market.changeContract(0,key,true,1.,1e8),"Could not simulate an existing purchase contract");
        const auto filled=[&] {
            const auto orders=world.forecastMarketPlan(0);
            return std::ranges::any_of(orders.fills,[&](const auto& fill){
                return fill.resource==key && fill.buyer==0 && fill.amount>0.;
            });
        };
        check(!filled(),"Existing contract bypassed research");
        world.research[0].completed.insert(technology);
        check(filled(),"Unlocked item could not be purchased");
        world.research[0].completed.erase(technology);
        check(world.changeResourceContract(0,key,true,-1.,1e8),"Could not remove a locked old contract");
    }
    {
        const std::array<hoi5::MarketOrder,2> orders{{{0,"coal",true,100.},{0,"fertilizer",true,100.}}};
        hoi5::MarketRules rules;
        rules.budget=[](int){return 1e6;};
        rules.externalAccess=[](int){return true;};
        rules.externalLimit=[](int,bool){return 100.;};
        rules.externalPrice=[](std::string_view,bool,int){return 1.;};
        rules.stock=[](int,std::string_view){return 0.;};
        rules.freeStorage=[](int,std::string_view){return 1e6;};
        rules.bucket=[](std::string_view key){return key;};
        rules.externalSupply={{"coal",100.},{"fertilizer",100.}};
        const auto cleared=hoi5::clearMarket(orders,rules,0);
        check(cleared.fills.size()==2 && close(cleared.remaining[0],50.) && close(cleared.remaining[1],50.),
            "An earlier resource monopolized the shared external trade limit");
    }
    const auto initial=hoi5::startingStockpile(188277,world.profiles[0].scale);
    check(close(world.stockpiles[0].at("tactical_cruise_missile"),initial.at("tactical_cruise_missile")*.25),
        "Stock of a locked weapon was not quartered");
    world.tiles[world.capitals[0]].buildings[hoi5::industry].area=4;
    world.tiles[world.capitals[0]].buildings[hoi5::refinery]={1,1};
    hoi5::ProductionPlan plan{{"steel",100},{"oil_refining",100},{"guided_bomb",20}};
    const auto model=[&](const std::string& technology) {
        world.research[0].completed=baseline;if(!technology.empty())world.research[0].completed.insert(technology);
        return world.buildResearchProduction(world.tiles,world.size,0,world.profiles[0].population,{},&plan,world.profiles[0].industryEfficiency);
    };
    const auto base=model("");
    check(close(model("organization1").totalPower,base.totalPower*1.05),"Organization does not change industrial power");
    check(close(model("automation1").totalPower,base.totalPower*1.08),"Automation does not change industrial power");
    const auto precision=model("precision1");
    check(close(hoi5::value(precision.lines[0].inputs,"iron_ore"),hoi5::value(base.lines[0].inputs,"iron_ore")*.97),"Precision does not reduce material inputs");
    auto stocks=world.stockpiles[0];for(auto [key,value]:hoi5::TRADE_BASE_PRICES)stocks[key]=1e8;
    auto old=stocks,improved=stocks;
    hoi5::runProduction(base,old,720,[&](auto key,double amount){old[key]+=amount;});
    hoi5::runProduction(precision,improved,720,[&](auto key,double amount){improved[key]+=amount;});
    check(improved["iron_ore"]>old["iron_ore"] && close(improved["steel"],old["steel"]),"Precision UI bonus does not affect actual resource consumption");
    check(close(hoi5::value(model("metallurgy1").lines[0].inputs,"iron_ore"),hoi5::value(base.lines[0].inputs,"iron_ore")*.96),"Metallurgy bonus missing");
    const auto refining=model("refining1");
    const double baseFuel=hoi5::value(base.passive[hoi5::semiFinished].outputs,"refined_fuel");
    check(baseFuel>0 && close(hoi5::value(refining.passive[hoi5::semiFinished].outputs,"refined_fuel"),baseFuel*1.05),"Refining yield bonus missing");
    auto oldRefining=stocks,improvedRefining=stocks;
    hoi5::runProduction(base,oldRefining,720,[&](auto key,double amount){oldRefining[key]+=amount;});
    hoi5::runProduction(refining,improvedRefining,720,[&](auto key,double amount){improvedRefining[key]+=amount;});
    check(improvedRefining["refined_fuel"]>oldRefining["refined_fuel"] && close(improvedRefining["oil"],oldRefining["oil"]),"Refining bonus does not reach actual stocks");
    check(close(hoi5::value(model("agronomy1").passive[hoi5::raw].outputs,"food"),hoi5::value(base.passive[hoi5::raw].outputs,"food")*1.05),"Agronomy bonus missing");
    check(close(hoi5::value(model("mechanization1").passive[hoi5::raw].outputs,"food"),hoi5::value(base.passive[hoi5::raw].outputs,"food")*1.05),"Farm mechanization bonus missing");
    const auto fertilizer=model("fertilizers1");
    check(hoi5::value(base.passive[hoi5::raw].outputs,"food")>0 && hoi5::value(base.passive[hoi5::agriculture].outputs,"food")>0,"Agriculture fixture has no production");
    check(close(hoi5::value(fertilizer.passive[hoi5::agriculture].outputs,"food"),hoi5::value(base.passive[hoi5::agriculture].outputs,"food")*(1.+1./6.)),"Fertilizer yield bonus missing");
    check(close(hoi5::value(fertilizer.passive[hoi5::agriculture].inputs,"fertilizer"),hoi5::value(base.passive[hoi5::agriculture].inputs,"fertilizer")*.95),"Fertilizer economy missing");
    auto oldFarms=stocks,improvedFarms=stocks;
    hoi5::runProduction(base,oldFarms,720,[&](auto key,double amount){oldFarms[key]+=amount;});
    hoi5::runProduction(fertilizer,improvedFarms,720,[&](auto key,double amount){improvedFarms[key]+=amount;});
    check(improvedFarms["food"]>oldFarms["food"] && improvedFarms["fertilizer"]>oldFarms["fertilizer"],"Fertilizer bonus does not reach actual stocks");
    const auto mining=model("mining1");double before=0,after=0;
    for(auto [key,amount]:base.passive[hoi5::raw].outputs)if(key!="food")before+=amount;
    for(auto [key,amount]:mining.passive[hoi5::raw].outputs)if(key!="food")after+=amount;
    check(before>0 && close(after,before*1.06),"Mining output bonus missing");
    check(base.lines[2].plannedUnits==0 && model("bombs2").lines[2].plannedUnits>0,"Research does not unlock actual weapon production");
    world.research[0].completed=baseline;world.rebuildEconomy();const auto capacity=world.capacities[0];
    world.research[0].completed.insert("logistics1");world.rebuildEconomy();
    check(close(hoi5::value(world.capacities[0],"raw"),hoi5::value(capacity,"raw")*1.08),"Storage capacity bonus missing");
    auto& tile=world.tiles[world.capitals[0]];tile.supply=.5;tile.buildings[hoi5::fortification]={1,1};
    Division unit;unit.owner=0;unit.q=world.capitals[0]%world.size;unit.r=world.capitals[0]/world.size;
    check(close(world.supplyRatio(unit),.52),"Logistics does not affect unit supply");
    const auto fort=world.battleDefenseBonuses(world.capitals[0],0,.5).second;world.research[0].completed.insert("forts1");
    check(close(world.battleDefenseBonuses(world.capitals[0],0,.5).second,fort*1.1),"Fortification bonus missing");
    hoi5::AirDefense battery{0,world.capitals[0],1,100};hoi5::AirWing wing{1,world.capitals[1],0,10};
    const auto chance=world.groundAircraftHitChance(battery,wing,world.capitals[0]);
    world.research[0].completed.insert("radar2");
    const auto detected=world.groundAircraftHitChance(battery,wing,world.capitals[0]);
    check(chance>0 && detected>chance,"Radar bonus does not change interception");
    world.research[1].completed.insert("ew2");check(world.groundAircraftHitChance(battery,wing,world.capitals[0])<detected,"EW does not protect aircraft");
    world.research[0].completed.insert("airdefense3");check(world.researchDefenseChannels(0,4)==6,"PVO does not gain engagement channels");
    // Compare real construction ticks with identical resources and projects.
    world.research[0].completed=baseline;world.research[0].slots={};world.profiles[0].budget=1e9;world.profiles[1].budget=0;
    for(auto [key,value]:hoi5::TRADE_BASE_PRICES)world.stockpiles[0][key]=1e7;
    world.construction.queues.assign(world.profiles.size(),{});world.construction.queues[0].push_back({world.capitals[0],0,0.,.2,1800.,1200000.,{{"construction_goods",2400.}}});
    auto faster=world;faster.research[0].completed.insert("construction1");world.advance(6);faster.advance(6);
    check(world.construction.queues[0].size()==1 && faster.construction.queues[0].size()==1,"Construction test finished too early");
    check(close(faster.construction.queues[0][0].progress,world.construction.queues[0][0].progress*1.08),"Construction research does not speed real projects");
    std::cout<<"Research effects verified against production, actual stock consumption, storage, supply, defenses and construction\n";return 0;
}
inline int checkResearchBots() {
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    {
        auto switched=generateWorld(20,2,188278,1);
        switched.startBots(188278);
        switched.profiles[1].budget=1e9;
        check(switched.controlCountry(1),"Could not take control of bot country");
        switched.planResearchBots();
        auto& state=switched.research[1];
        const auto first=state.slots[0].technology;
        check(!first.empty(),"An existing bot left its research slots idle after F4");
        state.slots[0].hours=hoi5::researchTechnology(first)->days*24.-1.;
        switched.advance(6);
        check(state.completed.contains(first) && !state.slots[0].technology.empty() &&
            state.slots[0].technology!=first,"F4 stopped research progress or stopped the next project");
        check(switched.research[0].slots[0].technology.empty(),"Automatic research changed the human country");
        switched.networkGame=true;
        switched.networkHumans[1]=true;
        state.slots={};
        switched.planResearchBots();
        check(std::ranges::none_of(state.slots,[](const auto& slot){return !slot.technology.empty();}),
            "AI scheduled research for a LAN player");
    }
    auto world=generateWorld(20,2,188278,1);world.ensureResearch();world.supplyBots.clear();world.supplyBots.push_back({1,0});
    auto& bot=world.supplyBots.front();bot.course={hoi5::BotCourse::defense,0};
    world.profiles[1].budget=1e9;for(auto [key,price]:hoi5::TRADE_BASE_PRICES)world.stockpiles[1][key]=1e9;
    check(world.nextResearchPrerequisite(1,"atgm2")=="electronics2","Bot does not research missing prerequisites");
    const auto human=world.research[0].slots;
    world.planResearchBots();check(world.research[1].slots[0].technology=="radar1","Defensive bot ignored its strategy");
    std::set<std::string> active;for(const auto& s:world.research[1].slots)if(!s.technology.empty())check(active.insert(s.technology).second,"Bot duplicated research slots");
    check(active.size()==4 && world.research[0].slots[0].technology==human[0].technology,"Rich bot left research idle or modified human projects");
    world.research[1].slots={};world.stockpiles[1]["consumer_goods"]=0;world.planResearchBots();
    check(world.research[1].slots[0].technology=="organization1","Bot ignored goods shortage in favour of military research");
    world.stockpiles[1]["consumer_goods"]=1e9;
    world.research[1].slots={};bot.course={hoi5::BotCourse::development,-1};world.planResearchBots();
    check(world.research[1].slots[0].technology=="organization1","Development bot ignored industrial research");
    std::function<void(const std::string&)> finish=[&](const std::string& id) {
        if(world.research[1].completed.contains(id))return;
        const auto* t=hoi5::researchTechnology(id);if(!t)return;
        for(const auto& parent:t->prerequisites)finish(parent);world.research[1].completed.insert(id);
    };
    for(auto [id,weight]:world.botResearchTargets(1))finish(id);
    world.research[1].slots={};world.planResearchBots();
    check(std::ranges::count_if(world.research[1].slots,[](const auto& s){return !s.technology.empty();})==4,"Bot failed to fill idle slots with long-term research");
    for(const auto& t:hoi5::researchCatalog())if(t.exclusiveGroup.empty())world.research[1].completed.insert(t.id);
    world.research[1].slots={};bot.course={hoi5::BotCourse::defense,0};
    world.tiles[world.capitals[1]].buildings[hoi5::industry].area=4;
    for(auto [key,value]:hoi5::TRADE_BASE_PRICES)world.stockpiles[1][key]=100000;
    world.rebuildEconomy();world.capacities[1]["finished"]=1e9;
    Division unit;unit.owner=1;unit.q=world.capitals[1]%world.size;unit.r=world.capitals[1]/world.size;
    unit.design=&hoi5::divisionTemplates[1];unit.combat=unit.design->combat;unit.supplies=unit.design->capacity;
    unit.speed=unit.design->speed;unit.lastSupplyRatio=1;world.divisions.push_back(unit);
    world.planBotVehicleModels(1);check(!world.vehicleCountries[1].owned.empty() && !world.vehicleCountries[1].lines.empty(),"Bot did not create vehicle models");
    for(const auto& line:world.vehicleCountries[1].lines)check(hoi5::vehicleDesignError(world.vehicleModels.find(line.model)->design,world.research[1]).empty(),"Bot used unavailable components");
    const double budget=world.profiles[1].budget;world.advanceVehicleProduction(720);
    check(world.profiles[1].budget<budget,"Bot produced models without paying");
    auto& deployed=world.divisions.back();world.refitVehicleEquipment(deployed,24);world.refreshVehicleCombat(deployed);
    check(hoi5::vehicleCount(world.vehicleModels,deployed.vehicleEquipment["tank"],"tank")>0 && deployed.combat.frontArmor>unit.combat.frontArmor,"Bot's new technology never reached its divisions");
    const auto size=world.vehicleModels.recipes.size();world.profiles[1].budget=0;world.planBotVehicleModels(1);
    check(world.vehicleModels.recipes.size()==size,"Insolvent bot received free designs");
    std::cout<<"Bot strategy, prerequisite planning, four slots, component restrictions, paid production and field re-equipment passed\n";return 0;
}
