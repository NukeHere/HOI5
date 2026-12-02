#pragma once
inline int checkStrategicStrikes(const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);};
    const auto scenario=[] {
        auto world=generateWorld(20,2,918273,1);world.air.wings.clear();world.air.defense.clear();world.divisions.clear();
        for(int i=200;i<220;++i){world.tiles[i].water=0;world.tiles[i].supply=1.;world.tiles[i].owner=i<209?0:1;}
        world.diplomacy.relation(0,1).war=true;world.tiles[209].buildings[hoi5::city].area=1.;
        world.tiles[209].population=1000000.;world.tiles[209].buildings[hoi5::city].health=1.;
        world.stockpiles[0]["missile_launcher"]=2;world.stockpiles[0]["tactical_cruise_missile"]=40;
        world.stockpiles[0]["nuclear_warhead"]=4;world.stockpiles[0]["refined_fuel"]=100000.;
        world.refreshDemographicTotals();world.combatRandom.seed(7);return world;
    };
    const auto order=[](int source){hoi5::StrategicOrder p;p.source=source;p.origin=205;p.targets={209};p.count=4;p.categories=1u<<3;return p;};
    {
        auto world=scenario();
        world.tiles[209].buildings[hoi5::industry].area=1.;
        world.tiles[209].buildings[hoi5::industry].health=1.;
        check(world.deployMissileBattery(0,205).empty(),"bot test launcher deployment");
        hoi5::BotSupplyState bot{0,0};
        world.diplomacy.relation(0,1).war=false;
        world.planBotStrategicStrike(bot);
        check(world.strategic.strikes.empty(),"bot never launches at peaceful country");
        world.diplomacy.relation(0,1).war=true;
        world.planBotStrategicStrike(bot);
        check(world.strategic.strikes.size()==1,"bot creates real ground missile operation");
        check(!world.strategic.strikes.front().order.nuclear,"ordinary operation does not escalate to nuclear");
        check(hoi5::value(world.stockpiles[0],"tactical_cruise_missile")==39,"bot pays for its missile");
        world.planBotStrategicStrike(bot);
        check(world.strategic.strikes.size()==1,"bot cannot duplicate active operation");
    }
    {
        for(int origin:{205,225}) {
            int neighbours=0;
            for(int tile=0;tile<400;++tile)if(tile!=origin && hoi5::airHexDistance(origin,tile,20)==1) {
                ++neighbours;const auto delta=center(tile%20,tile/20)-center(origin%20,origin/20);
                check(std::abs(std::hypot(delta.x,delta.y)-spacing)<.01,"hex range matches actual map neighbours on both row parities");
            }
            check(neighbours==6,"hex radius one contains six neighbours");
        }
        int previous=205;
        for(int i=0;i<=100;++i){const int tile=hoi5::airTileBetween(205,349,20,i/100.);check(hoi5::airHexDistance(previous,tile,20)<=1,"missile route cannot skip hex neighbours");previous=tile;}
        check(previous==349,"missile route ends at target");
        auto world=scenario();world.deployMissileBattery(0,205);auto plan=order(1);plan.count=1;plan.categories=1;
        world.tiles[209].owner=-1;world.tiles[209].buildings={};world.tiles[209].population=0;
        check(world.createStrategicStrike(plan).empty(),"unowned empty target can be selected and launched upon");
        for(int i=0;i<15;++i)world.advanceStrategicStrikes(6);
        check(world.strategic.strikes.front().arrived==1,"empty neutral target still receives missile");
        world.tiles[209].owner=1;check(world.strategicOrderError(plan).empty(),"empty enemy hex is a valid target");
        world.diplomacy.relation(0,1).war=false;check(!world.strategicOrderError(plan).empty(),"peaceful foreign country is protected");
        world.tiles[206].owner=-1;plan.origin=206;
        check(world.strategicLaunchError(plan,206).empty(),"launcher can reach supplied neutral launch hex");
        world.tiles[206].supply=.1;check(!world.strategicLaunchError(plan,206).empty(),"insufficiently supplied launch hex rejected");
        world.tiles[209].owner=-1;world.tiles[209].buildings[hoi5::city].area=1;world.tiles[209].buildings[hoi5::city].health=1;
        plan.origin=205;plan.categories=1u<<3;plan.count=4;
        check(world.createStrategicStrike(plan).empty(),"neutral infrastructure strike can launch");
        for(int i=0;i<15;++i)world.advanceStrategicStrikes(6);
        check(world.strategic.strikes.back().buildingDamage>0,"neutral infrastructure receives actual damage");
    }
    {
        auto world=scenario();world.startBots(918273);world.ensureStrategicBrains();
        world.tiles[209].buildings[hoi5::industry].area=1.;world.tiles[209].buildings[hoi5::industry].health=1.;
        for(int tile:world.botGeography.adjacent(209))world.tiles[tile].owner=1;
        check(world.deployMissileBattery(0,205).empty(),"nuclear bot launcher deployment");
        auto& brain=world.strategyCampaign.brains[0];brain.plan.id=1;brain.plan.kind=hoi5::StrategicKind::escalation;
        brain.plan.phase=hoi5::StrategicPhase::executing;
        hoi5::StrategicStrike incoming;incoming.order.owner=1;incoming.order.nuclear=true;incoming.arrived=1;
        incoming.affectedTargets={205};incoming.phase=hoi5::StrikePhase::finished;
        world.strategic.strikes.push_back(incoming);
        hoi5::BotSupplyState bot{0,0};world.planBotStrategicStrike(bot);
        check(world.strategic.strikes.size()==2 && world.strategic.strikes.back().order.nuclear,"prepared retaliation must use real nuclear order");
        check(hoi5::value(world.stockpiles[0],"nuclear_warhead")==3,"retaliation consumes nuclear stock once");
    }
    {
        auto world=scenario();check(world.deployMissileBattery(0,204).empty(),"launcher deployment");auto plan=order(1);
        check(world.createStrategicStrike(plan).empty(),"create ground strike");
        check(hoi5::value(world.stockpiles[0],"tactical_cruise_missile")==36,"reserve missiles once");
        check(!world.createStrategicStrike(plan).empty(),"busy launcher cannot accept another strike");
        for(int i=0;i<15;++i)world.advanceStrategicStrikes(6);
        const auto& strike=world.strategic.strikes.front();
        check(!strike.active() && strike.launched==4 && strike.arrived==4,"ground preparation movement and missile flight");
        check(strike.result==hoi5::StrikeResult::success && strike.buildingDamage>0,"success requires real target damage");
        check(world.missileBattery(1)->tile==205,"launcher actually moves to selected hex");
    }
    {
        auto world=scenario();world.deployMissileBattery(0,204);auto plan=order(1);world.createStrategicStrike(plan);
        check(world.cancelStrategicStrike(0,1),"cancel preparation");
        check(hoi5::value(world.stockpiles[0],"tactical_cruise_missile")==40,"safe cancellation returns missiles");
        check(!world.cancelStrategicStrike(1,1),"foreign operation cannot be cancelled");
        world.createStrategicStrike(plan);world.missileBattery(1)->health=0.;world.advanceStrategicStrikes(6);
        check(world.strategic.strikes.back().result==hoi5::StrikeResult::failed,"destroyed launcher fails strike");
        check(world.strategic.strikes.back().carrierLosses==1,"failed report counts destroyed launcher");
        check(hoi5::value(world.stockpiles[0],"tactical_cruise_missile")==36,"loaded missiles lost with launcher");
    }
    {
        auto world=scenario();world.deployMissileBattery(0,204);world.createStrategicStrike(order(1));
        world.diplomacy.relation(0,1).war=false;world.advanceStrategicStrikes(6);
        check(world.strategic.strikes.front().launched==0,"peace blocks queued launch");
        check(hoi5::value(world.stockpiles[0],"tactical_cruise_missile")==40,"peace during preparation returns ammo");
    }
    {
        auto world=scenario();world.deployMissileBattery(0,204);auto plan=order(1);plan.nuclear=true;plan.count=1;
        check(world.createStrategicStrike(plan).empty(),"nuclear strike creation");
        check(hoi5::value(world.stockpiles[0],"nuclear_warhead")==3,"warhead is separate inventory");
        const double before=world.tiles[209].population;for(int i=0;i<15;++i)world.advanceStrategicStrikes(6);
        check(world.tiles[209].population<before && world.strategic.strikes.front().civilianLosses>0,"nuclear damage recorded");
        check(std::abs(world.demographics[209].total()-world.tiles[209].population)<1e-6,"nuclear losses match cohorts");
    }
    {
        auto world=scenario();world.deployMissileBattery(0,204);auto plan=order(1);plan.repeat=true;plan.interval=24;plan.maximumVolleys=2;
        world.createStrategicStrike(plan);
        for(int i=0;i<40;++i){world.tiles[209].buildings[hoi5::city].health=1.;world.advanceStrategicStrikes(6);}
        check(world.strategic.strikes.size()==2,"automation obeys salvo limit");
        check(hoi5::value(world.stockpiles[0],"tactical_cruise_missile")==32,"automation pays for each salvo");
    }
    {
        auto world=scenario();world.air.wings.push_back({0,204,5,4});auto plan=order(0);plan.platform=hoi5::StrikePlatform::air;
        check(world.createStrategicStrike(plan).empty(),"compatible air carrier");
        check(world.strategicWingBusy(0),"carrier reserved from routine sorties");
        for(int i=0;i<20;++i)world.advanceStrategicStrikes(6);
        check(world.strategic.strikes.front().launched==4 && world.strategic.strikes.front().arrived==4,"air approach and release");
    }
    {
        auto world=scenario();world.deployMissileBattery(0,204);world.createStrategicStrike(order(1));world.advanceStrategicStrikes(6);
        hoi5::SimulationClock clock;const auto path=directory/"strategic.h5save";hoi5::save::writeGame(path,world,clock,true);
        auto loaded=hoi5::save::readGame(path,clock);
        check(loaded.strategic.strikes.size()==1 && loaded.strategic.batteries.size()==1,"save strategic preparation");
        for(int i=0;i<15;++i){world.advanceStrategicStrikes(6);loaded.advanceStrategicStrikes(6);}
        check(world.strategic.strikes.front().arrived==loaded.strategic.strikes.front().arrived &&
            world.tiles[209].buildings[hoi5::city].health==loaded.tiles[209].buildings[hoi5::city].health,"loaded strike deterministic continuation");
    }
    for(int intercepted:{2,4}) {
        auto world=scenario();world.deployMissileBattery(0,204);world.createStrategicStrike(order(1));
        for(int i=0;i<10 && world.strategic.strikes.front().phase!=hoi5::StrikePhase::missiles;++i)world.advanceStrategicStrikes(6);
        auto& strike=world.strategic.strikes.front();check(strike.projectiles.size()==4,"interception fixture launches real projectiles");
        for(int i=0;i<intercepted;++i)strike.projectiles[i].inbound.push_back({1,1,1.,.1});
        for(int i=0;i<12;++i)world.advanceStrategicStrikes(6);
        check(strike.intercepted==intercepted && strike.arrived==4-intercepted,"per-missile interception accounting");
        check(strike.result==(intercepted==4?hoi5::StrikeResult::failed:hoi5::StrikeResult::partial),"failed and partial report distinguish actual effects");
    }
    {
        auto world=scenario();world.deployMissileBattery(0,204);auto plan=order(1);world.createStrategicStrike(plan);
        for(int i=0;i<10 && world.strategic.strikes.front().phase!=hoi5::StrikePhase::missiles;++i)world.advanceStrategicStrikes(6);
        const int cell=world.missileBattery(1)->tile;
        hoi5::AirSalvo counterstrike{1,209,cell,cell,64,&hoi5::munitions[6],0,0,0,true,-1,"missile_launcher"};
        bool changed=false;check(world.resolveAirImpact(counterstrike,changed) && world.missileBattery(1)->health==0.,"airstrike destroys physical missile battery");
        for(int i=0;i<12;++i)world.advanceStrategicStrikes(6);
        check(world.strategic.strikes.front().arrived==4,"destroyed source cannot recall already launched missiles");
    }
    {
        auto world=scenario();world.air.wings.push_back({0,204,5,4});auto plan=order(0);plan.platform=hoi5::StrikePlatform::air;
        world.createStrategicStrike(plan);world.advanceStrategicStrikes(18);
        world.aircraftInterceptors.push_back({0,4,{1,4,1.,.01},5,205});
        world.updateAir(1);world.advanceStrategicStrikes(1);
        for(int i=0;i<20;++i){world.updateAir(1);world.advanceStrategicStrikes(1);}
        const auto& strike=world.strategic.strikes.front();
        check(strike.carrierLosses>0 && strike.launched<4,"interception of aircraft reduces weapons released before launch");
    }
    std::cout<<"Strategic ground/air strikes, ammunition, nuclear damage, automation and save passed\n";return 0;
}
