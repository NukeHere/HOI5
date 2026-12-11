#define HOI5_SIMULATION_DRIVER
#include "../main.cpp"
int main(int argc,char** argv) try {
    if(argc!=3)return 2;hoi5::SimulationClock clock;auto world=hoi5::save::readGame(argv[1],clock);
    std::ofstream out(argv[2]);
    out<<"country,name,difficulty,population,cash,live_divisions,demobilized,population_tax,company_tax,government,social,infrastructure,army,programs,debt_service,operating_balance,flow_balance,regular_exports,regular_imports,forecast_trade,core_balance,recruitment_headroom,food,goods,support,stability,unrest\n";
    for(const auto& bot:world.supplyBots) {
        int live=0;for(const auto& unit:world.divisions)if(unit.owner==bot.owner && unit.combat.strength>0)++live;
        const auto f=world.taxedTreasury(bot.owner);const auto& p=world.diplomacy.countries[bot.owner];
        out<<bot.owner<<",\""<<world.countryNames[bot.owner]<<"\","<<world.botDifficulty(bot.owner)<<','<<world.profiles[bot.owner].population<<','<<world.profiles[bot.owner].budget<<','<<live<<','<<bot.demobilizedDivisions<<','<<f.population<<','<<f.companies<<','<<f.government<<','<<f.social<<','<<f.infrastructure<<','<<f.army<<','<<f.politicalPrograms<<','<<f.debtService<<','<<f.operatingBalance()<<','<<f.balance()<<','<<bot.sustainableExportIncome<<','<<bot.recurringImportCost<<','<<bot.tradeBalance<<','<<world.botCoreBalance(bot)<<','<<world.botRecruitmentHeadroom(bot)<<','<<p.food<<','<<p.goods<<','<<p.support<<','<<p.stability<<','<<p.unrest<<'\n';
    }
    if(!out)return 1;return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
