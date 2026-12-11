#define HOI5_SIMULATION_DRIVER
#include "../main.cpp"
int main() try {
    const auto require=[](bool condition,const char* why){if(!condition)throw std::runtime_error(why);};
    {
        World world;world.size=5;world.tiles.resize(25);world.profiles.resize(2);world.capitals={4,1};
        world.diplomacy.countries.resize(2);world.diplomacy.relation(0,1).war=true;world.lobbyDifficulty.fill(3);
        for(auto& tile:world.tiles)tile.water=true;
        for(int tile:{1,6,2,3,4}){world.tiles[tile].water=false;world.tiles[tile].supply=1.;world.tiles[tile].owner=tile==1 || tile==6?1:0;}
        for(int tile:{1,1,6,6,2}) {
            Division unit;unit.owner=world.tiles[tile].owner;unit.q=tile%5;unit.r=tile/5;
            unit.organization=unit.maxOrganization=100.;unit.lastSupplyRatio=1.;unit.manpower=10000;
            unit.combat=unit.design->combat;unit.combat.softAttack=25.;unit.combat.frontAttack=unit.combat.topAttack=0.;unit.combat.defense=30.;unit.combat.width=20.;unit.combat.vehicles=0.;
            world.divisions.push_back(unit);
        }
        world.startBots(7);auto& bot=world.supplyBots.front();std::vector<World::BotMovement> orders;
        world.planBotAttacks(bot,{},orders);require(orders.size()==2,"Impossible failed to concentrate on a favourable plain assault");
        const double open=world.botAssaultPower(world.divisions[0],2);
        world.tiles[2].natural.elevation=world.tiles[2].natural.ridge=world.tiles[2].natural.trees=world.tiles[2].natural.rock=world.tiles[2].natural.snow=1.;
        world.tiles[2].buildings[hoi5::fortification].area=1.;world.tiles[2].buildings[hoi5::city].area=1.;
        orders.clear();world.planBotAttacks(bot,{},orders);
        require(world.botAssaultPower(world.divisions[0],2)<open*.5 && orders.empty(),"Impossible charged a fortified mountain using raw troop power");
        std::cout<<"Impossible concentrates a favourable assault and rejects the same troops against fortified mountains\n";
    }
    {
        auto world=generateWorld(20,3,918273,3);world.startBots(918273);
        const int owner=world.supplyBots.front().owner,home=world.capitals[owner];
        world.divisions.clear();
        Division guard;guard.owner=owner;guard.q=home%world.size;guard.r=home/world.size;
        guard.design=&hoi5::divisionTemplates[0];guard.combat=guard.design->combat;guard.manpower=guard.design->manpower;
        world.divisions.push_back(guard);
        for(auto& tile:world.tiles)if(tile.owner==owner)tile.supply=1.;
        world.refreshLivingConditions();const double supplied=world.diplomacy.countries[owner].supply;
        const double headroom=world.botRecruitmentHeadroom(world.supplyBots.front());
        for(auto& tile:world.tiles)if(tile.owner==owner)tile.supply=0.;world.tiles[home].supply=1.;
        world.refreshLivingConditions();
        require(supplied>.99 && world.diplomacy.countries[owner].supply>.99,"Empty unsupplied territory penalized a supplied army");
        require(std::abs(headroom-world.botRecruitmentHeadroom(world.supplyBots.front()))<1e-6,"Empty hinterland stopped recruitment");
        world.tiles[home].supply=0.;world.refreshLivingConditions();
        require(world.diplomacy.countries[owner].supply<.01,"Real troop supply failure was ignored");
        std::cout<<"Army delivery and recruitment are independent of unoccupied supply coverage\n";
    }
    auto makeWorld=[] {
        auto world=generateWorld(20,3,918273,3);world.startBots(918273);
        const int owner=world.supplyBots.front().owner,home=world.capitals[owner];
        world.divisions.clear();
        for(auto& tile:world.tiles) {
            tile.owner=-1;tile.water=false;tile.natural.water=0;tile.deposits.clear();tile.population=0;
            for(auto& building:tile.buildings){building.area=0;building.health=1;}
            tile.supply=1.;
        }
        for(auto& queue:world.construction.queues)queue.clear();
        world.tiles[home].owner=owner;world.tiles[home].population=10000;
        world.tiles[home].buildings[hoi5::industry].area=1.;
        world.tiles[home].buildings[hoi5::farms].area=.2;
        world.profiles[owner].population=10000;world.profiles[owner].budget=1e9;
        world.diplomacy.countries[owner].food=world.diplomacy.countries[owner].goods=1.;
        world.market.externalSupply.clear();world.market.contracts.clear();
        for(auto [key,price]:hoi5::TRADE_BASE_PRICES)world.stockpiles[owner][key]=1e6;
        world.stockpiles[owner]["rare_earth_metals"]=0;
        world.research[owner].slots[0].technology="electronics3";
        world.botGeography.build(world.size,[&](int t){return world.airDefenseWater(t);},[&](int t,auto visit){world.forFrontNeighbor(t,visit);});
        return world;
    };
    {
        auto world=makeWorld();auto& bot=world.supplyBots.front();const int owner=bot.owner,home=world.capitals[owner];
        world.tiles[home].population=1e8;world.profiles[owner].population=1e8;
        world.tiles[home].buildings[hoi5::farms].area=0.;world.tiles[home].natural.grass=0.;
        world.refreshDemographicTotals();world.rebuildEconomy();world.profiles[owner].budget=1e6;
        world.stockpiles[owner]["food"]=0.;bot.nextEconomy=0.;bot.tasks.clear();world.scheduleBotEconomy(bot);
        require(hoi5::value(bot.importTargets,"food")>0.,"Austerity cancelled emergency food instead of capping it by the affordable budget");
        std::cout<<"Poor hungry country retains an emergency food purchase while developing domestic output\n";
    }
    for(bool existing:{false,true}) {
        auto world=makeWorld();auto& bot=world.supplyBots.front();
        const int owner=bot.owner,home=world.capitals[owner],deposit=world.botGeography.adjacent(home).front();
        world.tiles[deposit].deposits={{"rare_earth_metals",.1,1500000.}};
        if(existing) {world.tiles[deposit].buildings[hoi5::mine].area=.001;world.tiles[deposit].buildings[hoi5::mine].health=.4;}
        world.production[owner]={};
        world.planBotSovereignty(bot);
        require(bot.sovereignClaim==deposit,"Missing resource capture objective");
        Division unit;unit.owner=owner;unit.q=home%world.size;unit.r=home/world.size;
        unit.design=&hoi5::divisionTemplates[0];unit.combat=unit.design->combat;unit.supplies=unit.design->capacity;
        unit.manpower=unit.design->manpower;unit.speed=unit.design->speed;unit.organization=unit.maxOrganization=unit.design->organization;
        world.divisions.push_back(unit);
        require(world.orderMove(world.divisions.back(),deposit),"Could not order real deposit capture");
        for(int hour=0;hour<720 && world.tiles[deposit].owner!=owner;++hour)world.updateDivisions(1);
        require(world.tiles[deposit].owner==owner,"Resource objective was not captured");
        bot.regions=world.botGeography.profiles(world.tiles,owner,home,[&](int t){return world.airDefenseWater(t);});
        // Captured damage is repaired through the ordinary construction queue.
        for(int step=0;step<720 && !world.construction.queues[owner].empty();++step)
            world.construction.advance(world.tiles,world.profiles,world.stockpiles,6,[](int,int,auto,bool){},[](int){return false;});
        require(world.tiles[deposit].buildings[hoi5::mine].health>.99,"Captured extraction damage was not repaired");
        const double before=world.tiles[deposit].buildings[hoi5::mine].area;
        const auto build=world.planBotSovereignty(bot);
        require(build && build->tile==deposit && build->exactSite && hoi5::constructionSpecs[build->buildingSpec].building==hoi5::mine,
            "Captured resource objective did not become an exact mine construction/upgrade");
        auto task=*build;require(world.applyBotConstruction(bot,task),"Could not enqueue post-capture mine development");
        require(std::ranges::any_of(world.construction.queues[owner],[&](const auto& p){return p.tile==deposit && p.target>before;}),"Mine queue does not increase extraction area");
        const double cash=world.profiles[owner].budget;
        for(int step=0;step<1440 && world.tiles[deposit].buildings[hoi5::mine].area<task.targetCoverage-1e-8;++step)
            world.construction.advance(world.tiles,world.profiles,world.stockpiles,6,[](int,int,auto,bool){},[](int){return false;});
        require(world.tiles[deposit].buildings[hoi5::mine].area>before+1e-6,"Post-capture mine construction made no progress");
        require(world.profiles[owner].budget<cash,"Resource development did not pay its construction cost");
        const hoi5::ProductionPlan empty;
        const auto production=world.buildResearchProduction(world.tiles,world.size,owner,world.profiles[owner].population,{},&empty,world.profiles[owner].industryEfficiency);
        require(hoi5::value(production.passive[hoi5::raw].outputs,"rare_earth_metals")>0.,"Completed extraction produces no required resource");
        std::cout<<(existing?"Captured unfinished mine repaired and expanded":"Captured empty deposit developed")<<": area "<<before<<" -> "<<world.tiles[deposit].buildings[hoi5::mine].area<<'\n';
    }
    {
        auto world=makeWorld();auto& bot=world.supplyBots.front();const int owner=bot.owner,home=world.capitals[owner];
        const int deposit=world.botGeography.adjacent(home).front();world.tiles[deposit].deposits={{"rare_earth_metals",.1,1500000.}};
        bot.regions=world.botGeography.profiles(world.tiles,owner,home,[&](int t){return world.airDefenseWater(t);});
        world.ensureStrategicBrains();world.strategyCampaign.brains[owner].nextRegionReview=72;
        Division unit;unit.owner=owner;unit.q=home%world.size;unit.r=home/world.size;
        unit.design=&hoi5::divisionTemplates[0];unit.combat=unit.design->combat;unit.supplies=unit.design->capacity;
        unit.manpower=unit.design->manpower;unit.speed=unit.design->speed;unit.organization=unit.maxOrganization=unit.design->organization;
        world.divisions.push_back(unit);world.planBotSovereignty(bot);
        require(world.orderMove(world.divisions.back(),deposit),"Autonomous capture order rejected");
        for(int hour=0;hour<720 && world.tiles[deposit].owner!=owner;++hour)world.updateDivisions(1);
        require(world.tiles[deposit].owner==owner,"Autonomous capture failed");
        world.rebuildEconomy();bot.nextDaily=bot.nextEconomy=0;
        int elapsed=0,started=-1;
        // No direct planner calls or construction queue injection after capture.
        for(;elapsed<120*24 && world.tiles[deposit].buildings[hoi5::mine].area<.05-1e-8;elapsed+=6) {
            world.advance(6);
            if(started<0 && world.tiles[deposit].buildings[hoi5::mine].area>0.)started=elapsed+6;
        }
        require(world.tiles[deposit].buildings[hoi5::mine].area>=.05-1e-8,"Normal AI updates never completed development of the captured deposit");
        std::cout<<"Autonomous post-capture AI: construction started after "<<started<<" hours; first extraction level completed after "<<elapsed<<" hours\n";
    }
    {
        auto world=makeWorld();auto& bot=world.supplyBots.front();const int owner=bot.owner,home=world.capitals[owner];
        world.research[owner].slots={};world.market.externalSupply["rare_earth_metals"]=1e6;
        world.stockpiles[owner]["rare_earth_metals"]=1e6;world.rebuildEconomy();
        for(auto [key,price]:hoi5::TRADE_BASE_PRICES)world.stockpiles[owner][key]=1e6;
        bot.tasks.clear();bot.regions=world.botGeography.profiles(world.tiles,owner,home,[&](int t){return world.airDefenseWater(t);});
        bot.nextEconomy=0;world.scheduleBotEconomy(bot);
        const auto planned=std::ranges::find_if(bot.tasks,[](const auto& task){return task.kind==hoi5::BotTask::Kind::build && task.active();});
        require(planned!=bot.tasks.end(),"Rich peaceful bot did not schedule background development");
        auto task=*planned;const auto kind=hoi5::constructionSpecs[task.buildingSpec].building;
        require(world.applyBotConstruction(bot,task),"Background development could not enter construction");
        require(!world.construction.queues[owner].empty(),"Background development has no actual project");
        const auto project=world.construction.queues[owner].back();const double before=world.tiles[project.tile].buildings[kind].area;
        for(int step=0;step<1440 && world.tiles[project.tile].buildings[kind].area<project.target-1e-8;++step)
            world.construction.advance(world.tiles,world.profiles,world.stockpiles,6,[](int,int,auto,bool){},[](int){return false;});
        require(world.tiles[project.tile].buildings[kind].area>before+1e-6,"Background development never built/expanded the selected building");
        std::cout<<"Background peaceful development completed: building "<<kind<<" area "<<before<<" -> "<<world.tiles[project.tile].buildings[kind].area<<'\n';
    }
    {
        auto world=makeWorld();auto& bot=world.supplyBots.front();const int owner=bot.owner,home=world.capitals[owner];
        const int enemy=0,front=world.botGeography.adjacent(home).front();world.tiles[front].owner=enemy;
        world.capitals[enemy]=front;
        bot.regions=world.botGeography.profiles(world.tiles,owner,home,[&](int t){return world.airDefenseWater(t);});
        bot.course={hoi5::BotCourse::development,-1};
        Division guard;guard.owner=owner;guard.q=home%world.size;guard.r=home/world.size;
        guard.design=&hoi5::divisionTemplates[0];guard.combat=guard.design->combat;
        world.divisions.push_back(guard);
        world.diplomacy.goals[{enemy,owner}]=world.diplomacy.day+30;
        require(world.botPreparationTarget(owner)<0 && world.botMobilizationTarget(owner)==enemy,"Incoming justification did not start defensive mobilization");
        bot.nextDaily=bot.nextDefensePlan=bot.nextRecruitment=bot.nextMicro=10000;
        world.recordStrategicAction(enemy,owner,hoi5::ForeignAction::justify,0.);
        require(bot.urgent && bot.nextDaily<=world.botHours && bot.nextDefensePlan<=world.botHours && bot.nextRecruitment<=world.botHours && bot.nextMicro<=world.botHours,
            "Incoming war goal left mobilization timers asleep");
        world.stockpiles[owner].clear();world.market.contracts={{owner,"field_supplies",false,100.}};bot.tasks.clear();
        world.scheduleBotMobilizationStock(bot);
        require(std::ranges::any_of(bot.tasks,[](const auto& task){return task.kind==hoi5::BotTask::Kind::buy;}),"Incoming threat did not create reserve purchase tasks");
        require(world.market.contractAmount(owner,"field_supplies",false)==0.,"Mobilization continued exporting its emergency supplies");
        const auto reasons=world.botWarReasonLines(owner);
        require(std::ranges::any_of(reasons,[](const auto& line){return line.find("Подготовка обороны")!=std::string::npos;}),"F5 omitted defensive mobilization reason");
        require(!world.diplomacy.hostile(owner,enemy) && !world.diplomacy.goals.contains({owner,enemy}),"Defensive mobilization automatically started an offensive war goal");
        world.diplomacy.goals.clear();require(world.botMobilizationTarget(owner)<0,"Expired threat left phantom mobilization");
        world.diplomacy.goals[{owner,enemy}]=world.diplomacy.day+30;
        require(world.botMobilizationTarget(owner)==enemy,"Own offensive preparation regressed");
        std::cout<<"Incoming and own justifications mobilize independently; reserves, timers and F5 verified\n";
    }
    {
        auto world=makeWorld();auto& bot=world.supplyBots.front();const int owner=bot.owner,home=world.size*10+10;
        for(auto& tile:world.tiles)tile.owner=-1;
        for(int tile:{home-1,home,home+1})world.tiles[tile].owner=owner;
        world.tiles[home-2].owner=0;world.tiles[home+2].owner=2;
        world.capitals[owner]=home;world.capitals[0]=home-2;world.capitals[2]=home+2;
        world.diplomacy.goals[{0,owner}]=world.diplomacy.goals[{2,owner}]=30;
        bot.regions=world.botGeography.profiles(world.tiles,owner,home,[&](int t){return world.airDefenseWater(t);});
        for(int i=0;i<2;++i){Division guard;guard.owner=owner;guard.q=home%world.size;guard.r=home/world.size;guard.design=&hoi5::divisionTemplates[0];guard.combat=guard.design->combat;world.divisions.push_back(guard);}
        world.assignBotFront(bot,false);
        require(bot.frontQuotas.contains(home-1) && bot.frontQuotas.contains(home+1),"Defensive mobilization ignored a second incoming war goal");
        std::cout<<"Two incoming justifications retain both defensive fronts\n";
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
