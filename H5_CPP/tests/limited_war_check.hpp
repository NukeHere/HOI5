#pragma once

struct RegionalWarAudit {
    struct Operation {
        int attacker,defender,plan,tile;
        bool held{},active=true,war=true,garrisonReady{};
    };
    std::vector<Operation> operations;

    void observe(const World& world,int elapsed,std::ostream& output) {
        const auto write=[&](const Operation& op,std::string_view event) {
            std::array<int,3> units{};
            for(const auto& division:world.divisions) {
                if(division.combat.strength<=0. || division.retreating)continue;
                const int site=division.r*world.size+division.q;
                const int distance=hoi5::airHexDistance(site,op.tile,world.size);
                if(division.owner==op.attacker && site==op.tile)++units[0];
                if(division.owner==op.defender)++units[distance<=3?1:2];
            }
            const auto& tile=world.tiles[op.tile];
            output<<elapsed<<','<<event<<','<<op.attacker<<','<<op.defender<<','<<op.plan<<','
                  <<op.tile%world.size<<','<<op.tile/world.size<<','<<tile.owner<<','<<tile.supply<<','
                  <<units[0]<<','<<units[1]<<','<<units[2]<<'\n';
        };
        for(int owner=0;owner<int(world.strategyCampaign.brains.size());++owner) {
            const auto& plan=world.strategyCampaign.brains[owner].plan;
            if(plan.kind!=hoi5::StrategicKind::limitedWar || !plan.id || !plan.active() ||
               plan.region<0 || plan.region>=int(world.tiles.size()) || plan.target<0 ||
               !world.diplomacy.hostile(owner,plan.target) ||
               world.diplomacy.relation(owner,plan.target).warAggressor!=owner)continue;
            if(std::ranges::any_of(operations,[&](const auto& operation) {
                return operation.attacker==owner && operation.plan==plan.id;
            }))continue;
            // Count plans installed at declaration, plus operations still active in a loaded save.
            if(elapsed>0 && plan.created<world.botHours-6)continue;
            operations.push_back({owner,plan.target,plan.id,plan.region});
            write(operations.back(),elapsed==0?"resumed":"started");
        }
        for(auto& operation:operations) {
            if(!operation.war)continue;
            const bool held=world.tiles[operation.tile].owner==operation.attacker;
            if(held!=operation.held) {
                write(operation,held?"captured":"lost");
                operation.held=held;
                operation.garrisonReady=false;
            }
            if(!world.diplomacy.hostile(operation.attacker,operation.defender)) {
                write(operation,held?"war_ended_holding":"war_ended_without_objective");
                operation.war=false;
                continue;
            }
            if(held && !operation.garrisonReady) {
                const int garrison=std::ranges::count_if(world.divisions,[&](const auto& unit) {
                    return unit.owner==operation.attacker && unit.combat.strength>0. && !unit.retreating &&
                        unit.route.empty() && unit.r*world.size+unit.q==operation.tile &&
                        unit.organization>=unit.maxOrganization*.4;
                });
                if(garrison>=world.botMinimumRegionalGarrison(operation.attacker)) {
                    write(operation,"garrison_ready");
                    operation.garrisonReady=true;
                }
            }
            const auto& plan=world.strategyCampaign.brains[operation.attacker].plan;
            if(operation.active && (plan.id!=operation.plan || !plan.active())) {
                write(operation,"plan_ended_at_war");
                operation.active=false;
            }
        }
    }
};

