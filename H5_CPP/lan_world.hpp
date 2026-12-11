#pragma once

// Included after the native world and archive. Disk saves keep their existing
// byte layout. For LAN, the same fields are framed as separate checksummed groups.
namespace hoi5::lan {

struct TerrainCache {
    unsigned seed{};
    int size{};
    std::vector<Tile> base;

    const std::vector<Tile>& terrain(int width, unsigned mapSeed) {
        if (width == size && mapSeed == seed && base.size()==std::size_t(width*width)) return base;
        size = width;
        seed = mapSeed;
        base.assign(size * size, {});
        WorldGenerator generator(size, seed);
        for (int i = 0; i < int(base.size()); ++i) {
            auto& tile = base[i];
            tile.natural = generator.generate(i % size, i / size);
            tile.water = tile.natural.water > .5;
            tile.movementCost = terrainMovementCost(tile.natural);
            tile.terrain = terrainColor(tile.natural);
        }
        return base;
    }
};

class GroupArchive {
    std::vector<std::string>* output{};
    const std::vector<std::string>* input{};
    std::stringstream stream{std::ios::in | std::ios::out | std::ios::binary};
    std::size_t next{};
    TerrainCache* terrain;

    template<class Transfer> void group(Transfer transfer) {
        if (input && next >= input->size()) throw std::runtime_error("Missing LAN state group");
        stream.clear();
        if (input) stream.str((*input)[next++]);
        else stream.str(std::string{});
        transfer();
        if (archive.reading) {
            if (stream.peek() != std::char_traits<char>::eof()) throw std::runtime_error("Extra LAN state data");
        } else output->push_back(std::move(stream).str());
    }

public:
    static constexpr bool legacyWorld = false, demographicFormat = true, strategicFormat = true,
        researchFormat = true, vehicleFormat = true, strategyFormat = true, visualFormat = true,
        vehicleMarketFormat = true, aircraftModelsFormat = true;
    save::Archive archive;
    bool seedTerrain{};

    explicit GroupArchive(std::vector<std::string>& groups)
        : output(&groups), terrain(nullptr), archive(stream, false) {}
    GroupArchive(const std::vector<std::string>& groups,TerrainCache& cache)
        : input(&groups), terrain(&cache), archive(stream, true) {}

    template<class... T> void operator()(T&... values) {
        group([&] { archive(values...); });
    }

    void worldTiles(World& world) {
        if (world.size < 1 || world.size > 150) throw std::runtime_error("Invalid LAN map size");
        if (archive.reading) {
            if (seedTerrain) world.tiles=terrain->terrain(world.size,world.campaignSeed);
            else world.tiles.resize(world.size*world.size);
        }
        if (!seedTerrain) group([&] {
            for (auto& tile : world.tiles) archive(tile.water,tile.movementCost,tile.terrain,tile.natural);
        });
        group([&] {
            for (auto& tile : world.tiles) archive(tile.owner,tile.border,tile.supply,tile.population);
        });
        group([&] {
            for (auto& tile : world.tiles) archive(tile.buildings);
        });
        group([&] {
            for (auto& tile : world.tiles) archive(tile.industries,tile.deposits);
        });
    }

