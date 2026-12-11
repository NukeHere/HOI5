#define HOI5_SIMULATION_DRIVER
#include "../main.cpp"
int main(int argc,char** argv) try {
    if(argc!=3)return 2;
    hoi5::SimulationClock clock;auto world=hoi5::save::readGame(argv[1],clock);
    for(const auto& bot:world.supplyBots) {
        const auto [rates,hours]=world.botLedger.observedRates(bot.owner,world.botHours);
        double expected=std::min(bot.tradeBalance,bot.sustainableExportIncome-bot.recurringImportCost);
        if(hours>=120.) {
            double sold=0.;
            for(const auto& [key,amount]:rates) {
                if(std::get<0>(key)==hoi5::FlowKind::export_)sold+=std::max(0.,amount)*world.market.unitPrice(bot.owner,std::get<1>(key),false);
            }
            expected=std::min(bot.sustainableExportIncome,sold)-bot.recurringImportCost;
        }
        if(world.botRecurringTrade(bot)!=expected)throw std::runtime_error("Allocation-free fiscal rates differ from materialized history");
    }
    std::ofstream out(argv[2]);out<<"country,name,difficulty,capital\n";
    for(int owner=0;owner<int(world.profiles.size());++owner) {
        const auto name=owner<int(world.countryNames.size())?std::string(world.countryNames[owner]):"Unknown";
        out<<owner<<",\"";for(char c:name){if(c=='\"')out<<'\"';out<<c;}
        out<<"\","<<world.botDifficulty(owner)<<','<<world.capitals[owner]<<'\n';
    }
    if(!out)throw std::runtime_error("Could not export country names");
    std::cout<<world.profiles.size()<<" country names exported; fiscal rate parity verified\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
