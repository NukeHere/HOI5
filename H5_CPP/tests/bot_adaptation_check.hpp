#pragma once
inline void exportBotAdaptation(const World& world,const std::filesystem::path& path,int day,bool truncate=false) {
    std::ofstream out(path,truncate?std::ios::trunc:std::ios::app);
    if(!out)throw std::runtime_error("Cannot write bot adaptation metrics");
    if(truncate)out<<"day,country,population,food,goods,budget,power,idle_power,goods_power,goods_planned,goods_actual,goods_need,goods_stock,technologies,military_technologies,models,model_power,model_output,offers,imports,exports\n";
    out<<std::setprecision(12);
    for(int owner=0;owner<int(world.profiles.size());++owner) {
        const auto& p=world.production[owner];double goodsPower=0,goodsPlan=0,actual=0,modelPower=0,modelOutput=0,imports=0,exports=0;
        int military=0,offers=0;
        for(const auto& line:p.lines)if(line.recipe=="consumer_goods"){goodsPower+=line.availablePower;goodsPlan+=hoi5::value(line.outputs,"consumer_goods");}
        for(const auto& line:world.productionReports[owner])actual+=hoi5::value(line.actualOutputs,"consumer_goods")*120.;
        for(const auto& line:world.vehicleCountries[owner].lines){modelPower+=line.power;modelOutput+=line.actual*120.;}
        for(const auto& id:world.research[owner].completed)if(const auto* t=hoi5::researchTechnology(id);t && t->group==hoi5::ResearchGroup::military)++military;
        for(const auto& [key,offer]:world.vehicleOffers)if(key.first==owner && offer.quantity>0)++offers;
        for(const auto& order:world.market.contracts)if(order.country==owner)(order.buy?imports:exports)+=order.amount;
        out<<day<<','<<owner<<','<<world.profiles[owner].population<<','<<world.diplomacy.countries[owner].food<<','<<world.diplomacy.countries[owner].goods<<','<<world.profiles[owner].budget
            <<','<<p.totalPower<<','<<p.unusedPower<<','<<goodsPower<<','<<goodsPlan<<','<<actual<<','<<hoi5::value(p.passive[hoi5::upkeep].inputs,"consumer_goods")<<','<<hoi5::value(world.stockpiles[owner],"consumer_goods")
            <<','<<world.research[owner].completed.size()<<','<<military<<','<<world.vehicleCountries[owner].owned.size()<<','<<modelPower<<','<<modelOutput<<','<<offers<<','<<imports<<','<<exports<<'\n';
    }
}
inline int checkBotAdaptation() {
    const auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    auto world=generateWorld(20,3,918273,1);world.startBots(918273);
    auto& bot=world.supplyBots.front();const int owner=bot.owner;
    world.research[owner].completeTechnologyCatalog();world.profiles[owner].budget=1e9;
    world.tiles[world.capitals[owner]].buildings[hoi5::industry].area=.5;
    world.profiles[owner].population=1e6;world.stockpiles[owner].clear();world.vehicleCountries[owner].lines.clear();
    bot.tasks.emplace_back(hoi5::BotTask::Kind::buy,0,-1,"consumer_goods",1e6);
    world.replanBotProduction(bot);
    const auto& p=world.production[owner];
    const double researched=hoi5::productionPower(world.tiles,owner,world.profiles[owner].industryEfficiency)*world.researchIndustryMultiplier(owner);
    require(p.totalPower>hoi5::productionPower(world.tiles,owner,world.profiles[owner].industryEfficiency),"Research power fixture missing");
    require(p.unusedPower<researched*.02,"AI left researched capacity idle during civilian shortage");
    require(std::ranges::any_of(p.lines,[](const auto& line){return line.recipe=="consumer_goods" && line.availablePower>0;}),"No household goods allocation");
    hoi5::Production passive;passive[hoi5::upkeep].inputs["consumer_goods"]=1000;
    const auto buffered=hoi5::demandProductionPlan(1000,passive,{},{});
    double made=0;for(auto a:buffered)if(a.recipe=="consumer_goods")made+=a.power*34.;
    require(made>1200,"Household buffer was omitted from production demand");
    for(const auto& [key,price]:hoi5::TRADE_BASE_PRICES)world.stockpiles[owner][key]=1e6;
    world.diplomacy.countries[owner].food=world.diplomacy.countries[owner].goods=1.;
    hoi5::AirWing wing;wing.owner=owner;wing.type=0;wing.count=8;world.air.wings.push_back(wing);
    Division armor;armor.owner=owner;armor.design=&hoi5::divisionTemplates[1];armor.combat=armor.design->combat;
    world.divisions.push_back(armor);
    world.stockpiles[owner]["light_fighter"]=0;world.air.reserves[owner][0]=0;
    world.planBotVehicleModels(owner);
    require(std::ranges::any_of(world.vehicleCountries[owner].lines,[&](const auto& l){return l.power>0 && hoi5::isAircraftModel(world.vehicleModels.find(l.model)->design.kind);}),"AI failed to design and schedule aircraft");
    double assigned=0;for(const auto& l:world.vehicleCountries[owner].lines)assigned+=l.power;
    world.diplomacy.countries[owner].goods=.06;world.planBotVehicleModels(owner);
    double reduced=0;for(const auto& l:world.vehicleCountries[owner].lines)reduced+=l.power;
    require(reduced<assigned,"Military model power did not yield to household shortage");
    for(int repeat=0;repeat<2;++repeat) {
        world.stockpiles[owner]["electronics"]=0;world.planBotVehicleModels(owner);
        world.stockpiles[owner]["electronics"]=1e6;world.planBotVehicleModels(owner);
    }
    const auto modelCount=world.vehicleModels.recipes.size();
    for(int repeat=0;repeat<5;++repeat) {
        world.stockpiles[owner]["electronics"]=0;world.planBotVehicleModels(owner);
        world.stockpiles[owner]["electronics"]=1e6;world.planBotVehicleModels(owner);
    }
    require(world.vehicleModels.recipes.size()==modelCount,"Stock fluctuations created duplicate blueprints");
    world.research[owner]={};world.ensureResearch();
    world.research[owner].completed={"electronics1","materials1","chemistry1","engines1","chassis1","armor1","gun1","aviation1","bombs1"};
    const auto targets=world.botResearchTargets(owner);
    require(std::ranges::any_of(targets,[](const auto& t){return t.first=="airframe3";}),"Aircraft modernization targets missing");
    {
        auto resources=generateWorld(20,3,918273,1);resources.startBots(918273);
        auto& resourceBot=resources.supplyBots.front();const int country=resourceBot.owner,home=resources.capitals[country];
        for(auto& tile:resources.tiles){tile.owner=-1;tile.water=false;tile.natural.water=0;tile.deposits.clear();for(auto& b:tile.buildings){b.area=0;b.health=1;}}
        resources.tiles[home].owner=country;resources.tiles[home].buildings[hoi5::farms].area=1.;resources.profiles[country].population=10000;
        resources.botGeography.build(resources.size,[&](int t){return resources.airDefenseWater(t);},[&](int t,auto visit){resources.forFrontNeighbor(t,visit);});
        const int deposit=resources.botGeography.adjacent(home).front();resources.tiles[deposit].deposits={{"rare_earth_metals",.1,1500000.}};
        resources.research[country].slots[0].technology="electronics3";
        for(auto [key,price]:hoi5::TRADE_BASE_PRICES)resources.stockpiles[country][key]=1e9;
        resources.stockpiles[country]["rare_earth_metals"]=0;resources.market.externalSupply.clear();resources.market.contracts.clear();
        resources.diplomacy.countries[country].externalAccess=true;resources.production[country]={};
        resources.planBotSovereignty(resourceBot);
        require(resourceBot.sovereignDeposit==deposit && resourceBot.sovereignClaim==deposit && hoi5::value(resourceBot.sovereignNeeds,"rare_earth_metals")>0,
            "Future electronics did not create a neutral rare-earth objective with nominally open trade");
        resources.tiles[deposit].owner=0;resources.planBotSovereignty(resourceBot);
        require(resourceBot.sovereignEnemy==0,"Unobtainable future materials did not create a foreign resource objective");
        resources.recordBotWarMotive(country,0,true,1,deposit);
        auto reasons=resources.botWarReasonLines(country);
        require(std::ranges::any_of(reasons,[](const auto& text){return text.find("Редкоземы")!=std::string::npos;}),"F5 omitted the resource motive");
        resources.recordBotWarMotive(country,0,false,2,2);
        reasons=resources.botWarReasonLines(country);
        require(std::ranges::any_of(reasons,[](const auto& text){return text.find("призыв союзника")!=std::string::npos;}),"F5 omitted allied war entry");
        resources.research[country].completeTechnologyCatalog();resources.research[country].slots={};
        auto& plan=resources.strategyCampaign.brains[country].plan;plan.id=1;plan.kind=hoi5::StrategicKind::rearmament;plan.phase=hoi5::StrategicPhase::preparing;
        hoi5::VehicleDesign modern;modern.chassis=3;modern.armor=3;modern.engine=3;modern.gun=3;modern.roof=2;
        const int blueprint=resources.createVehicleModel(country,"Resource objective test",modern);
        resources.vehicleCountries[country].lines={{blueprint,1.}};
        Division tank;tank.owner=country;tank.design=&hoi5::divisionTemplates[1];tank.combat=tank.design->combat;
        resources.divisions.push_back(tank);
        require(resources.botModernEquipmentNeed(country,"tank",blueprint)>0,"Rearmament ignored legacy equipment");
        resources.tiles[deposit].deposits={{"nickel",.1,1500000.}};resources.stockpiles[country]["nickel"]=0.;
        resources.stockpiles[country]["rare_earth_metals"]=1e9;
        resources.planBotSovereignty(resourceBot);
        require(hoi5::value(resourceBot.sovereignNeeds,"nickel")>0 && resourceBot.sovereignEnemy==0,"Army rearmament failed to target nickel");
        resources.tiles[deposit].deposits={{"graphite",.1,1500000.}};resources.stockpiles[country]["graphite"]=0.;resources.stockpiles[country]["nickel"]=1e9;
        resources.planBotSovereignty(resourceBot);
        require(hoi5::value(resourceBot.sovereignNeeds,"graphite")>0 && resourceBot.sovereignEnemy==0,"Composite armor chain failed to target graphite");
        resources.market.externalSupply["nickel"]=1e9;
        require(!resources.botMaterialSupplyAvailable(country,"nickel",1e8),"Unaffordable offers were treated as assured supply");
    }
    {
        auto grouped=generateWorld(20,3,918273,3);grouped.startBots(918273);
        const int buyer=grouped.supplyBots.front().owner;
        grouped.profiles[buyer].budget=1e9;
        grouped.market.contracts.clear();grouped.supplyBots.front().importTargets.clear();
        std::vector<hoi5::BotTask> purchases;
        for(auto key:{"food","consumer_goods","chemicals","steel","food"})
            purchases.emplace_back(hoi5::BotTask::Kind::buy,0,-1,key,500.);
        purchases.back().constructionPurchase=true;
        for(bool offset:{false,true}) {
            auto sequential=grouped,batch=grouped;
            if(offset){sequential.market.contracts.push_back({buyer,"food",false,100.});batch.market.contracts=sequential.market.contracts;}
            for(const auto& task:purchases)sequential.applyBotTrade(sequential.supplyBots.front(),task);
            std::vector<hoi5::BotTask*> tasks;for(auto& task:purchases)tasks.push_back(&task);
            batch.applyBotPurchases(batch.supplyBots.front(),tasks);
            for(auto [key,price]:hoi5::TRADE_BASE_PRICES)for(bool buy:{false,true})
                require(std::abs(sequential.market.contractAmount(buyer,key,buy)-batch.market.contractAmount(buyer,key,buy))<1e-6,"Batched purchases changed final market orders");
            require(sequential.supplyBots.front().importTargets==batch.supplyBots.front().importTargets,"Batched purchases changed resource targets");
        }
        for(const auto& recipe:hoi5::recipes)require(hoi5::productionRecipe(recipe.id)==&recipe,"Recipe index changed identity");
        for(const auto& technology:hoi5::researchCatalog())require(hoi5::researchTechnology(technology.id)==&technology,"Technology index changed identity");
    }
    {
        auto emergency=generateWorld(20,3,918273,3);emergency.startBots(918273);emergency.ensureStrategicBrains();
        auto& bot=emergency.supplyBots.front();auto& brain=emergency.strategyCampaign.brains[bot.owner];
        emergency.botHours=1000;brain.nextReview=0;brain.nextPlanId=10;
        brain.plan.id=9;brain.plan.kind=hoi5::StrategicKind::protector;brain.plan.phase=hoi5::StrategicPhase::executing;
        brain.plan.target=2;brain.plan.created=0;brain.plan.deadline=5000;brain.plan.score=30;
        emergency.diplomacy.relation(bot.owner,0).war=true;emergency.diplomacy.countries[bot.owner].support=.2;
        emergency.updateStrategicBrain(bot);
        require(brain.plan.id!=9 && brain.plan.active() && brain.plan.created==emergency.botHours,"Wartime crisis left the AI without a replacement plan for 30 days");
        bot.dependencies[{2,"consumer_goods"}]={1000.,30.,emergency.botHours};
        brain.nextReview=0;bool bounded=false;
        emergency.strategicDecisionObserver=[&](int owner,const auto& candidates) {
            if(owner!=bot.owner)return;
            for(const auto& candidate:candidates)if(candidate.kind==hoi5::StrategicKind::supplyInsurance) {
                bounded=true;require(candidate.baseScore<=95.,"Reserve purchases inflated dependency utility above a full dependency");
            }
        };
        emergency.updateStrategicBrain(bot);
        require(bounded,"Dependency score regression fixture did not exercise supplier strategy");
    }
    std::cout<<"Researched capacity, civilian reserves, aircraft designs, blueprint reuse, future resource objectives and war motives passed\n";return 0;
}