    bool finished() const { return input && next == input->size(); }
};

inline std::vector<std::string> encodeWorld(World& world, SimulationClock& clock, bool seedTerrain) {
    std::vector<std::string> groups;
    GroupArchive encoder(groups);
    encoder.seedTerrain = seedTerrain;
    encoder(encoder.seedTerrain,clock);
    world.saveFields(encoder);
    return groups;
}

inline World decodeWorld(const Snapshot& snapshot, SimulationClock& clock, TerrainCache& terrain) {
    // Archive owns the decoded string views and generated division templates.
    // Keep that backing alive together with the replica.
    GroupArchive decoder(snapshot.groups, terrain);
    SimulationClock candidateClock;
    World world;
    decoder(decoder.seedTerrain,candidateClock);
    world.saveFields(decoder);
    if (!decoder.finished() || world.size < 1 || world.size > 150 ||
        world.tiles.size() != std::size_t(world.size * world.size) ||
        world.profiles.empty() || world.profiles.size() > maxCountries ||
        world.demographics.size() != world.tiles.size() ||
        world.capitals.size() < world.profiles.size() ||
        candidateClock.speed < 1 || candidateClock.speed > 5 || candidateClock.elapsedHours < 0 ||
        candidateClock.tickCount < 0)
        throw std::runtime_error("Invalid LAN world");
    for (auto& division : world.divisions) {
        if (!world.contains(division.q, division.r) || division.owner < 0 || division.owner >= int(world.profiles.size()))
            throw std::runtime_error("Invalid LAN division");
        const auto standard = std::ranges::find(divisionTemplates, division.design->key, &DivisionTemplate::key);
        if (standard != std::end(divisionTemplates) && !division.design->key.empty()) division.design = &*standard;
    }
    world.saveBacking = decoder.archive.backing;
    world.networkGame = true;
    clock = candidateClock;
    return world;
}

inline void applyCommand(World& world, const ReceivedCommand& input) {
    const auto& [country, command] = input;
    if (country < 0 || country >= int(world.profiles.size()) ||
        country >= int(world.capitals.size()) || world.capitals[country] < 0 || !std::isfinite(command.amount)) return;
    const auto tile = command.target;
    const auto validTile = tile >= 0 && tile < int(world.tiles.size());
    const auto validTarget = command.target >= 0 && command.target < int(world.profiles.size()) && command.target != country;
    const auto validSpec = command.value >= 0 && command.value < int(std::size(constructionSpecs));
    const auto ownedWing = [&](int index) {
        return index>=0 && index<int(world.air.wings.size()) && world.air.wings[index].owner==country;
    };
    switch (command.order) {
    case Order::moveDivisions:
        world.orderSelectedDivisions({command.units.begin(), command.units.end()}, tile, command.value != 0, country);
        break;
    case Order::cancelDivisions:
        if (validTile)
            world.cancelDivisionOrdersOnTile({command.units.begin(), command.units.end()}, tile, country);
        break;
    case Order::recruit:
        if (validTile) world.train(country, tile, command.value);
        break;
    case Order::cancelRecruit: {
        const auto project = std::ranges::find(world.training,command.target,&TrainingProject::id);
        if (project != world.training.end() && project->country == country) world.cancelTraining(project-world.training.begin());
        break;
    }
    case Order::startResearch:
        world.research[country].start(command.target,command.text,command.value!=0);
        break;
    case Order::cancelResearch:
        world.research[country].cancel(command.target);
        break;
    case Order::switchResearch:
        world.switchResearchBranch(country,command.target,command.text);
        break;
    case Order::build:
        if (validTile && validSpec)
            for (int i=0;i<int(std::clamp(command.amount,1.,5.));++i)
                if (!world.construction.enqueue(world.tiles,world.size,country,tile,command.value,
                    world.profiles[country].buildEfficiency).empty()) break;
        break;
    case Order::cancelBuild:
        if (validTile && validSpec) world.construction.cancel(country,tile,command.value);
        break;
    case Order::buildPriority: {
        auto& queue=world.construction.queues[country];
        const auto groups=Construction::groups(queue);
        if (command.target>=0 && command.target<int(groups.size()) && std::abs(double(command.value))==1)
            Construction::moveGroup(queue,groups,command.target,command.value);
        break;
    }
    case Order::production: {
        using Edit=ProductionPanel::Edit;
        auto& plan=world.productionPlans[country];
        const auto edit=static_cast<Edit>(command.value);
        const int index=command.target;
        if (edit==Edit::add) {
            if(plan.size()>=256 || command.amount<0 || command.amount>1e6) break;
            if(const auto* recipe=productionRecipe(command.text);recipe && recipe->building==industry) {
                if(!world.canAcquireResource(country,command.text))break;
                plan.push_back({recipe->id,command.amount});
            } else if (const auto model=vehicleRecipeId(command.text);
                model>0 && world.vehicleModels.find(model) && world.vehicleCountries[country].owned.contains(model)) {
                plan.push_back({vehicleRecipeKey(model,vehicleUpgrade(command.text)),command.amount});
            } else break;
        } else {
            if(index<0 || index>=int(plan.size()) || plan[index].recipe!=command.text) break;
            switch(edit) {
            case Edit::remove: plan.erase(plan.begin()+index); break;
            case Edit::raisePriority: if(index>0) moveProductionLine(plan,index,index-1); break;
            case Edit::lowerPriority: if(index+1<int(plan.size())) moveProductionLine(plan,index,index+1); break;
            case Edit::setPower: plan[index].power=std::clamp(command.amount,0.,1e6); break;
            case Edit::adjustPower: plan[index].power=std::clamp(plan[index].power+command.amount,0.,1e6); break;
            default: return;
            }
        }
        world.rebuildEconomy();
        break;
    }
    case Order::trade:
        if (const auto price=TRADE_BASE_PRICES.find(command.text); price!=TRADE_BASE_PRICES.end()) {
            const auto capacity=Market::monthlyCapacity(world.tiles,world.profiles)[country];
            const bool buy=command.target!=0;
            const auto limit=buy ? capacity : capacity*2*world.diplomacy.countries[country].exportLimit;
            const auto delta=Market::orderStep(command.text,command.value&1,command.value&2);
            world.changeResourceContract(country,price->first,buy,command.value&4 ? -delta : delta,limit);
        }
        break;
    case Order::tax:
        if (command.target>=0 && command.target<int(policyGroups.size()) && std::abs(double(command.value))==1)
            world.changeTax(country,command.target,command.value);
        break;
    case Order::support:
        if (command.target>=0 && command.target<int(policyGroups.size()) &&
            (command.value==-1 || command.value==168 || command.value==720 || command.value==8760))
            world.changeSupportProgram(country,command.target,command.value);
        break;
    case Order::foreignAction: {
        if (!validTarget || std::abs(command.amount)>1e15) break;
        const auto action = static_cast<ForeignAction>(command.value);
        if ((action==ForeignAction::offerExpedition || action==ForeignAction::callAlly || action==ForeignAction::joinAlly) &&
            (command.amount<0 || command.amount>std::numeric_limits<int>::max())) break;
        const auto standard = std::ranges::find(foreignActions,action,&ForeignActionInfo::action);
        if (standard != std::end(foreignActions)) world.performForeignAction(country,command.target,*standard,command.amount);
        else for (const auto* special : {&foreignAid,&foreignLoan,&foreignLoanRequest,&foreignExpeditionRequest,
                  &foreignExpeditionOffer,&foreignCallAlly,&foreignJoinAlly,&foreignLeaveAlliance})
            if (special->action==action) world.performForeignAction(country,command.target,*special,command.amount);
        break;
    }
    case Order::answerOffer:
        if (validTarget && command.amount>=0 && command.amount<=std::numeric_limits<int>::max()) {
            const auto offer = std::ranges::find_if(world.diplomacy.offers,[&](const ForeignOffer& offer){
                return offer.actor==command.target && offer.target==country && int(offer.action)==command.value;
            });
            if (offer!=world.diplomacy.offers.end())
                world.answerForeignOffer(*offer,command.text=="accept",int(command.amount));
        }
        break;
    case Order::answerProtest:
        if (command.value>=0 && command.value<4) world.answerProtest(country,command.value);
        break;
    case Order::createArmy:
        world.createArmy(country,{command.units.begin(),command.units.end()});
        break;
    case Order::addToArmy:
        world.addDivisionsToArmy(country,command.target,{command.units.begin(),command.units.end()});
        break;
    case Order::detachFromArmy:
        world.detachDivisionsFromArmy(country,{command.units.begin(),command.units.end()});
        break;
    case Order::toggleFront:
        world.toggleArmyFront(country,command.target);
        break;
    case Order::clearFront:
        world.clearArmyFront(country,command.target);
        break;
    case Order::setFront:
        world.setArmyFront(country,command.target,command.units,command.value&1,command.value&2);
        break;
    case Order::setOffensive:
        world.setArmyOffensive(country,command.target,command.units);
        break;
    case Order::capitulate:
        if (validTarget && world.canCapitulate(command.target,country))
            world.capitulate(command.target,country,command.value!=0);
        break;
    case Order::createWing:
        if(command.amount>=-1 && command.amount<int(world.tiles.size()))
            world.air.createWing(world.tiles,country,command.target,command.value,command.units,int(command.amount));
        break;
    case Order::transferAircraft:
        if(ownedWing(command.target) && !world.airWingModels.contains(command.target) && std::abs(command.amount)<=10.)
            world.air.transferAircraft(world.tiles,command.target,command.value,int(command.amount));
        break;
    case Order::setWingRisk:
        if(command.value>=0 && command.value<=int(AirRisk::aggressive))
            for(int index:command.units) if(ownedWing(index)) world.air.wings[index].risk=static_cast<AirRisk>(command.value);
        break;
    case Order::setWingMission:
        if(command.target>=0 && command.target<=4)
            for(int index:command.units) if(ownedWing(index))
                if(auto* on=wingMission(world.air.wings[index],command.target)) *on=command.value!=0;
        break;
    case Order::targetWing:
        if(validTile && command.value>=0 && command.value<=int(World::AirAreaEdit::remove))
            for(int index:command.units) if(ownedWing(index))
                world.assignAirWingTarget(world.air.wings[index],tile,static_cast<World::AirAreaEdit>(command.value));
        break;
    case Order::rebaseWing:
        if(validTile && world.tiles[tile].owner>=0)
            for(int index:command.units) if(ownedWing(index))
                world.air.rebaseWing(world.tiles,index,tile,nullptr,world.diplomacy.canTransit(country,world.tiles[tile].owner));
        break;
    case Order::moveDefense:
        if(validTile) for(int id:command.units) {
            if(id>=0) {
                const auto unit=std::ranges::find(world.air.defense,id,&AirDefense::id);
                if(unit!=world.air.defense.end() && unit->owner==country && unit->health>0)
                    world.orderAirDefenseMove(*unit,tile);
            } else if(id!=std::numeric_limits<int>::min()) {
                auto* battery=world.missileBattery(-id-1);
                if(battery && battery->owner==country && battery->health>0) world.orderMissileBatteryMove(*battery,tile);
            }
        }
        break;
    case Order::deployLauncher:
        world.deployMissileBattery(country,world.capitals[country]);
        break;
    case Order::cancelStrike:
        world.cancelStrategicStrike(country,command.target);
        break;
    case Order::launchStrike:
        if ((command.value==int(StrikePlatform::ground) || command.value==int(StrikePlatform::air)) &&
            command.units.size()>=9 && command.units.size()<=16) {
            const auto& fields=command.units;
            StrategicOrder order;
            order.owner=country;
            order.source=command.target;
            order.platform=static_cast<StrikePlatform>(command.value);
            order.origin=fields[0];
            order.weapon=fields[1];
            order.count=fields[2];
            order.categories=unsigned(fields[3]);
            order.nuclear=fields[4]!=0;
            order.repeat=fields[5]!=0;
            order.interval=std::clamp(fields[6],24,720);
            order.maximumVolleys=std::clamp(fields[7],2,20);
            order.targets.assign(fields.begin()+8,fields.end());
            world.createStrategicStrike(order);
        }
        break;
    case Order::count:
        break;
    }
}

inline void assignControllers(World& world, const Lobby& lobby, int host) {
    world.networkGame = true;
    const auto human = [&](int owner) { return owner < lobby.count && !lobby.players[owner].empty(); };
    for (int country=0;country<maxCountries;++country) {
        world.networkHumans[country]=human(country);
        world.networkDisabledBots[country]=country<lobby.count && !human(country) && lobby.disabledBots[country];
    }
    world.controlledCountry=host;
    world.useLanNicknames(lobby.players);
    world.strategyCampaign.achievementsEnabled=false;
    world.refreshControlledSummary();
    world.updateStatus();
    std::erase_if(world.supplyBots, [&](const BotSupplyState& bot) {
        return human(bot.owner) || world.networkDisabledBots[bot.owner];
    });
    for (int owner = 0; owner < int(world.profiles.size()); ++owner) {
        if (human(owner) || world.networkDisabledBots[owner] || (owner < int(world.capitals.size()) && world.capitals[owner] < 0) ||
            std::ranges::find(world.supplyBots, owner, &BotSupplyState::owner) != world.supplyBots.end()) continue;
        world.startBot(world.campaignSeed, owner);
    }
    world.botDailyCursor = 0;
}

} // namespace hoi5::lan
