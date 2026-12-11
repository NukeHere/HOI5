#define HOI5_SIMULATION_DRIVER
#include "../main.cpp"
int main(int argc,char** argv) try {
    const auto directory=std::filesystem::absolute(argv[0]).parent_path();
    hoi5::loadCountryNames(directory/"data");
    if(checkBotAdaptation() || checkAIFinance() || checkResearchBots())return 1;
    if(checkStrategicStrikes(directory/"adaptation-strike-checks"))return 1;
    return checkStrategicJournal(directory/"adaptation-f5-checks");
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