inline int checkLimitedWar() {
    using A=hoi5::ForeignAction;
    using K=hoi5::StrategicKind;
    const auto require=[](bool pass,const char* message){if(!pass)throw std::runtime_error(message);};
    auto world=generateWorld(20,3,918273,3);
    const int attacker=1,defender=2,city=10*world.size+8,staging=city-1,far=city+6;
    const int smallerCity=city+world.size;
    world.capitals={city+10,city-5,city+4};
    world.divisions.clear();
    for(int i=0;i<int(world.tiles.size());++i) {
        auto& tile=world.tiles[i];
        tile.owner=i%world.size<8?attacker:i%world.size<16?defender:0;
        tile.water=false;tile.natural.water=0.;
        tile.movementCost=1.;tile.supply=1.;
        for(const auto kind:{hoi5::city,hoi5::supplyDepot,hoi5::airbase,hoi5::industry,hoi5::port,hoi5::fortification})
            tile.buildings[kind]={0.,1.};
    }
    world.tiles[city].buildings[hoi5::city]={.8,1.};
    world.tiles[city].buildings[hoi5::supplyDepot]={.8,1.};
    world.tiles[smallerCity].buildings[hoi5::city]={.12,1.};
    world.startBots(918273);
    world.botHours=100*24;
    world.diplomacy.day=100;
    world.diplomacy.relation(defender,0).war=true;
    auto& bot=world.supplyBots.front();
    bot.aggression=.9;
    bot.personality=hoi5::BotPersonality::opportunist;
    for(int country:{attacker,defender}) {
        world.profiles[country].budget=1e9;
        auto& policy=world.diplomacy.countries[country];
        policy.capital=100.;policy.warSupport=policy.support=policy.legitimacy=.7;
    }
    const auto unit=[&](int owner,int site) {
        Division d;d.owner=owner;d.q=site%world.size;d.r=site/world.size;
        d.combat=d.design->combat;d.manpower=d.design->manpower;d.supplies=d.design->capacity;
        d.organization=d.maxOrganization=100.;d.lastSupplyRatio=1.;d.speed=1.35;
        world.divisions.push_back(d);
    };
    for(int i=0;i<8;++i)unit(attacker,i<6?staging:city-3);
    for(int i=0;i<10;++i)unit(defender,far);
    world.sampleBotMilitary(bot,attacker);
    world.sampleBotMilitary(bot,defender);
    require(world.botLimitedWarOpportunity(bot,defender,true).tile==city,"Sustainable regional center was not preferred");
    auto defended=world;
    for(auto& d:defended.divisions)if(d.owner==defender){d.q=city%world.size;d.r=city/world.size;}
    require(defended.botLimitedWarOpportunity(defended.supplyBots.front(),defender,true).tile<0,
        "An occupied strong city was treated as open");
    const auto moveUnits=[&](World& test,int owner,int site) {
        for(auto& d:test.divisions)if(d.owner==owner) {
            d.q=site%test.size;
            d.r=site/test.size;
        }
    };
    auto reserves=world;
    moveUnits(reserves,defender,city+2);
    require(reserves.botLimitedWarOpportunity(reserves.supplyBots.front(),defender,true).tile<0,
        "Defensive reserves two hexes away did not deter the assault");
    auto incoming=world;
    moveUnits(incoming,defender,city+4);
    for(auto& d:incoming.divisions)if(d.owner==defender) {
        d.route={city+3,city+2,city+1,city};
        d.speed=2.5;
    }
    require(incoming.botLimitedWarOpportunity(incoming.supplyBots.front(),defender,true).tile!=city,
        "Returning reserves could reach the city in time but were ignored");
    auto late=incoming;
    for(auto& d:late.divisions)if(d.owner==defender)d.speed=.15;
    require(late.botLimitedWarOpportunity(late.supplyBots.front(),defender,true).tile==city,
        "Slow reserves were counted despite arriving too late");
    auto leaving=incoming;
    for(auto& d:leaving.divisions)if(d.owner==defender)d.route={city+5,city+6,city+7};
    require(leaving.botLimitedWarOpportunity(leaving.supplyBots.front(),defender,true).tile==city,
        "Reserves marching toward the other front still blocked the operation");
    auto poorSupply=world;
    for(auto& tile:poorSupply.tiles)if(tile.owner==attacker)tile.supply=.10;
    require(poorSupply.botLimitedWarOpportunity(poorSupply.supplyBots.front(),defender,true).tile<0,
        "Unsupplied border opened a limited war plan");
    auto movingAway=world;
    for(auto& d:movingAway.divisions)if(d.owner==attacker)d.route={city-4,city-5};
    require(movingAway.botLimitedWarOpportunity(movingAway.supplyBots.front(),defender,true).tile<0,
        "Units leaving the front counted as ready");
    auto pact=world;
    pact.diplomacy.relation(attacker,defender).treaties.insert(A::nonaggression);
    require(std::ranges::none_of(pact.botCourseCandidates(pact.supplyBots.front()),[&](const auto& option) {
        return option.second.first==hoi5::BotCourse::warPreparation && option.second.second==defender;
    }),"The bot opened a war plan despite a non-aggression pact");
    auto isolated=world;
    for(int row=0;row<isolated.size;++row) {
        auto& barrier=isolated.tiles[row*isolated.size+8];
        barrier.water=true;
        barrier.natural.water=1.;
    }
    isolated.tiles[city+1].buildings[hoi5::industry]={1.,1.};
    require(isolated.botLimitedWarOpportunity(isolated.supplyBots.front(),defender,true).tile<0,
        "A center behind a continuous water barrier was treated as a reachable land objective");
    auto sameDeploymentAtPeace=world;
    sameDeploymentAtPeace.diplomacy.relation(defender,0).war=false;
    const bool sameTargetWithoutOtherWar=
        sameDeploymentAtPeace.botLimitedWarOpportunity(sameDeploymentAtPeace.supplyBots.front(),defender,true).tile==city;
    std::cout<<"Selection: defended center, weak logistics, departing own units and pact respected\n"
             <<"Scouting: fast reserves detered the attack, slow or departing hostile reserves did not; "
             <<"identical deployment without a second war still chosen="<<sameTargetWithoutOtherWar<<'\n'<<std::flush;
    {
        using S=hoi5::CooperationSignal;
        const int partner=0;
        auto joint=sameDeploymentAtPeace;
        joint.controlledCountry=defender;
        joint.startBot(918273,partner);
        joint.ensureStrategicBrains();
        joint.profiles[partner].budget=1e9;
        auto& partnerPolicy=joint.diplomacy.countries[partner];
        partnerPolicy.capital=100.;
        partnerPolicy.support=partnerPolicy.legitimacy=partnerPolicy.warSupport=.7;
        auto& partnerBrain=joint.strategyCampaign.brains[partner];
        partnerBrain.personality.values[std::size_t(hoi5::StrategicTrait::cooperation)]=1.;
        auto& jointPlan=joint.strategyCampaign.brains[attacker].plan;
        jointPlan.id=1; jointPlan.kind=K::twoFronts; jointPlan.target=defender;
        jointPlan.partner=partner; jointPlan.phase=hoi5::StrategicPhase::preparing;
        const int east=city+7;
        joint.tiles[east].buildings[hoi5::city]={.65,1.};
        moveUnits(joint,defender,2*joint.size+11);
        for(int i=0;i<8;++i) {
            auto reserve=joint.divisions.front();
            reserve.owner=partner; reserve.q=(east+1)%joint.size; reserve.r=east/joint.size;
            joint.divisions.push_back(std::move(reserve));
        }
        joint.supplyBots.back().aggression=.9;
        auto noThreat=joint;
        noThreat.proposeStrategicCooperation(attacker,partner,defender);
        noThreat.updateStrategicCooperation(partner);
        require(noThreat.strategyCampaign.agreements.front().ended,
            "The partner accepted a coordinated offensive without a shared threat");
        joint.diplomacy.goals[{defender,attacker}]=joint.diplomacy.day+30;
        joint.diplomacy.goals[{defender,partner}]=joint.diplomacy.day+30;
        joint.proposeStrategicCooperation(attacker,partner,defender);
        auto& agreement=joint.strategyCampaign.agreements.front();
        joint.updateStrategicCooperation(partner);joint.updateStrategicCooperation(attacker);
        require(agreement.accepted && !joint.diplomacy.goals.contains({attacker,defender}) &&
            !joint.diplomacy.goals.contains({partner,defender}),"The partners prepared before the common window");
        joint.botHours=agreement.readyAfter;
        partnerPolicy.support=.40;
        joint.updateStrategicCooperation(partner);joint.updateStrategicCooperation(attacker);
        require(agreement.signal==S::delay && !joint.diplomacy.goals.contains({attacker,defender}),
            "One country committed before its partner was ready");
        partnerPolicy.support=.7;
        joint.updateStrategicCooperation(partner);joint.updateStrategicCooperation(attacker);
        require(agreement.signal==S::ready && joint.diplomacy.goals.contains({attacker,defender}) &&
            joint.diplomacy.goals.contains({partner,defender}),"A ready joint plan did not establish both legal war goals");
        require(!joint.diplomacy.hostile(attacker,defender) && !joint.diplomacy.hostile(partner,defender),
            "A joint war bypassed the justification period");
        joint.diplomacy.day=std::max(joint.diplomacy.goals.at({attacker,defender}),
            joint.diplomacy.goals.at({partner,defender}));
        joint.updateStrategicCooperation(partner);joint.updateStrategicCooperation(attacker);
        require(joint.diplomacy.hostile(attacker,defender) && joint.diplomacy.hostile(partner,defender),
            "Two ready forces did not open their fronts against the shared target");
        std::cout<<"Cooperation: shared threat, readiness delay, separate legal goals and both declared fronts passed\n"<<std::flush;
    }
    world.selectBotCourse(bot,world.botCourseCandidates(bot));
    require(world.botPreparationTarget(attacker)==defender,"Opportunist missed the limited war course");
    auto& policy=world.diplomacy.countries[attacker];
    policy.capital=30.;
    const auto& mission=*std::ranges::find(hoi5::foreignActions,A::mission,&hoi5::ForeignActionInfo::action);
    const auto& justify=*std::ranges::find(hoi5::foreignActions,A::justify,&hoi5::ForeignActionInfo::action);
    require(!world.performForeignAction(attacker,0,mission,0.,true).empty() && policy.capital==30.,
        "Routine diplomacy drained the mobilization reserve");
    require(!world.performForeignAction(attacker,defender,justify,0.,true).empty() && policy.capital==30.,
        "Justification consumed the capital needed for the eventual declaration");
    policy.capital=35.;
    const auto scheduled=[&](A action) {
        bot.tasks.clear();bot.nextDiplomacy=0;
        for(int i=0;i<12;++i)
            require(world.addBotTask(bot,{hoi5::BotTask::Kind::supply,world.botHours,i}),"Could not fill routine queue");
        world.scheduleBotDiplomacy(bot);
        const auto task=std::ranges::find_if(bot.tasks,[&](const auto& t){
            return t.targetCountry==defender && t.kind==hoi5::BotTask::Kind::politics && t.politicalAction==int(action);
        });
        require(task!=bot.tasks.end(),"Limited operation skipped its diplomatic stage");
        return *task;
    };
    world.diplomacy.countries[attacker].cooldowns[{A::mission,attacker}]=world.diplomacy.day+30;
    require(world.applyBotPolitics(bot,scheduled(A::justify)),"Justification stalled behind paid diplomacy");
    require(!world.diplomacy.hostile(attacker,defender),"Justification itself started combat");
    world.diplomacy.day=world.diplomacy.goals.at({attacker,defender});
    const auto declaration=scheduled(A::war);
    auto inland=world;
    const int inner=city+1;
    inland.tiles[inner].buildings=inland.tiles[city].buildings;
    for(int site:{city,smallerCity})
        for(auto& building:inland.tiles[site].buildings)building={0.,1.};
    auto& inlandBot=inland.supplyBots.front();
    require(inland.applyBotPolitics(inlandBot,declaration) &&
        inland.strategyCampaign.brains[attacker].plan.region==inner,"The inland objective was not assigned at declaration");
    std::vector<World::BotMovement> orders;
    for(int hour=0;hour<72 && inland.tiles[inner].owner!=attacker;++hour) {
        if(hour%6==0) {
            orders.clear();
            inland.planBotFrontMoves(inlandBot,orders);
            for(const auto& order:orders)inland.applyBotMovement(order);
        }
        ++inland.botHours;
        inland.updateDivisions(1);
    }
    std::cout<<"Execution: two-hex objective captured through a regular front planner="
             <<(inland.tiles[inner].owner==attacker)<<'\n'<<std::flush;
    require(inland.tiles[inner].owner==attacker,"The front planner did not reach the two-hex objective");

    require(world.applyBotPolitics(bot,declaration),"Ready limited operation did not start");
    require(world.strategyCampaign.brains[attacker].plan.kind==K::limitedWar &&
        world.strategyCampaign.brains[attacker].plan.region==city,"Declared war lost its city objective");
    orders.clear();
    world.planBotAttacks(bot,{},orders);
    require(std::ranges::any_of(orders,[&](auto order){return order.tile==city;}),"Bot did not attack the objective");
    for(const auto& order:orders)if(order.tile==city)
        require(world.orderMove(world.divisions[order.unit],city),"Bot could not issue the city attack");
    for(int hour=0;hour<24 && world.tiles[city].owner!=attacker;++hour)world.updateDivisions(1);
    require(world.tiles[city].owner==attacker,"Attacking units failed to occupy the empty city");
    orders.clear();world.planBotAttacks(bot,{},orders);
    require(orders.empty(),"Bot continued pushing past its limited objective");
    world.planBotFrontMoves(bot,orders);
    require(std::ranges::none_of(orders,[&](const auto& order) {
        const auto& d=world.divisions[order.unit];
        return d.r*world.size+d.q==city && order.tile!=city;
    }),"Ordinary front planning moved the supplied garrison away");
    require(!world.botAcceptsLimitedPeace(attacker,defender),"Peace allowed immediately after the capture");
    const auto stationed=[&] {
        return std::ranges::count_if(world.divisions,[&](const auto& unit) {
            return unit.owner==attacker && unit.r*world.size+unit.q==city && unit.route.empty();
        });
    };
    require(std::ranges::count_if(orders,[&](const auto& order) {
        return order.tile==city && !order.attack;
    })+stationed()>=world.botMinimumRegionalGarrison(attacker),"The front planner did not reinforce the city");
    for(const auto& order:orders)world.applyBotMovement(order);
    for(int hour=0;hour<144 && stationed()<world.botMinimumRegionalGarrison(attacker);++hour)world.updateDivisions(1);
    require(stationed()>=world.botMinimumRegionalGarrison(attacker),"Reinforcements did not reach the city");
    auto overdue=world;
    auto& overdueBrain=overdue.strategyCampaign.brains[attacker];
    overdue.botHours=overdueBrain.plan.deadline+24;
    overdueBrain.nextReview=0;
    overdue.updateStrategicBrain(overdue.supplyBots.front());
    require(overdue.botCapturedLimitedObjective(attacker,defender)==city,
        "The garrison plan expired despite holding the objective during war");
    bot.tasks.clear();
    bot.nextDiplomacy=0;
    world.scheduleBotDiplomacy(bot);
    require(std::ranges::any_of(bot.tasks,[&](const auto& task) {
        return task.kind==hoi5::BotTask::Kind::fortify && task.tile==city && task.targetCoverage>=.30;
    }),"The captured city was not assigned fortifications");
    world.diplomacy.day+=15;
    world.tiles[city].supply=1.;
    auto unsupplied=world;
    unsupplied.tiles[city].supply=.15;
    require(!unsupplied.botAcceptsLimitedPeace(attacker,defender),"Unsupplied occupation enabled peace");
    auto returning=world;
    moveUnits(returning,defender,city+1);
    require(!returning.botAcceptsLimitedPeace(attacker,defender),"Returning reserves did not veto a premature peace");
    auto empty=world;
    moveUnits(empty,attacker,staging);
    require(!empty.botAcceptsLimitedPeace(attacker,defender),"A city without a garrison enabled peace");
    auto takenBack=world;
    takenBack.tiles[city].owner=defender;
    require(takenBack.botCapturedLimitedObjective(attacker,defender)<0 &&
        !takenBack.botAcceptsLimitedPeace(attacker,defender),"A retaken city remained secured in the plan");
    std::cout<<"Holding: garrison pinned, fortification queued, peace denied before delay and with no supply, no garrison, returning reserves or loss of the city\n"<<std::flush;
    require(world.applyBotPolitics(bot,scheduled(A::peace)),"Secured objective did not trigger a peace offer");
    const auto offer=std::ranges::find_if(world.diplomacy.offers,[&](const auto& o){
        return o.actor==attacker && o.target==defender && o.action==A::peace;
    });
    require(offer!=world.diplomacy.offers.end() && world.botOfferResponse(*offer,false),
        "Enemy with forces committed elsewhere rejected the limited peace");
    const auto peace=*offer;
    require(world.diplomacy.resolve(peace,true,world.profiles) && world.tiles[city].owner==attacker &&
        !world.diplomacy.hostile(attacker,defender),"Peace failed to preserve the secured city");
    require(overdue.diplomacy.resolve(peace,true,overdue.profiles),"Could not reproduce peace after the plan deadline");
    overdueBrain.nextReview=0;
    overdue.updateStrategicBrain(overdue.supplyBots.front());
    require(overdueBrain.plan.phase==hoi5::StrategicPhase::succeeded,
        "Peace after the original deadline failed to complete the limited plan");
    std::cout<<"Limited war: justified, declared, captured city, reinforced and held through the deadline, negotiated peace\n";
    return 0;
}
