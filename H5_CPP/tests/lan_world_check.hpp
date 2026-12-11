#pragma once

inline int checkLanWorld(const std::filesystem::path& directory, int size) {
    using namespace hoi5;
    using namespace hoi5::lan;
    auto world = generateWorld(size,lobbyCapacity(size),146591,1);
    world.startBots(146591);
    Lobby lobby;
    lobby.count=int(world.profiles.size());
    lobby.players[0]="Хост";
    lobby.players[9]="Абракадабра";
    const auto baseCountry=std::string(world.countryNames[9]);
    const auto baseRuler=std::string(world.rulers[9]);
    assignControllers(world,lobby,0);
    if(world.countryNames[9]!="Абракадабра" || world.rulers[9]!="Абракадабра" || world.countryNames[0]!="Хост") return 1;
    if (std::ranges::find(world.supplyBots,9,&BotSupplyState::owner)!=world.supplyBots.end() ||
        std::ranges::find(world.supplyBots,1,&BotSupplyState::owner)==world.supplyBots.end()) return 1;
    const auto offerDay=world.diplomacy.day+1;
    world.diplomacy.offers={{1,0,offerDay,ForeignAction::trade},{1,9,offerDay,ForeignAction::trade},
        {1,2,offerDay,ForeignAction::trade}};
    world.advancePolitics(offerDay);
    if (!world.incomingOffer(1,0) || !world.incomingOffer(1,9) || world.incomingOffer(1,2)) return 1;
    applyCommand(world,{9,{Order::answerOffer,1,int(ForeignAction::trade)}});
    if (!world.incomingOffer(1,0) || world.incomingOffer(1,9)) return 1;
    world.diplomacy.offers.clear();
    SimulationClock clock;
    clock.resumeAtHour(68);
    world.profiles[9].budget=12345678.;
    const auto sourceTile=world.capitals[9];
    const auto hostile=std::ranges::find(world.divisions,1,&Division::owner);
    if (hostile==world.divisions.end()) return 1;
    const auto hostileIndex=int(hostile-world.divisions.begin());
    hostile->route.push_back(sourceTile);
    const auto hostileRoute=hostile->route;
    const auto hostileTile=hostile->r*world.size+hostile->q;
    applyCommand(world,{9,{Order::cancelDivisions,hostileTile,0,{hostileIndex}}});
    if (world.divisions[hostileIndex].route!=hostileRoute) return 1;
    applyCommand(world,{1,{Order::cancelDivisions,hostileTile,0,{hostileIndex}}});
    if (!world.divisions[hostileIndex].route.empty()) return 1;
    const auto started=Clock::now();
    auto groups=encodeWorld(world,clock,true);
    const auto encoded=Clock::now();
    const auto raw=std::accumulate(groups.begin(),groups.end(),std::size_t{},[](std::size_t total,const auto& group){return total+group.size();});
    const PublishedSnapshot encodedSnapshot({1,groups});
    std::size_t payload{};
    for (std::size_t group=0;group<groups.size();++group)
        for (std::size_t part=0;part<encodedSnapshot.chunks[group].size();++part) {
            const auto& block=encodedSnapshot.chunks[group][part];
            payload+=block.compressed.empty()?std::min(chunkSize,groups[group].size()-part*chunkSize):block.compressed.size();
        }
    TerrainCache terrain;
    SimulationClock remoteClock;
    const auto decodeStarted=Clock::now();
    auto client=decodeWorld({1,std::move(groups)},remoteClock,terrain);
    const auto decoded=Clock::now();
    if (remoteClock.elapsedHours!=68 || client.profiles[9].budget!=12345678. ||
        client.tiles[sourceTile].terrain!=world.tiles[sourceTile].terrain ||
        client.tiles[sourceTile].owner!=9 || client.capitals[9]!=sourceTile ||
        client.divisions[hostileIndex].design->name!=world.divisions[hostileIndex].design->name) return 1;
    client.controlledCountry=9;
    client.useLanNicknames(lobby.players);
    const auto path=directory/"lan-country-10.h5save";
    save::writeGame(path,client,remoteClock,true);
    auto loaded=save::readGame(path,remoteClock);
    if (loaded.controlledCountry!=9 || loaded.capitals[9]!=sourceTile || loaded.profiles[9].budget!=12345678. ||
        loaded.countryNames[9]!=baseCountry || loaded.rulers[9]!=baseRuler) return 1;
    auto fromSave=decodeWorld({2,encodeWorld(loaded,remoteClock,false)},remoteClock,terrain);
    if (fromSave.capitals[9]!=sourceTile || fromSave.tiles[sourceTile].terrain!=world.tiles[sourceTile].terrain ||
        fromSave.profiles[9].budget!=12345678.) return 1;
    lobby.players[9]="Игрок B";
    assignControllers(loaded,lobby,0);
    if(loaded.countryNames[9]!="Игрок B" || loaded.rulers[9]!="Игрок B") return 1;
    if (std::ranges::find(loaded.supplyBots,9,&BotSupplyState::owner)!=loaded.supplyBots.end()) return 1;
    lobby.players[9].clear();
    assignControllers(loaded,lobby,0);
    if (std::ranges::count(loaded.supplyBots,9,&BotSupplyState::owner)!=1 || loaded.capitals[9]!=sourceTile ||
        loaded.countryNames[9]!=baseCountry || loaded.rulers[9]!=baseRuler) return 1;
    std::cout << "LAN world " << size << " x " << size << ", " << raw << " raw bytes, " << payload
        << " transferred payload bytes, capture "
        << std::chrono::duration<double,std::milli>(encoded-started).count() << " ms, decode "
        << std::chrono::duration<double,std::milli>(decoded-decodeStarted).count() << " ms\n";
    return 0;
}
