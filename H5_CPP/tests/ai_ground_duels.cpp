#define HOI5_SIMULATION_DRIVER
#include "../main.cpp"
int main(int argc,char** argv) try {
    if(argc!=2)return 2;const std::filesystem::path output=argv[1];std::filesystem::create_directories(output);
    std::ofstream states(output/"states.csv"),events(output/"battles.csv");
    states<<"case,seed,day,owner,difficulty,live_divisions,land,manpower,strength,supply,people_lost,division_losses,started_attacks,won_attacks,held_defenses,training,peak_aircraft\n";
    events<<"case,hour,event,tile,attacker,defender,winner\n";
    int number=0;
    for(unsigned seed:{918273u,42917u,146591u})for(auto levels:{std::array{3,0},std::array{0,3},std::array{2,0},std::array{0,2}}) {
        ++number;auto world=generateWorld(50,3,seed,1);world.divisions.clear();world.air.wings.clear();world.air.defense.clear();world.salvos.clear();
        for(auto& queue:world.construction.queues)queue.clear();world.training.clear();
        for(int tile=0;tile<int(world.tiles.size());++tile) {
            auto& cell=world.tiles[tile];cell.owner=tile%50<25?1:2;cell.water=false;cell.natural={};cell.natural.grass=1.;cell.population=0.;cell.deposits.clear();
            for(auto& b:cell.buildings){b.area=0.;b.health=1.;}
            if(tile%50>=23 && tile%50<=26 && tile/50>=20 && tile/50<=29) {
                cell.natural.ridge=.8;cell.natural.trees=.8;cell.buildings[hoi5::fortification].area=.65;
            }
            if(tile%50%5==0 && tile/50%5==0)cell.buildings[hoi5::supplyDepot].area=.3;
            cell.supply=1.;
        }
        world.tiles[0].owner=0;world.tiles[0].population=10000.;world.capitals={0,25*50+10,25*50+40};
        for(int owner:{1,2}) {
            const int capital=world.capitals[owner];world.tiles[capital].population=1000000.;
            world.tiles[capital].buildings[hoi5::industry].area=1.;world.tiles[capital].buildings[hoi5::farms].area=1.;
            world.tiles[capital].buildings[hoi5::warehouse].area=1.;world.tiles[capital].buildings[hoi5::fuelStorage].area=1.;
            world.profiles[owner].population=1000000.;world.profiles[owner].budget=500e6;world.lobbyDifficulty[owner]=levels[owner-1];
            world.diplomacy.countries[owner].food=world.diplomacy.countries[owner].goods=1.;
            for(auto [key,price]:hoi5::TRADE_BASE_PRICES)world.stockpiles[owner][key]=1e6;
            world.stockpiles[owner]["nuclear_warhead"]=world.stockpiles[owner]["missile_launcher"]=0.;
            for(int i=0;i<24;++i) {
                Division unit;unit.owner=owner;unit.q=owner==1?23:26;unit.r=13+i;
                if(i<6){unit.q=owner==1?24:25;unit.r=i<3?16:34;}
                unit.design=&hoi5::divisionTemplates[i%4==0?2:0];unit.combat=unit.design->combat;unit.manpower=unit.design->manpower;
                unit.organization=unit.maxOrganization=unit.design->organization;unit.speed=unit.design->speed;unit.supplies=unit.design->capacity;
                unit.lastSupplyRatio=1.;world.divisions.push_back(unit);
            }
        }
        world.refreshDemographicTotals();world.rebuildEconomy();world.startBots(seed);
        for(int owner:{1,2})world.manpowerReserve[owner]=0.; // Fixed equal armies; no recruitment or casualty replacement.
        auto& conflict=world.diplomacy.relation(1,2);conflict.war=true;conflict.warAggressor=1;
        conflict.initialLand={1249,1250};
        for(auto& bot:world.supplyBots){
            bot.nextEmergencyDay=1000000;bot.nextAir=bot.nextEconomy=bot.nextDiplomacy=1000000000.;bot.urgent=true;
        }
        std::array<int,3> attacks{},wins{},holds{},peakAircraft{};
        world.battleDecisionObserver=[&](std::string_view event,int tile,const hoi5::Battle& battle,int winner) {
            events<<number<<','<<world.botHours<<','<<event<<','<<tile<<','<<battle.attacker<<','<<battle.defender<<','<<winner<<'\n';
            if(event=="start")++attacks[battle.attacker];
            if(event=="end" || event=="withdraw"){if(winner==battle.attacker)++wins[winner];else if(winner==battle.defender)++holds[winner];}
        };
        const auto snapshot=[&](int day) {
            for(int owner:{1,2}) {
                int live=0,land=0,men=0;double strength=0.,supply=0.;
                for(const auto& tile:world.tiles)land+=tile.owner==owner;
                for(const auto& unit:world.divisions)if(unit.owner==owner && unit.combat.strength>0){++live;men+=unit.manpower;strength+=unit.combat.strength;supply+=unit.lastSupplyRatio;}
                const auto& losses=world.diplomacy.relation(1,2).warLosses[owner==2];
                states<<number<<','<<seed<<','<<day<<','<<owner<<','<<levels[owner-1]<<','<<live<<','<<land<<','<<men<<','<<strength<<','<<(live?supply/live:0.)<<','<<losses.people<<','<<losses.divisions<<','<<attacks[owner]<<','<<wins[owner]<<','<<holds[owner]<<','<<world.training.size()<<','<<peakAircraft[owner]<<'\n';
            }
        };
        // Two symmetric opening contacts are imposed, not credited as AI
        // initiative. All subsequent reinforcement/withdrawal orders are AI.
        for(int i=0;i<3;++i)if(!world.joinBattle(16*50+25,i) || !world.joinBattle(34*50+24,24+3+i))
            throw std::runtime_error("Could not establish equal opening contacts");
        snapshot(0);
        for(int hour=6;hour<=21*24;hour+=6){
            world.advance(6,nullptr,hour>=48 && (hour-48)%168==0?std::optional{1+(hour-48)/168}:std::nullopt);
            for(int owner:{1,2}){int planes=0;for(const auto& wing:world.air.wings)if(wing.owner==owner)planes+=wing.readyCount();peakAircraft[owner]=std::max(peakAircraft[owner],planes);}
            if(hour%24==0)snapshot(hour/24);
        }
        if(!world.training.empty())throw std::runtime_error("A fixed-army duel started recruitment");
        if(world.diplomacy.relation(1,2).warLosses[0].people+world.diplomacy.relation(1,2).warLosses[1].people==0)
            throw std::runtime_error("Duel produced no actual combat losses");
    }
    std::cout<<"12 matched 24-vs-24 ground duels completed; sides swapped, 3 seeds, 21 days each\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
