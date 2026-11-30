#pragma once
inline int checkLargeResearchCampaign(unsigned seed,int days,const std::string& scenario,int size,int countries,const std::filesystem::path& output) {
    if(days<1 || days>3650 || size<20 || size>150 || countries<2 || countries>21 ||
       (scenario!="peace" && scenario!="scarcity" && scenario!="war"))return 2;
    std::filesystem::create_directories(output);
    std::ofstream csv(output/"countries.csv"),progress(output/"progress.csv");
    csv<<"day,country,land,budget,population,food_delivery,goods_delivery,completed,active,paused,models,model_stock,models_in_divisions,live_divisions,mean_front_armor,model_output_total,eligible_idle_days\n";
    progress<<"day,seconds,countries,models,completed,active,model_output,field_models,negative_budgets,mean_step_ms,max_step_ms,checkpoints\n";
    const auto begin=std::chrono::steady_clock::now();auto world=generateWorld(size,countries,seed,3);world.startBots(seed);world.ensureResearch();
    const auto starting=world.research[0].completed;
    std::vector<double> produced(countries);std::vector<int> idle(countries);
    double stepTime=0,maxStep=0;int steps=0,checkpoints=0,day=0;
    const auto require=[&](bool ok,const std::string& why){if(!ok)throw std::runtime_error("day "+std::to_string(day)+": "+why);};
    const auto close=[](double a,double b){return std::isfinite(a) && std::isfinite(b) && std::abs(a-b)<=1e-7*std::max({1.,std::abs(a),std::abs(b)});};
    const auto snapshot=[](World& value,hoi5::SimulationClock& clock) {
        std::stringstream stream(std::ios::in|std::ios::out|std::ios::binary);hoi5::save::Archive a(stream,false);a(value,clock);return stream.str();
    };
    const auto constrain=[&](World& value) {
        if(scenario=="scarcity")for(auto& policy:value.diplomacy.countries)policy.externalAccess=false;
        if(scenario=="peace") {
            value.diplomacy.goals.clear();for(auto& [pair,relation]:value.diplomacy.relations)relation.war=false;
        }
    };
    const auto validate=[&] {
        world.validateResearchVehicles();
        require(world.profiles.size()==world.production.size() && world.profiles.size()==world.research.size(),"country arrays differ");
        for(int owner=0;owner<int(world.profiles.size());++owner) {
            require(std::isfinite(world.profiles[owner].budget) && std::isfinite(world.profiles[owner].population) && world.profiles[owner].population>=0,"invalid treasury/population");
            for(auto [key,count]:world.stockpiles[owner])require(std::isfinite(count) && count>=-1e-6,"invalid national stock "+std::string(key));
            const auto fresh=world.buildResearchProduction(world.tiles,world.size,owner,world.profiles[owner].population,{},&world.productionPlans[owner],world.profiles[owner].industryEfficiency);
            require(close(fresh.totalPower,world.production[owner].totalPower),"stale production power country "+std::to_string(owner));
            for(int stage=0;stage<hoi5::productionStages;++stage) {
                for(auto [key,count]:fresh[stage].outputs)require(close(count,hoi5::value(world.production[owner][stage].outputs,key)),"stale output "+std::string(key));
                for(auto [key,count]:fresh[stage].inputs)require(close(count,hoi5::value(world.production[owner][stage].inputs,key)),"stale input "+std::string(key));
            }
            for(auto family:{"tank","old_ifv"})require(hoi5::vehicleCount(world.vehicleModels,world.vehicleCountries[owner].stock,family)<=hoi5::value(world.stockpiles[owner],family)+1e-5,"national model ledger exceeds stock");
        }
        for(const auto& unit:world.divisions) {
            for(const auto& [family,stock]:unit.vehicleEquipment)
                require(hoi5::vehicleCount(world.vehicleModels,stock,family)<=hoi5::value(unit.supplies,family)+1e-5,"division model ledger exceeds equipment");
            for(auto field:{&hoi5::CombatStats::softAttack,&hoi5::CombatStats::frontAttack,&hoi5::CombatStats::topAttack,&hoi5::CombatStats::frontArmor,&hoi5::CombatStats::topArmor})
                require(std::isfinite(unit.combat.*field) && unit.combat.*field>=0,"invalid combat statistic");
        }
    };
    const auto report=[&] {
        std::size_t active=0,complete=0;double fieldTotal=0,outputTotal=0;int negative=0;
        for(int owner=0;owner<int(world.profiles.size());++owner) {
            int land=0,occupied=0,paused=0,units=0;double armor=0,field=0,stock=0;
            for(const auto& tile:world.tiles)land+=tile.owner==owner && !tile.water;
            for(const auto& slot:world.research[owner].slots){occupied+=!slot.technology.empty();paused+=slot.fundingPaused;}
            for(auto [id,count]:world.vehicleCountries[owner].stock.models)stock+=count;
            for(const auto& unit:world.divisions)if(unit.owner==owner && unit.combat.strength>0) {
                ++units;armor+=unit.combat.frontArmor;
                for(const auto& [family,inventory]:unit.vehicleEquipment)for(auto [id,count]:inventory.models)field+=count;
            }
            active+=occupied;complete+=world.research[owner].completed.size();fieldTotal+=field;outputTotal+=produced[owner];negative+=world.profiles[owner].budget<0;
            csv<<day<<','<<owner<<','<<land<<','<<world.profiles[owner].budget<<','<<world.profiles[owner].population<<','
               <<world.diplomacy.countries[owner].food<<','<<world.diplomacy.countries[owner].goods<<','
               <<world.research[owner].completed.size()-starting.size()<<','<<occupied<<','<<paused<<','<<world.vehicleCountries[owner].owned.size()<<','<<stock<<','<<field<<','<<units<<','<<armor/std::max(1,units)<<','<<produced[owner]<<','<<idle[owner]<<'\n';
        }
        const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
        progress<<day<<','<<seconds<<','<<world.profiles.size()<<','<<world.vehicleModels.recipes.size()<<','<<complete<<','<<active<<','<<outputTotal<<','<<fieldTotal<<','<<negative<<','<<stepTime/std::max(1,steps)<<','<<maxStep<<','<<checkpoints<<'\n';
        csv.flush();progress.flush();std::cout<<scenario<<" size="<<size<<" countries="<<countries<<" day="<<day<<" models="<<world.vehicleModels.recipes.size()<<" active="<<active<<" field="<<fieldTotal<<" seconds="<<seconds<<std::endl;
    };
    try {
        constrain(world);validate();report();
        for(int hour=6;hour<=days*24;hour+=6) {
            day=hour/24;constrain(world);
            if(scenario=="war" && hour==31*24) {
                std::set<int> paired;
                for(int tile=0;tile<int(world.tiles.size());++tile)if(!world.tiles[tile].water && world.tiles[tile].owner>0)
                    world.forFrontNeighbor(tile,[&](int neighbour) {
                        const int a=world.tiles[tile].owner,b=world.tiles[neighbour].owner;
                        if(b>0 && a!=b && !world.tiles[neighbour].water && !paired.contains(a) && !paired.contains(b)) {
                            world.diplomacy.relation(a,b).war=true;paired.insert(a);paired.insert(b);
                        }
                    });
            }
            const auto stepBegin=std::chrono::steady_clock::now();world.advance(6,nullptr,hour%168==0?std::optional{hour/168}:std::nullopt);
            const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-stepBegin).count();stepTime+=ms;maxStep=std::max(maxStep,ms);++steps;
            produced.resize(world.profiles.size());idle.resize(world.profiles.size());
            for(int owner=0;owner<int(world.vehicleCountries.size());++owner)for(const auto& line:world.vehicleCountries[owner].lines)produced[owner]+=line.actual;
            constrain(world);
            if(hour%24==0) {
                world.updateEconomyHistory(hour,hour/168);
                for(const auto& bot:world.supplyBots)if(bot.owner!=world.controlledCountry) {
                    const int owner=bot.owner;const auto& state=world.research[owner];
                    double spending=0;for(const auto& slot:state.slots)if(const auto* t=hoi5::researchTechnology(slot.technology))spending+=t->dailyCost;
                    const double cap=std::max(std::max(0.,world.taxedTreasury(owner).operatingBalance())/30.*.08,world.profiles[owner].budget/720.);
                    bool available=false;for(const auto& t:hoi5::researchCatalog())available|=state.available(t.id) && spending+t.dailyCost<=cap && world.profiles[owner].budget>60*(spending+t.dailyCost);
                    const bool empty=std::ranges::any_of(state.slots,[](const auto& s){return s.technology.empty();});
                    idle[owner]=available && empty?idle[owner]+1:0;require(idle[owner]<=2,"affordable research slots remain idle country "+std::to_string(owner));
                }
            }
            if(hour%720==0 || hour==days*24) {validate();report();}
            if(hour%(365*24)==0 || hour==days*24) {
                hoi5::SimulationClock clock;clock.elapsedHours=hour;
                const auto path=output/("checkpoint-"+std::to_string(day)+".h5save");hoi5::save::writeGame(path,world,clock,true);
                auto loaded=hoi5::save::readGame(path,clock);require(snapshot(world,clock)==snapshot(loaded,clock),"save roundtrip differs");
                auto direct=world;
                for(int step=1;step<=4;++step) {
                    constrain(direct);constrain(loaded);const int at=hour+step*6;
                    const auto market=at%168==0?std::optional{at/168}:std::nullopt;direct.advance(6,nullptr,market);loaded.advance(6,nullptr,market);
                }
                require(snapshot(direct,clock)==snapshot(loaded,clock),"loaded campaign continuation diverges");++checkpoints;
            }
        }
        report();std::ofstream result(output/"result.txt");result<<"PASS seed="<<seed<<" days="<<days<<" scenario="<<scenario<<" size="<<size<<" countries="<<countries<<" checkpoints="<<checkpoints<<'\n';return 0;
    }catch(const std::exception& e) {
        std::ofstream failure(output/"failure.txt");failure<<e.what()<<'\n';report();
        try {hoi5::SimulationClock clock;clock.elapsedHours=day*24;hoi5::save::writeGame(output/"failure.h5save",world,clock,true);}catch(...){}
        throw;
    }
}
