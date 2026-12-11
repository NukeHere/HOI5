#define HOI5_SIMULATION_DRIVER
#include "../main.cpp"
int main(int argc,char** argv) try {
    if(argc<2)return 2;
    hoi5::SimulationClock clock;auto world=hoi5::save::readGame(argv[1],clock);
    if(argc>3) {
        const std::filesystem::path directory=argv[3];std::filesystem::create_directories(directory);
        std::ofstream metadata(directory/"world.csv");metadata<<"size,countries,controlled_country\n"<<world.size<<','<<world.profiles.size()<<','<<world.controlledCountry<<'\n';
        std::ofstream armies(directory/"recruitment.csv");
        armies<<"country,name,divisions,cash,training_cash,monthly_payroll_headroom,manpower_reserve,training_site\n";
        for(const auto& bot:world.supplyBots) {
            int count=0;for(const auto& unit:world.divisions)if(unit.owner==bot.owner && unit.combat.strength>0)++count;
            armies<<bot.owner<<",\""<<world.countryNames[bot.owner]<<"\","<<count<<','<<world.profiles[bot.owner].budget<<','
                <<world.botAvailableMoney(bot)<<','<<world.botRecruitmentHeadroom(bot)<<','<<world.manpowerReserve[bot.owner]<<','<<world.botTrainingSite(bot.owner)<<'\n';
        }
        const auto plan=world.forecastMarketPlan(world.botMarketTick);
        std::ofstream trade(directory/"trade.csv");trade<<"country,resource,buy,ordered_monthly,filled_monthly,stock\n";
        for(const auto& order:world.market.normalizedContracts())if(order.country==world.controlledCountry) {
            double filled=0.;for(const auto& fill:plan.fills)if(fill.resource==order.resource &&
                (order.buy?fill.buyer:fill.seller)==order.country)filled+=fill.amount;
            trade<<order.country<<','<<order.resource<<','<<order.buy<<','<<order.amount<<','<<filled<<','<<hoi5::value(world.stockpiles[order.country],order.resource)<<'\n';
        }
        auto unsaved=world,saved=world;auto saveClock=clock;
        hoi5::save::writeGame(directory/"probe.h5save",saved,saveClock,true);
        const auto timeStep=[](auto& w){const auto start=std::chrono::steady_clock::now();w.advance(6);return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();};
        std::cout<<"save_probe_next_step_ms,"<<timeStep(unsaved)<<','<<timeStep(saved)<<'\n';
    }
    const int steps=argc>2?std::stoi(argv[2]):120;
    std::map<std::string_view,double> totals,peaks;
    double elapsed=0.;
    for(int i=0;i<steps;++i) {
        hoi5::DebugProfiler profiler;
        const auto started=std::chrono::steady_clock::now();
        const int next=clock.elapsedHours+6;
        world.advance(6,&profiler,next>=clock.nextMarketExecutionHour()?std::optional{clock.marketTickCount+1}:std::nullopt);
        clock.resumeAtHour(next);
        elapsed+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        profiler.frame(.5);
        for(const auto& row:hoi5::debugRows)for(auto key:row.keys)if(!key.empty()) {
            const double value=profiler.average({"",{key}});totals[key]+=value;peaks[key]=std::max(peaks[key],value);
        }
        for(auto key:{"ai_order_execution","ai_movement_execution","ai_strategy","server_replenish","server_vehicle_refit","server_vehicle_combat"}) {
            const double value=profiler.average({"",{key}});totals[key]+=value;peaks[key]=std::max(peaks[key],value);
        }
    }
    std::cout<<"key,mean_ms,peak_ms\nwhole_step,"<<elapsed/steps<<",0\n";
    for(auto [key,total]:totals)std::cout<<key<<','<<total/steps<<','<<peaks[key]<<'\n';
    const auto sample=[&](const char* name,auto operation){auto copy=world;const auto started=std::chrono::steady_clock::now();operation(copy);std::cout<<name<<','<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<",0\n";};
    sample("isolated_research_planning",[](auto& w){w.planResearchBots();});
    sample("isolated_economy_refresh",[](auto& w){w.rebuildEconomy();});
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
