// Included inside World, after existing economy, military and diplomacy APIs.
    void ensureStrategicBrains() {
        strategyCampaign.brains.resize(profiles.size());
        for(int owner=0;owner<int(profiles.size());++owner) {
            auto& brain=strategyCampaign.brains[owner];
            if(!brain.personality.initialized) {
                brain.personality.generate(campaignSeed,owner);
                brain.nextReview=botHours+owner*6;brain.peaceSince=botHours;
            }
        }
    }

    void awardStrategicAchievement(int index) {
        if(!strategyCampaign.achievementsEnabled || index<0 || index>=int(hoi5::strategicAchievements.size()) ||
            strategyCampaign.achievements.contains(index))return;
        strategyCampaign.achievements[index]=botHours;
        // Public achievement presentation is deferred; F5 exposes the recorded result.
    }

    void recordStrategicDisruption(int opponent,hoi5::StrategicKind kind) {
        if(opponent<0 || opponent>=int(profiles.size()))return;
        auto& kinds=strategyCampaign.disruptedKinds[opponent];kinds.insert(int(kind));
        if(kinds.size()>=3)awardStrategicAchievement(26);
    }

    bool setPlayerStrategicObjective(int tile) {
        if(tile<0 || tile>=int(tiles.size()) || tiles[tile].water || tiles[tile].owner<0 || tiles[tile].owner==controlledCountry)return false;
        const auto active=std::ranges::count_if(strategyCampaign.playerObjectives,[](const auto& entry){return entry.second.completed<0;});
        if(active>=8 && !strategyCampaign.playerObjectives.contains(tile))return false;
        if(strategyCampaign.playerObjectives.size()>=128) {
            const auto old=std::ranges::find_if(strategyCampaign.playerObjectives,[](const auto& entry){return entry.second.completed>=0;});
            if(old!=strategyCampaign.playerObjectives.end())strategyCampaign.playerObjectives.erase(old);
        }
        strategyCampaign.playerObjectives[tile]={tile,tiles[tile].owner,botHours,-1};
        return true;
    }

    void observePlayerObjectiveCapture(int tile,int previous,int country) {
        if(country!=controlledCountry)return;
        const auto objective=strategyCampaign.playerObjectives.find(tile);
        if(objective==strategyCampaign.playerObjectives.end() || objective->second.country!=previous || objective->second.completed>=0)return;
        objective->second.completed=botHours;
        const auto& relation=diplomacy.relation(country,previous);
        if(objective->second.created>=relation.warStarted*24)return;
        for(int other=0;other<int(profiles.size());++other)
            if(other!=country && other!=previous && diplomacy.hostile(country,other) && diplomacy.hostile(previous,other))awardStrategicAchievement(11);
    }

    void observeStrategicPeace(int owner,int other,const std::vector<int>& land) {
        auto& brain=strategyCampaign.brains[owner];auto& memory=brain.memories[other];
        const auto& enemyLosses=diplomacy.relation(owner,other).warLosses[other>owner];
        const bool contribution=enemyLosses.people>0 || enemyLosses.equipmentValue>0 || land[owner]>memory.startOwnLand;
        const bool victory=(land[other]==0 && contribution) || (land[owner]>memory.startOwnLand && land[other]<memory.startOtherLand);
        if(victory) {
            ++memory.wins;
            if(owner==controlledCountry) {
                if(memory.betrayed && memory.aidGiven>1e6 && memory.recoveredAfterAid)awardStrategicAchievement(1);
                if(memory.wins>=2 && strategyCampaign.brains[other].personality[hoi5::StrategicTrait::grievance]>.5)awardStrategicAchievement(23);
                const auto& opponent=strategyCampaign.brains[other];
                if(botDifficulty(other)==3 && opponent.emergencyUses>memory.emergencyAtWarStart)awardStrategicAchievement(24);
                int kinds=0;for(int i=0;i<3;++i)kinds+=opponent.emergencyKindCounts[i]>memory.emergencyCountsAtWarStart[i];
                if(botDifficulty(other)==3 && kinds>=2)awardStrategicAchievement(25);
                if(!memory.aggressor && memory.warSince>=0 && botHours-memory.warSince>=8760 && brain.lastOffensiveHour<memory.warSince)
                    awardStrategicAchievement(21);
            }
            if(other==controlledCountry && strategyCampaign.brains[other].memories[owner].betrayed && memory.aidReceived>1e6 && memory.recoveredAfterAid)
                awardStrategicAchievement(0);
        }
        memory.lastPeace=botHours;memory.wasWar=false;
        if(!botAtWar(owner))brain.peaceSince=botHours;
    }

    void observeControlledStrategicHistory() {
        ensureStrategicBrains();
        for (int owner=0;owner<int(profiles.size());++owner)
            if (humanProduction(owner)) updateStrategicCooperation(owner);
        const int owner=controlledCountry;
        if(owner<0 || owner>=int(profiles.size()))return;
        auto& brain=strategyCampaign.brains[owner];
        std::vector<int> land(profiles.size());
        for(const auto& tile:tiles)if(tile.owner>=0 && tile.owner<int(land.size()) && !tile.water)++land[tile.owner];
        updateCooperationStories(land);
        std::vector<double> actualPower(profiles.size());
        for(const auto& unit:divisions)if(unit.owner>=0 && unit.owner<int(actualPower.size()) && unit.combat.strength>0)
            actualPower[unit.owner]+=botMilitaryVector(unit)[hoi5::attack];
        hoi5::Stockpile requirements;
        if(owner<int(production.size()))for(const auto& stage:production[owner])for(const auto& [key,amount]:stage.inputs)requirements[key]+=amount;
        for(const auto& [key,amount]:monthlyArmyNeeds(owner))requirements[key]+=amount;
        const auto [flows,observedHours]=botLedger.rates(owner,botHours);
        std::map<int,double> dependencies;
        if(observedHours>0)for(const auto& [flow,amount]:flows) {
            const auto [kind,key,partner]=flow;
            if(kind==hoi5::FlowKind::import && partner>=0 && hoi5::value(requirements,key)>0)
                dependencies[partner]=std::max(dependencies[partner],std::clamp(amount/std::max(1.,hoi5::value(requirements,key)),0.,1.));
        }
        for(int other=0;other<int(profiles.size());++other) {
            if(other==owner)continue;
            auto& memory=brain.memories[other];
            const bool war=diplomacy.hostile(owner,other),allied=diplomacy.allied(owner,other);
            if(memory.wasWar && (!war || !land[other]))observeStrategicPeace(owner,other,land);
            if(war && !memory.wasWar && land[other]) {
                memory.warSince=botHours;memory.startOwnLand=land[owner];memory.startOtherLand=land[other];
                memory.emergencyAtWarStart=strategyCampaign.brains[other].emergencyUses;
                memory.emergencyKindsAtWarStart=int(strategyCampaign.brains[other].emergencyKinds);
                memory.emergencyCountsAtWarStart=strategyCampaign.brains[other].emergencyKindCounts;
                brain.peaceSince=botHours;
            }
            memory.wasWar=war && land[other]>0;
            if(allied && !memory.wasAllied)memory.alliedSince=botHours;
            if(!allied)memory.alliedSince=-1;
            memory.wasAllied=allied;
            const auto& relation=diplomacy.relation(owner,other);
            memory.peakDependency=std::max(memory.peakDependency,dependencies[other]);
            if(relation.embargoes.contains(other) && dependencies[other]<.2 && diplomacy.countries[owner].food>=.9 && diplomacy.countries[owner].goods>=.9) {
                if(memory.embargoSince<0)memory.embargoSince=botHours;
                if(memory.peakDependency>.6 && botHours-memory.embargoSince>=8760)awardStrategicAchievement(16);
            }else memory.embargoSince=-1;
            const bool blocked=war || !relation.embargoes.empty();
            if(blocked) {
                if(memory.tradeBlockedSince<0)memory.tradeBlockedSince=botHours;
                memory.tradeRestoredHour=-1;
            }else if(memory.tradeBlockedSince>=0) {
                if(memory.tradeRestoredHour<0)memory.tradeRestoredHour=botHours;
                if(botHours-memory.tradeRestoredHour>720) {memory.tradeBlockedSince=-1;memory.tradeRestoredHour=-1;}
            }
            if(memory.alliedSince>=0 && botHours-memory.alliedSince>=87600 && memory.aidGiven>1e6 && memory.aidReceived>1e6)
                awardStrategicAchievement(5);
            if(memory.capitalRescueHour>=0 && memory.capitalRescueTile>=0 && botHours-memory.capitalRescueHour>=720 &&
                tiles[memory.capitalRescueTile].owner==owner && !botCapitalThreatened(owner) && memory.aidGiven>1e6 &&
                std::ranges::any_of(divisions,[&](const auto& unit){return unit.owner==owner && unit.expeditionSender==other && unit.combat.strength>0;}))
                awardStrategicAchievement(6);
            if(memory.aidGiven>1e6 && land[other]>0) {
                if(memory.bufferThreat<0) {
                    std::set<int> borders;
                    for(int tile=0;tile<int(tiles.size());++tile)if(tiles[tile].owner==other && !tiles[tile].water)
                        for(int next:botGeography.adjacent(tile))if(tiles[next].owner>=0 && tiles[next].owner!=other && !airDefenseWater(next))borders.insert(tiles[next].owner);
                    if(borders.contains(owner))for(int threat:borders)if(threat!=owner && diplomacy.hostile(other,threat) && actualPower[threat]>std::max(1.,actualPower[other])*1.5) {
                        memory.bufferThreat=threat;memory.bufferDefenseStart=botHours;memory.bufferInitialLand=land[other];memory.bufferCapital=capitals[other];break;
                    }
                }else if(!diplomacy.hostile(other,memory.bufferThreat)) {
                    if(botHours-memory.bufferDefenseStart>=720 && land[other]*5>=memory.bufferInitialLand*4 && memory.bufferCapital>=0 && tiles[memory.bufferCapital].owner==other)
                        awardStrategicAchievement(14);
                    memory.bufferThreat=-1;
                }
            }
        }
        int helpers=0;bool defensive=false;int warStart=botHours;
        for(const auto& [other,memory]:brain.memories)if(memory.wasWar && !memory.aggressor) {defensive=true;warStart=std::min(warStart,memory.warSince);}
        for(const auto& [other,memory]:brain.memories)if(memory.aidGiven>1e6 && memory.militaryHelpHour>=warStart)++helpers;
        if(defensive && helpers>=3)awardStrategicAchievement(7);
        for(const auto& unit:divisions)if(unit.battle>=0 && unit.combat.strength>0 && diplomacy.hostile(owner,unit.owner)) {
            const auto battle=battles.find(unit.battle);
            if(battle==battles.end() || (battle->second.attacker!=owner && battle->second.defender!=owner))continue;
            for(const auto& [family,equipment]:unit.vehicleEquipment)for(const auto& [model,count]:equipment.models)
                if(count>0 && strategyCampaign.playerEquipmentDeliveries.contains({unit.owner,model}))awardStrategicAchievement(4);
        }
        bool landlocked=true;
        for(int tile=0;tile<int(tiles.size()) && landlocked;++tile)if(tiles[tile].owner==owner && !tiles[tile].water) {
            if(tiles[tile].buildings[hoi5::port].area>0)landlocked=false;
            else for(int next:botGeography.adjacent(tile))if(airDefenseWater(next)){landlocked=false;break;}
        }
        const double ships=botLedger.totals[owner][{hoi5::FlowKind::output,"ships",-1}];
        if(!landlocked)brain.landlockedShipsBase=ships;
        else if(ships-brain.landlockedShipsBase>=100.)awardStrategicAchievement(19);
    }

    void updateStrategicCooperation(int owner) {
        using S=hoi5::CooperationSignal;using T=hoi5::StrategicTrait;
        for(auto& agreement:strategyCampaign.agreements) {
            if(agreement.ended || (agreement.proposer!=owner && agreement.partner!=owner))continue;
            if(agreement.accepted && humanProduction(agreement.target) && !humanProduction(owner) &&
                !diplomacy.hostile(owner,agreement.target)) {
                const bool hadTrade=owner==agreement.proposer?agreement.proposerHadTargetTrade:agreement.partnerHadTargetTrade;
                const auto& ownBrain=strategyCampaign.brains[owner];
                const auto playerMemory=ownBrain.memories.find(agreement.target);
                const bool reconsider=ownBrain.personality[T::loyalty]<.65 || (playerMemory!=ownBrain.memories.end() && playerMemory->second.dependency>.3);
                if(reconsider && !hadTrade && diplomacy.relation(owner,agreement.target).treaties.contains(hoi5::ForeignAction::trade)) {
                    agreement.ended=true;agreement.signal=S::withdrawal;
                    agreement.brokenBy=owner;
                    awardStrategicAchievement(10);
                    if(strategyCampaign.knownAgreements.contains(agreement.id))awardStrategicAchievement(9);
                    recordStrategicDisruption(owner,agreement.strategy);
                    continue;
                }
            }
            if(agreement.expires<=botHours || agreement.partner>=int(profiles.size()) || agreement.target>=int(profiles.size()) ||
                diplomacy.hostile(agreement.proposer,agreement.partner)) {
                agreement.ended=true;agreement.signal=S::withdrawal;continue;
            }
            if(owner==agreement.partner && !agreement.accepted) {
                if(humanProduction(owner))continue;
                const auto& brain=strategyCampaign.brains[owner];
                const bool interests=sharedStrategicThreat(owner,agreement.proposer);
                if(!interests || profiles[owner].budget<0 || brain.personality[T::cooperation]<.25) {
                    agreement.ended=true;agreement.signal=S::withdrawal;
                }else if(profiles[owner].budget<agreement.budgetLimit) {
                    agreement.budgetLimit=std::max(100000.,profiles[owner].budget*.05);agreement.signal=S::conditional;
                }else {agreement.accepted=true;agreement.signal=S::commitment;}
            }
            if(!agreement.accepted)continue;
            if(!strategicThreat(owner,agreement.target) && !diplomacy.hostile(owner,agreement.target)) {
                if(agreement.warningSince<0)agreement.warningSince=botHours;
                agreement.signal=S::warning;
                if(botHours-agreement.warningSince>=336){agreement.ended=true;agreement.signal=S::withdrawal;}
                continue;
            }else agreement.warningSince=-1;
            const bool ready=profiles[owner].budget>agreement.budgetLimit && diplomacy.countries[owner].support>=.45;
            if(owner==agreement.partner)agreement.partnerReady=ready;else agreement.proposerReady=ready;
            if(!ready){agreement.signal=S::delay;continue;}
            if(agreement.partnerReady && agreement.proposerReady && botHours>=agreement.readyAfter) {
                agreement.signal=S::ready;
                // Each country independently validates its own treaty and war rules.
                const auto& plan=strategyCampaign.brains[owner].plan;
                const bool frontline=agreement.role==hoi5::CooperationRole::front || agreement.role==hoi5::CooperationRole::secondFront;
                if(!humanProduction(owner) && ((plan.active() && plan.target==agreement.target &&
                    (plan.kind==hoi5::StrategicKind::commonWindow || plan.kind==hoi5::StrategicKind::twoFronts)) ||
                    (owner==agreement.partner && frontline && !botAtWar(owner)))) {
                    const auto bot=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);
                    if(bot!=supplyBots.end() && !diplomacy.hostile(owner,agreement.target)) {
                        bot->course={hoi5::BotCourse::warPreparation,agreement.target};
                        if(!diplomacy.goals.contains({owner,agreement.target}))
                            strategicDiplomaticAction(owner,agreement.target,hoi5::ForeignAction::justify);
                        else if(botWarPreparationReady(*bot,agreement.target))
                            strategicDiplomaticAction(owner,agreement.target,hoi5::ForeignAction::war);
                    }
                }
                if(owner==agreement.partner && diplomacy.hostile(agreement.proposer,agreement.target) && agreement.spent<agreement.budgetLimit) {
                    if(agreement.role==hoi5::CooperationRole::finance && profiles[owner].budget>1e7) {
                        const double amount=std::min({500000.,agreement.budgetLimit-agreement.spent,profiles[owner].budget*.025});
                        if(strategicDiplomaticAction(owner,agreement.proposer,hoi5::ForeignAction::aid,amount))agreement.spent+=amount;
                    }else if(agreement.role==hoi5::CooperationRole::supplier) {
                        const double price=std::max(1.,market.price("field_supplies"));
                        const double amount=std::min({500.,std::max(0.,hoi5::value(stockpiles[owner],"field_supplies")-1000.),
                            hoi5::freeStorage(capacities[agreement.proposer],stockpiles[agreement.proposer],"field_supplies"),(agreement.budgetLimit-agreement.spent)/price});
                        if(amount>0) {
                            stockpiles[owner]["field_supplies"]-=amount;stockpiles[agreement.proposer]["field_supplies"]+=amount;agreement.spent+=amount*price;
                            botLedger.record(owner,hoi5::FlowKind::export_,"field_supplies",amount,agreement.proposer);
                            botLedger.record(agreement.proposer,hoi5::FlowKind::import,"field_supplies",amount,owner);
                            strategyCampaign.record({botHours,owner,agreement.proposer,agreement.id,302,hoi5::StrategicReason::none,amount});
                        }
                    }
                }
            }
        }
        if(botHours%720<168)std::erase_if(strategyCampaign.agreements,[&](const auto& a){return a.ended && botHours-a.expires>720;});
    }

    void proposeStrategicCooperation(int owner,int partner,int target) {
        if(partner<0 || target<0 || partner==owner || partner==target)return;
        if(std::ranges::any_of(strategyCampaign.agreements,[&](const auto& a){return !a.ended &&
            (a.proposer==owner || a.partner==owner) && (a.proposer==partner || a.partner==partner);}))return;
        hoi5::CooperationAgreement agreement;
        agreement.id=strategyCampaign.nextAgreement++;agreement.proposer=owner;agreement.partner=partner;agreement.target=target;
        agreement.created=botHours;agreement.expires=botHours+2160;agreement.readyAfter=botHours+168;
        agreement.budgetLimit=std::min(2e6,std::max(0.,profiles[owner].budget*.05));
        const auto kind=strategyCampaign.brains[owner].plan.kind;
        agreement.strategy=kind;
        if(kind==hoi5::StrategicKind::frontAndRear)agreement.role=hoi5::CooperationRole::supplier;
        else if(kind==hoi5::StrategicKind::twoFronts)agreement.role=hoi5::CooperationRole::secondFront;
        else if(kind==hoi5::StrategicKind::commonWindow)agreement.role=hoi5::CooperationRole::front;
        else if(profiles[partner].budget>profiles[owner].budget*2.)agreement.role=hoi5::CooperationRole::finance;
        agreement.proposerHadTargetTrade=diplomacy.relation(owner,target).treaties.contains(hoi5::ForeignAction::trade);
        agreement.partnerHadTargetTrade=diplomacy.relation(partner,target).treaties.contains(hoi5::ForeignAction::trade);
        strategyCampaign.agreements.push_back(agreement);
        hoi5::CooperationStory story;story.id=agreement.id;story.proposer=owner;story.partner=partner;story.target=target;
        story.created=botHours;story.sourcePlan=strategyCampaign.brains[owner].plan.id;
        story.initialWinsA=strategyCampaign.brains[controlledCountry].memories[owner].wins;
        story.initialWinsB=strategyCampaign.brains[controlledCountry].memories[partner].wins;
        story.initialObserverTargetWins=strategyCampaign.brains[controlledCountry].memories[target].wins;
        strategyCampaign.cooperationStories.push_back(story);
    }

    bool answerStrategicCooperation(int id,int owner,bool accept) {
        const auto agreement=std::ranges::find(strategyCampaign.agreements,id,&hoi5::CooperationAgreement::id);
        if(agreement==strategyCampaign.agreements.end() || agreement->ended || agreement->partner!=owner || agreement->expires<=botHours)return false;
        if(agreement->accepted && !accept)agreement->brokenBy=owner;
        agreement->accepted=accept;
        agreement->signal=accept?hoi5::CooperationSignal::commitment:hoi5::CooperationSignal::withdrawal;
        agreement->ended=!accept;
        const auto story=std::ranges::find(strategyCampaign.cooperationStories,id,&hoi5::CooperationStory::id);
        if(story!=strategyCampaign.cooperationStories.end()) {
            if(accept)story->accepted=true;else story->declinedHour=botHours;
        }
        strategyCampaign.record({botHours,owner,agreement->proposer,id,300,accept?hoi5::StrategicReason::selected:hoi5::StrategicReason::partnerWithdrawn,0.});
        return true;
    }

    bool investigateStrategicThreats(int owner) {
        if(owner<0 || owner>=int(profiles.size()) || owner!=controlledCountry || botHours<strategyCampaign.nextIntelligenceHour || profiles[owner].budget<1e6 || diplomacy.countries[owner].capital<3.)return false;
        profiles[owner].budget-=1e6;diplomacy.countries[owner].capital-=3.;strategyCampaign.nextIntelligenceHour=botHours+720;
        const hoi5::CooperationAgreement* discovered=nullptr;
        for(const auto& agreement:strategyCampaign.agreements)
            if(!agreement.ended && agreement.accepted && agreement.target==owner && !strategyCampaign.knownAgreements.contains(agreement.id) &&
                (!discovered || agreement.expires<discovered->expires))discovered=&agreement;
        if(discovered) {
            strategyCampaign.knownAgreements[discovered->id]=botHours;
            news.report(diplomacy.day,"cooperation_discovered","Обнаружена кооперация",
                std::string(countryNames[discovered->proposer])+" и "+std::string(countryNames[discovered->partner])+" согласуют действия против вашей страны.",hoi5::NewsPriority::important,owner);
        }else news.report(diplomacy.day,"intelligence_review","Проверка угроз завершена","Новых подтверждённых совместных операций против вашей страны не обнаружено.",hoi5::NewsPriority::regular,owner);
        strategyCampaign.record({botHours,owner,discovered?discovered->proposer:-1,discovered?discovered->id:0,301,hoi5::StrategicReason::none,1e6});
        return true;
    }

    void updateCooperationStories(const std::vector<int>& land) {
        const int observer=controlledCountry;
        for(auto& story:strategyCampaign.cooperationStories) {
            if(story.proposer<0 || story.partner<0 || story.target<0 || story.proposer>=int(land.size()) || story.partner>=int(land.size()) || story.target>=int(land.size()))continue;
            const auto agreement=std::ranges::find(strategyCampaign.agreements,story.id,&hoi5::CooperationAgreement::id);
            if(agreement!=strategyCampaign.agreements.end()) {
                story.accepted|=agreement->accepted;
                if(agreement->brokenBy>=0 && story.accepted)story.partnerBroke=true;
                story.ended=agreement->ended;
            }
            const bool war=diplomacy.hostile(story.proposer,story.target);
            if(story.accepted && story.target==observer && war && diplomacy.hostile(story.partner,story.target) && !story.bothAtWar) {
                story.bothAtWar=true;story.initialWinsA=strategyCampaign.brains[observer].memories[story.proposer].wins;
                story.initialWinsB=strategyCampaign.brains[observer].memories[story.partner].wins;
            }
            if(war && story.warStarted<0) {
                story.warStarted=botHours;story.initialProposerLand=land[story.proposer];story.initialTargetLand=land[story.target];
            }
            const auto& source=strategyCampaign.brains[story.proposer].plan;
            if(story.warStarted>=0 && source.id==story.sourcePlan && source.phase==hoi5::StrategicPhase::failed)story.proposerFailed=true;
            if(story.warStarted>=0 && (!war || !land[story.proposer]) && land[story.proposer]<story.initialProposerLand)story.proposerFailed=true;
            if(story.partner==observer && story.declinedHour>=0 && story.warStarted>=story.declinedHour && story.proposerFailed)awardStrategicAchievement(12);
            if(story.accepted && story.bothAtWar && story.target==observer &&
                strategyCampaign.brains[observer].memories[story.proposer].wins>story.initialWinsA &&
                strategyCampaign.brains[observer].memories[story.partner].wins>story.initialWinsB)awardStrategicAchievement(8);
            if(story.accepted && story.partnerBroke && (story.partner==observer || story.proposer==observer) &&
                strategyCampaign.brains[observer].memories[story.target].lastPeace>=story.created &&
                strategyCampaign.brains[observer].memories[story.target].wins>story.initialObserverTargetWins)awardStrategicAchievement(13);
            const bool peace=!diplomacy.hostile(story.proposer,story.target) && !diplomacy.hostile(story.partner,story.target) &&
                !diplomacy.hostile(story.proposer,story.partner) && land[story.proposer]>0 && land[story.partner]>0 && land[story.target]>0;
            if(!peace)story.peaceSince=-1;
            else if(story.peaceSince<0 && story.warStarted>=0 && botHours-story.warStarted>=720 &&
                strategyCampaign.peaceMediationHour>=story.created && botHours-strategyCampaign.peaceMediationHour<=720)
                story.peaceSince=botHours;
            if(story.peaceSince>=0 && botHours-story.peaceSince>=43800 &&
                (story.proposer==observer || story.partner==observer || story.target==observer))awardStrategicAchievement(27);
        }
    }

    // Motives use their own persisted event namespace (200/201 are strikes/aid):
    // 2000..2006 war entry, 2010..2016 preparation; amount is detail+1.
    void recordBotWarMotive(int owner,int target,bool preparing,int cause=-1,int detail=-1) {
        ensureStrategicBrains();if(owner<0 || target<0 || owner>=int(profiles.size()) || target>=int(profiles.size()))return;
        int strategy=int(strategyCampaign.brains[owner].plan.kind);
        if(cause<0 && !preparing)for(auto it=strategyCampaign.events.rbegin();it!=strategyCampaign.events.rend();++it)
            if(it->owner==owner && it->target==target && it->kind>=2010 && it->kind<=2016 && botHours-it->hour<=8760) {
                cause=it->kind-2010;detail=int(it->amount)-1;strategy=it->plan;break;
            }
        const auto bot=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);
        if(cause<0 && bot!=supplyBots.end() && bot->sovereignEnemy==target) {cause=1;detail=bot->sovereignDeposit;}
        if(cause<0)for(const auto& agreement:strategyCampaign.agreements)if(agreement.accepted && !agreement.ended &&
            agreement.target==target && (agreement.proposer==owner || agreement.partner==owner)) {
                cause=6;detail=agreement.proposer==owner?agreement.partner:agreement.proposer;break;
            }
        if(cause<0)cause=strategyCampaign.brains[owner].plan.active() && strategyCampaign.brains[owner].plan.target==target?0:
            bot!=supplyBots.end() && bot->course.first==hoi5::BotCourse::defense?4:5;
        strategyCampaign.record({botHours,owner,target,strategy,(preparing?2010:2000)+cause,hoi5::StrategicReason::selected,double(detail+1)});
    }
    std::vector<std::string> botWarReasonLines(int owner) const {
        std::vector<std::string> rows;std::set<int> seen;
        const auto name=[&](int id){return id>=0 && id<int(countryNames.size())?std::string(countryNames[id]):std::string("неизвестно");};
        if(!botAtWar(owner))for(const auto& [pair,ready]:diplomacy.goals)
            if(pair.second==owner && diplomacy.day<=ready+180)
                rows.push_back("Подготовка обороны против "+name(pair.first)+": эта страна оправдывает цель войны против нас; запасы, набор, снабжение и прикрытие готовятся до объявления войны.");
        for(auto it=strategyCampaign.events.rbegin();it!=strategyCampaign.events.rend();++it) {
            if(it->owner!=owner || !((it->kind>=2000 && it->kind<=2006) || (it->kind>=2010 && it->kind<=2016) || it->kind==2021) || !seen.insert(it->target).second)continue;
            const int cause=it->kind%10,detail=int(it->amount)-1;
            std::string why;
            if(cause==0)why="собственная стратегия: "+std::string(hoi5::strategicNames[std::clamp(it->plan,0,int(hoi5::strategicNames.size())-1)]);
            else if(cause==1) {
                why="борьба за ресурсное месторождение, гекс "+std::to_string(detail);
                if(detail>=0 && detail<int(tiles.size()))for(const auto& deposit:tiles[detail].deposits)why+="; "+std::string(resourceDisplayName(deposit.resource));
            } else if(cause==2)why="принят призыв союзника "+name(detail);
            else if(cause==3)why="добровольная помощь союзнику "+name(detail);
            else if(cause==4)why="ответ на военную угрозу / защита государства";
            else if(cause==6)why="совместная операция с "+name(detail);
            else why="собственная военная инициатива по оценке угроз и соотношения сил";
            rows.push_back(std::string(it->kind==2021?"Отменена ресурсная подготовка":it->kind>=2010?"Причина подготовки":"Причина вступления в войну")+" против "+name(it->target)+": "+why+". Зафиксировано на часу "+std::to_string(it->hour)+".");
        }
        const auto bot=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);
        if(bot!=supplyBots.end()) {
            if(bot->course.first==hoi5::BotCourse::warPreparation && bot->course.second>=0 && !seen.contains(bot->course.second))
                rows.push_back("Текущее намерение против "+name(bot->course.second)+": "+
                    (bot->sovereignEnemy==bot->course.second?std::string("обеспечить сырьё для экономики и выбранных технологий/чертежей"):
                    "собственная подготовка: "+std::string(hoi5::strategicNames[int(strategyCampaign.brains[owner].plan.kind)]))+"; цель войны ещё не объявлена.");
            if(bot->sovereignDeposit>=0 && bot->sovereignDeposit<int(tiles.size())) {
                rows.push_back("Ресурсная цель сейчас: гекс "+std::to_string(bot->sovereignDeposit)+"; владелец "+name(tiles[bot->sovereignDeposit].owner)+"; следующий нейтральный гекс "+std::to_string(bot->sovereignClaim)+".");
                for(auto [key,amount]:bot->sovereignNeeds)rows.push_back("Не хватает собственной добычи: "+std::string(resourceDisplayName(key))+" · "+std::to_string(int(std::ceil(amount)))+"/мес.");
                rows.push_back("Отмена ресурсной подготовки: ресурсная цель исчезла/сменилась, появился достаточный поставщик либо месторождение стало своим/союзным. Начало подготовки требует казны свыше 5 млн, поддержки войны от 40% и допустимого соотношения сил с коалицией.");
            }
            const std::function<std::string(std::string_view,int)> chain=[&](std::string_view key,int depth) {
                std::string text(resourceDisplayName(key));
                if(depth>0)if(const auto* recipe=hoi5::productionRecipe(key)) {
                    text+=" ← (";bool first=true;
                    for(auto [input,amount]:recipe->inputs){if(!first)text+=", ";first=false;text+=chain(input,depth-1);}
                    text+=")";
                }
                return text;
            };
            for(auto [key,amount]:botTechnologyMaterials(owner))if(amount>0)rows.push_back("Материалы текущего плана армии/чертежей: "+chain(key,4)+"; цель "+std::to_string(int(std::ceil(amount)))+"/мес.");
        }
        if(rows.empty())rows.push_back("Причина агрессии ещё не записана. Для старых войн обновление не выдумывает исторический мотив.");
        return rows;
    }
    void recordStrategicAction(int actor,int target,hoi5::ForeignAction action,double amount) {
        ensureStrategicBrains();
        if(actor<0 || target<0 || actor>=int(profiles.size()) || target>=int(profiles.size())) return;
        auto& from=strategyCampaign.brains[actor];auto& to=strategyCampaign.brains[target];
        if(int(action)<int(from.actions.size()))++from.actions[int(action)];
        using A=hoi5::ForeignAction;
        if(action==A::justify || action==A::war)recordBotWarMotive(actor,target,action==A::justify);
        if(action==A::war) {from.nextReview=to.nextReview=botHours;}
        if(action==A::justify) {
            to.nextReview=botHours;
            if(auto bot=std::ranges::find(supplyBots,target,&hoi5::BotSupplyState::owner);bot!=supplyBots.end()) {
                bot->urgent=true;bot->nextDaily=bot->nextSupplyPlan=bot->nextDefensePlan=bot->nextRecruitment=bot->nextAir=bot->nextMicro=bot->nextDiplomacy=botHours;
                bot->nextEconomy=std::min(bot->nextEconomy,double(botHours));
            }
        }
        if(action==A::aid) {
            from.aidGiven+=amount;to.aidReceived+=amount;
            auto& memory=to.memories[actor];
            memory.gratitude=std::min(1.,memory.gratitude+std::min(.2,amount/std::max(1e6,std::abs(profiles[target].budget))*.1));
            memory.attachment=std::min(1.,memory.attachment+.02);
            memory.aidReceived+=amount;
            from.memories[target].aidGiven+=amount;
            if(profiles[target].budget-amount<0 || botCapitalThreatened(target)) {
                memory.aidInCrisis=true;memory.crisisAidHour=botHours;
                from.memories[target].aidInCrisis=true;from.memories[target].crisisAidHour=botHours;
            }
        }
        if(action==A::peace && actor==controlledCountry)strategyCampaign.peaceMediationHour=botHours;
        if(action==A::alliance && target==controlledCountry && target<int(production.size()) && actor<int(production.size())) {
            const double own=production[target].totalPower;int below=0;
            for(const auto& model:production)below+=model.totalPower<own;
            if(below<=int(profiles.size())/4 && production[actor].totalPower>std::max(1.,own)*1.5) {
                strategyCampaign.strongOffers.insert(actor);
                if(strategyCampaign.strongOffers.size()>=3)awardStrategicAchievement(15);
            }
        }
        if(action==A::embargo && target==controlledCountry && diplomacy.relation(actor,target).embargoes.contains(actor)) {
            int imposed=0;
            for(int other=0;other<int(profiles.size());++other)if(other!=target && diplomacy.relation(other,target).embargoes.contains(other))++imposed;
            if(imposed==1)strategyCampaign.sanctionInitiator=actor;
            strategyCampaign.sanctionPeak=std::max(strategyCampaign.sanctionPeak,imposed);
        }
        if(action==A::war || action==A::breakTreaties) {
            auto& memory=to.memories[actor];memory.grievance=std::min(1.,memory.grievance+.35);memory.trust*=.5;
        }
        if(action==A::war) {
            from.memories[target].aggressor=true;
            to.memories[actor].aggressor=false;
            if(to.memories[actor].aidGiven>1e6 || to.memories[actor].alliedSince>=0)to.memories[actor].betrayed=true;
        }
        strategyCampaign.record({botHours,actor,target,from.plan.id,100+int(action),hoi5::StrategicReason::none,amount});
    }

    bool strategicDiplomaticAction(int owner,int target,hoi5::ForeignAction action,double amount=0.) {
        if(target<0 || target>=int(profiles.size()) || target==owner)return false;
        if(action==hoi5::ForeignAction::aid)return performForeignAction(owner,target,hoi5::foreignAid,amount,true).empty();
        if(action==hoi5::ForeignAction::requestLoan)return performForeignAction(owner,target,hoi5::foreignLoanRequest,amount,true).empty();
        if(action==hoi5::ForeignAction::leaveAlliance)return performForeignAction(owner,target,hoi5::foreignLeaveAlliance,0.,true).empty();
        const auto info=std::ranges::find(hoi5::foreignActions,action,&hoi5::ForeignActionInfo::action);
        if(info==std::end(hoi5::foreignActions))return false;
        return performForeignAction(owner,target,*info,amount,true).empty();
    }

    void finishStrategicPlan(int owner,hoi5::StrategicPhase phase,hoi5::StrategicReason reason) {
        auto& brain=strategyCampaign.brains[owner];auto& plan=brain.plan;
        const auto kind=std::size_t(plan.kind);
        plan.phase=phase;plan.reason=reason;plan.moneyReserved=0.;plan.phaseSince=botHours;
        brain.nextReview=botHours+((reason==hoi5::StrategicReason::emergency || reason==hoi5::StrategicReason::conditionsLost || botAtWar(owner))?24:720);
        if(phase==hoi5::StrategicPhase::succeeded)++brain.succeeded[kind];
        else if(phase==hoi5::StrategicPhase::failed)++brain.failed[kind];
        else ++brain.cancelled[kind];
        strategyCampaign.record({botHours,owner,plan.target,plan.id,int(plan.kind),reason,plan.progress});
        for(auto& support:brain.supportingPlans)if(support.id && support.active()) {
            support.phase=hoi5::StrategicPhase::cancelled;support.reason=reason;support.moneyReserved=0.;
            ++brain.cancelled[std::size_t(support.kind)];
        }
    }

    int alternativeStrategicSupplier(const hoi5::BotSupplyState& bot,int excluded) const {
        int selected=-1;double best=0.;
        for(const auto& order:market.normalizedContracts()) {
            if(order.buy || order.country==bot.owner || order.country==excluded || order.country<0 || order.country>=int(profiles.size()) ||
                !diplomacy.tradeAllowed(bot.owner,order.country))continue;
            const auto need=bot.dependencies.find({excluded,order.resource});
            if(need==bot.dependencies.end() || botHours-need->second.observedHour>720)continue;
            const double score=std::min(order.amount,need->second.share*1000.);
            if(score>best){best=score;selected=order.country;}
        }
        return selected;
    }

    void updateSupportingStrategicPlans(hoi5::BotSupplyState& bot) {
        using K=hoi5::StrategicKind;using P=hoi5::StrategicPhase;using R=hoi5::StrategicReason;
        auto& brain=strategyCampaign.brains[bot.owner];
        for(auto& support:brain.supportingPlans) {
            if(!support.id || !support.active())continue;
            if(support.kind==K::logistics) {
                bot.nextSupplyPlan=std::min(bot.nextSupplyPlan,double(botHours));
                double delivered=0.;int count=0;
                for(const auto& unit:divisions)if(unit.owner==bot.owner && unit.combat.strength>0){delivered+=unit.lastSupplyRatio;++count;}
                support.progress=count>0?std::clamp(delivered/count/.75,0.,1.):0.;
            }else if(support.kind==K::warChest) {
                const double target=std::max(5e6,taxedTreasury(bot.owner).army*3.+bot.recurringImportCost*3.);
                support.progress=std::clamp(profiles[bot.owner].budget/target,0.,1.);
            }else if(support.kind==K::supplyInsurance) {
                const int alternative=alternativeStrategicSupplier(bot,support.target);
                if(alternative>=0)strategicDiplomaticAction(bot.owner,alternative,hoi5::ForeignAction::trade);
                double share=0.;for(const auto& [key,dependency]:bot.dependencies)if(key.first==support.target)share=std::max(share,dependency.share);
                support.progress=share<.2 && diplomacy.countries[bot.owner].food>=.9 && diplomacy.countries[bot.owner].goods>=.9?1.:0.;
            }else if(support.kind==K::backupPartner && support.target>=0) {
                if(diplomacy.allied(bot.owner,support.target))support.progress=1.;
                else strategicDiplomaticAction(bot.owner,support.target,hoi5::ForeignAction::alliance);
            }
            support.phase=P::executing;
            if(support.progress>=1.) {
                support.phase=P::succeeded;support.reason=R::achieved;support.moneyReserved=0.;
                ++brain.succeeded[std::size_t(support.kind)];
                strategyCampaign.record({botHours,bot.owner,support.target,support.id,400+int(support.kind),R::achieved,1.});
            }
        }
    }

    void updateStrategicBrain(hoi5::BotSupplyState& bot) {
        ensureStrategicBrains();
        const int owner=bot.owner;
        auto& brain=strategyCampaign.brains[owner];
        if(botHours<brain.nextReview)return;
        brain.nextReview=botHours+168;
        updateStrategicCooperation(owner);
        using K=hoi5::StrategicKind;using T=hoi5::StrategicTrait;using P=hoi5::StrategicPhase;using R=hoi5::StrategicReason;
        using A=hoi5::ForeignAction;
        const auto& personality=brain.personality;
        const auto power=[&](int country) {
            const auto report=bot.militaryReports.find(country);
            return report==bot.militaryReports.end()?0.:std::max(0.,report->second.divisions[hoi5::attack].value);
        };
        const double ownPower=power(owner);
        std::vector<int> land(profiles.size());
        for(const auto& tile:tiles)if(tile.owner>=0 && tile.owner<int(land.size()) && !tile.water)++land[tile.owner];
        int enemy=-1,partner=-1,dependency=-1;double strongest=0.,dependence=0.;
        std::set<int> neighbours;
        for(const auto& region:bot.regions)for(int tile:region.borders)for(int next:botGeography.adjacent(tile))
            if(tiles[next].owner>=0 && tiles[next].owner!=owner && !airDefenseWater(next))neighbours.insert(tiles[next].owner);
        for(int other=0;other<int(profiles.size());++other) {
            if(other==owner)continue;
            auto& memory=brain.memories[other];memory.decay(botHours,personality[T::grievance]);
            if(memory.aidReceived>1e6 && memory.crisisAidHour>=0 && botHours-memory.crisisAidHour>=720 && profiles[owner].budget>0 &&
                diplomacy.countries[owner].food>=.9 && diplomacy.countries[owner].goods>=.9 && !botCapitalThreatened(owner)) {
                memory.recoveredAfterAid=true;strategyCampaign.brains[other].memories[owner].recoveredAfterAid=true;
            }
            const auto& ties=diplomacy.relation(owner,other);
            const bool war=diplomacy.hostile(owner,other),allied=diplomacy.allied(owner,other);
            if(memory.wasWar && (!war || !land[other]))observeStrategicPeace(owner,other,land);
            if(!land[other])continue;
            if(war && !memory.wasWar) {
                memory.grievance=std::min(1.,memory.grievance+.15);brain.peaceSince=botHours;
                memory.warSince=botHours;memory.startOwnLand=land[owner];memory.startOtherLand=land[other];
                memory.emergencyAtWarStart=strategyCampaign.brains[other].emergencyUses;
                memory.emergencyKindsAtWarStart=int(strategyCampaign.brains[other].emergencyKinds);
                memory.emergencyCountsAtWarStart=strategyCampaign.brains[other].emergencyKindCounts;
            }
            if(allied && !memory.wasAllied)memory.alliedSince=botHours;
            if(!allied)memory.alliedSince=-1;
            if(owner==controlledCountry && memory.alliedSince>=0 && botHours-memory.alliedSince>=87600 && memory.aidGiven>1e6 && memory.aidReceived>1e6)
                awardStrategicAchievement(5);
            if(owner==controlledCountry && memory.lostRegion>=0) {
                if(tiles[memory.lostRegion].owner==owner) {
                    if(memory.recoveredSince<0)memory.recoveredSince=botHours;
                    if(memory.lostSince>=0 && memory.recoveredSince-memory.lostSince>=17520 && botHours-memory.recoveredSince>=8760)awardStrategicAchievement(22);
                }else memory.recoveredSince=-1;
            }
            memory.wasWar=war;memory.wasAllied=allied;
            if(capitals[owner]>=0 && tiles[capitals[owner]].owner==other) {
                memory.lostRegion=capitals[owner];if(memory.lostSince<0)memory.lostSince=botHours;
            }
            memory.fear=std::clamp(power(other)/std::max(1.,ownPower)*.4,0.,1.);
            if(war && (enemy<0 || power(other)>power(enemy)))enemy=other;
            if(!war && !strategicThreat(owner,other) && power(other)>strongest) {strongest=power(other);partner=other;}
            (void)ties;
        }
        for(const auto& [key,value]:bot.dependencies)if(key.first>=0 && key.first<int(land.size()) && land[key.first]>0 && botHours-value.observedHour<=720 && std::clamp(value.share,0.,1.)>dependence) {
            dependency=key.first;dependence=std::clamp(value.share,0.,1.);
        }
        for(auto& [other,memory]:brain.memories) {
            double current=0.;for(const auto& [key,value]:bot.dependencies)if(key.first==other && botHours-value.observedHour<=720)current=std::max(current,std::clamp(value.share,0.,1.));
            memory.peakDependency=std::max(memory.peakDependency,current);
            memory.dependency=std::clamp(current,0.,1.);
            if(diplomacy.relation(owner,other).embargoes.contains(other) && current<.2 && diplomacy.countries[owner].food>=.9 && diplomacy.countries[owner].goods>=.9) {
                if(memory.embargoSince<0)memory.embargoSince=botHours;
                if(owner==controlledCountry && memory.peakDependency>.6 && botHours-memory.embargoSince>=8760)awardStrategicAchievement(16);
            }else memory.embargoSince=-1;
        }
        std::vector<hoi5::StrategicCandidate> candidates;
        const auto add=[&](K kind,double score,int target=-1,int ally=-1) {
            const bool offensive=kind==K::limitedWar || kind==K::revenge || kind==K::secondFront || kind==K::betrayal;
            if(offensive && target>=0 && !neighbours.contains(target))return;
            const double opposing=target>=0?(offensive?botCoalitionPower(bot,target,owner):power(target)):0.;
            const double friendly=offensive && target>=0?botCoalitionPower(bot,owner,target):ownPower;
            const double militaryRisk=offensive?std::clamp(opposing/std::max(1.,friendly)-.7,0.,2.)*20.*(1.-personality[T::risk]):0.;
            double relationCost=0.;
            if(target>=0) {
                const auto& memory=brain.memories[target];
                if(offensive)relationCost=(memory.attachment+memory.gratitude)*personality[T::loyalty]*25.;
                if(humanProduction(target))score+=(offensive?personality.playerRivalry-personality.playerAffinity:personality.playerAffinity-personality.playerRivalry)*20.;
            }
            const double scarcityCost=offensive && profiles[owner].budget<5e6?20.:0.;
            const double utility=hoi5::strategicUtility(score,0.,0.,0.,scarcityCost,militaryRisk,relationCost,0.);
            candidates.push_back({kind,target,-1,ally,utility,score,scarcityCost,militaryRisk,relationCost});
        };
        const bool atWar=enemy>=0;
        const bool crisis=profiles[owner].budget<0 || diplomacy.countries[owner].support<.4;
        add(K::recovery,crisis?150.:15.);
        add(K::sovereignty,35.+30.*personality[T::autonomy]+dependence*20.,dependency);
        if(partner>=0) {
            const auto& memory=brain.memories[partner];
            add(K::tradeFriendship,32.+personality[T::cooperation]*25.+memory.attachment*15.,partner);
            if(strongest>ownPower*1.3)add(K::protector,35.+personality[T::survival]*35.,partner);
            if(sharedStrategicThreat(owner,partner))add(K::counterweight,55.+personality[T::cooperation]*20.,partner);
            if(memory.gratitude>.2 && botAtWar(partner))add(K::repayFriend,65.+personality[T::loyalty]*20.,partner);
        }
        if(dependency>=0 && dependence>.3) add(K::supplyInsurance,50.+dependence*25.,dependency);
        if(!atWar && !crisis)add(K::neutrality,35.+personality[T::survival]*20.-personality[T::expansion]*10.);
        for(int other=0;other<int(profiles.size());++other) {
            if(other==owner || !land[other])continue;
            const auto& memory=brain.memories[other];const bool allied=diplomacy.allied(owner,other);
            const bool hostile=diplomacy.hostile(owner,other);
            if(partner>=0 && other==partner && !allied && personality[T::cooperation]>.5)
                add(K::backupPartner,30.+memory.attachment*20.,other);
            if(!hostile && profiles[other].budget<0 && profiles[owner].budget>2e7 && personality[T::cooperation]>.5)
                add(K::investPartner,40.+personality[T::cooperation]*30.,other);
            if(allied && botAtWar(other) && !atWar) {
                if(power(other)<ownPower)add(K::rescueAlly,65.+memory.attachment*20.,other);
                if(personality[T::survival]>.7 && power(other)<ownPower*.4)
                    add(K::exitBeforeDisaster,60.+personality[T::survival]*20.-personality[T::loyalty]*30.,other);
            }
            if(!hostile && power(other)<ownPower*.6 && sharedStrategicThreat(owner,other))add(K::buffer,45.+personality[T::survival]*25.,other);
            if(sharedStrategicThreat(owner,other)) {
                add(K::jointDeterrence,50.+personality[T::cooperation]*30.,other);
                if(atWar && allied) {
                    add(K::twoFronts,55.+personality[T::aggression]*25.,enemy,other);
                    add(K::frontAndRear,50.+personality[T::cooperation]*25.,enemy,other);
                    add(K::commonWindow,50.+personality[T::patience]*25.,enemy,other);
                }
            }
            if(allied && memory.grievance>.4 && personality[T::loyalty]<.4 && partner>=0 && partner!=other)
                add(K::changeProtector,65.+memory.grievance*20.,other,partner);
            if(allied && neighbours.contains(other) && personality[T::loyalty]<.25 && personality[T::expansion]>.7 && ownPower>power(other)*1.5 && memory.grievance>.2)
                add(K::betrayal,55.+personality[T::expansion]*25.,other);
            if(allied && memory.grievance>.3 && atWar && profiles[owner].budget<5e6)
                add(K::refuseSacrifice,75.+personality[T::survival]*15.,other);
            if(memory.lostRegion>=0 && tiles[memory.lostRegion].owner==other && personality[T::grievance]>.5)
                add(K::revenge,45.+memory.grievance*30.+personality[T::grievance]*15.,other);
            if(other==dependency && dependence>.5 && personality[T::autonomy]>.6)
                add(K::independence,55.+personality[T::autonomy]*25.,other);
            if(!atWar && !hostile && !allied && neighbours.contains(other) && botAtWar(other) && personality[T::aggression]>.6 && ownPower>power(other)*1.3)
                add(K::secondFront,55.+personality[T::risk]*20.,other);
            if(!allied && !hostile && personality[T::loyalty]<.25 && personality[T::cooperation]>.7 && sharedStrategicThreat(owner,other))
                add(K::doubleGame,35.+personality[T::risk]*15.,other);
            if(!hostile && strategicThreat(owner,other) && other!=dependency && personality[T::aggression]>.5)
                add(K::embargo,45.+personality[T::aggression]*20.,other);
        }
        if(atWar) {
            add(K::logistics,65.+personality[T::patience]*15.,enemy);
            add(K::attrition,55.+personality[T::survival]*20.+(power(enemy)>ownPower?20.:0.),enemy);
            if(ownPower>power(enemy)*1.1)add(K::counterattack,75.+personality[T::aggression]*20.,enemy);
            if(hoi5::value(stockpiles[owner],"missile_launcher")>0 ||
                std::ranges::any_of(strategic.batteries,[&](const auto& battery){return battery.owner==owner && battery.health>0;}) ||
                std::ranges::any_of(air.wings,[&](const auto& wing){return wing.owner==owner && wing.readyCount()>0;}))
                add(K::militaryIndustryStrike,65.+personality[T::aggression]*20.,enemy);
            if(botDifficulty(owner)==3 && botCapitalThreatened(owner))add(K::lastReserve,110.,enemy);
            if(botDifficulty(owner)==3 && bot.hexAssignments.size()>=5 && personality[T::risk]>.5)
                add(K::diversion,70.+personality[T::risk]*20.,enemy);
            if(botCapitalThreatened(owner) && personality[T::risk]>.75 && hoi5::value(stockpiles[owner],"nuclear_warhead")>0)
                add(K::escalation,160.+personality[T::aggression]*20.,enemy);
            if(brain.lastNuclearAttackHour>=0 && botHours-brain.lastNuclearAttackHour<=8760 &&
                brain.nuclearAttacker>=0 && diplomacy.hostile(owner,brain.nuclearAttacker) && hoi5::value(stockpiles[owner],"nuclear_warhead")>0)
                add(K::escalation,180.+personality[T::grievance]*20.,brain.nuclearAttacker);
            if(personality[T::patience]>.6)add(K::rearmament,60.+personality[T::patience]*20.,enemy);
            if(crisis && memoryOfWarLoss(owner)>.25)add(K::doctrineChange,165.,enemy);
        } else if(bot.course.first==hoi5::BotCourse::warPreparation && bot.course.second>=0) {
            add(K::warChest,55.+personality[T::patience]*20.,bot.course.second);
            add(K::limitedWar,45.+personality[T::aggression]*30.+personality[T::risk]*10.,bot.course.second);
            for(int other=0;other<int(profiles.size());++other)if(other!=owner && other!=bot.course.second && land[other] && sharedStrategicThreat(owner,other)) {
                add(K::commonWindow,60.+personality[T::cooperation]*25.,bot.course.second,other);
                add(K::twoFronts,55.+personality[T::aggression]*25.,bot.course.second,other);
            }
        }
        if(strategicDecisionObserver)strategicDecisionObserver(owner,candidates);
        const auto selected=std::ranges::max_element(candidates,{},&hoi5::StrategicCandidate::score);
        auto& plan=brain.plan;
        plan.moneyReserved=std::min(plan.moneyReserved,std::max(0.,profiles[owner].budget*.1));
        const bool wasActive=plan.id && plan.active();
        const bool holdingLimitedObjective=botCapturedLimitedObjective(owner,plan.target)>=0;
        if(plan.id && plan.active()) {
            if(plan.target>=0 && (plan.target>=int(land.size()) || !land[plan.target])) {
                const bool achieved=plan.region>=0 && tiles[plan.region].owner==owner;
                finishStrategicPlan(owner,achieved?P::succeeded:P::cancelled,achieved?R::achieved:R::conditionsLost);
            }
            else if(plan.kind==K::limitedWar && plan.target>=0 && plan.region>=0 &&
                    plan.region<int(tiles.size()) && tiles[plan.region].owner==owner && !holdingLimitedObjective)
                finishStrategicPlan(owner,P::succeeded,R::achieved);
            else if(!holdingLimitedObjective && botHours>=plan.deadline)
                finishStrategicPlan(owner,plan.progress>=1.?P::succeeded:P::failed,R::deadline);
            else if(!holdingLimitedObjective && crisis && plan.kind!=K::recovery && plan.kind!=K::doctrineChange && plan.kind!=K::lastReserve && plan.kind!=K::escalation) {
                if(plan.kind==K::embargo && plan.target>=0 && diplomacy.relation(owner,plan.target).embargoes.contains(owner) &&
                    strategicDiplomaticAction(owner,plan.target,A::embargo) && plan.target==controlledCountry && strategyCampaign.sanctionInitiator==owner && strategyCampaign.sanctionPeak>=2)
                    awardStrategicAchievement(17);
                finishStrategicPlan(owner,P::cancelled,R::emergency);
            }
            else if(!(plan.kind==K::limitedWar && plan.region>=0 && plan.target>=0 &&
                      diplomacy.hostile(owner,plan.target)) && botHours-plan.created>=720 &&
                    selected!=candidates.end() && hoi5::strategicMaySwitch(plan.score,selected->score))
                finishStrategicPlan(owner,P::cancelled,R::conditionsLost);
        }
        if(wasActive && !plan.active() && !atWar && !crisis && !botCapitalThreatened(owner))return;
        if(!plan.id || !plan.active()) {
            if(selected==candidates.end())return;
            plan={};plan.id=brain.nextPlanId++;plan.kind=selected->kind;plan.target=selected->target;plan.partner=selected->partner;
            plan.created=plan.phaseSince=botHours;plan.reviewAt=botHours+168;plan.deadline=botHours+4320;
            plan.initialLand=land[owner];plan.initialPower=ownPower;plan.initialBudget=profiles[owner].budget;plan.score=selected->score;plan.phase=P::preparing;
            if(owner<int(research.size()))plan.initialResearchCount=int(research[owner].completed.size());
            for(const auto& unit:divisions)if(unit.owner==owner && unit.combat.strength>0)
                for(const auto& [family,equipment]:unit.vehicleEquipment)for(const auto& [model,count]:equipment.models)if(model>0)plan.initialModernEquipment+=count;
            if(plan.target>=0) {
                plan.initialTargetPower=power(plan.target);plan.initialTargetBudget=profiles[plan.target].budget;
                if(plan.kind==K::limitedWar)plan.region=botLimitedWarOpportunity(bot,plan.target).tile;
                else for(const auto& region:bot.regions)for(int tile:region.borders)for(int next:botGeography.adjacent(tile))
                    if(tiles[next].owner==plan.target && !airDefenseWater(next) && (plan.region<0 || next<plan.region))plan.region=next;
                if(plan.kind==K::revenge && brain.memories[plan.target].lostRegion>=0)plan.region=brain.memories[plan.target].lostRegion;
            }
            plan.reason=R::selected;plan.moneyReserved=std::min(std::max(0.,profiles[owner].budget*.1),5e6);
            ++brain.selected[std::size_t(plan.kind)];
            brain.supportingPlans={};
            const auto support=[&](int slot,K kind,int target) {
                auto& auxiliary=brain.supportingPlans[slot];auxiliary.id=brain.nextPlanId++;auxiliary.kind=kind;auxiliary.target=target;
                auxiliary.phase=P::preparing;auxiliary.created=botHours;auxiliary.deadline=plan.deadline;auxiliary.moneyReserved=plan.moneyReserved*.5;
                ++brain.selected[std::size_t(kind)];
                strategyCampaign.record({botHours,owner,target,auxiliary.id,400+int(kind),R::selected,0.});
            };
            if(atWar || bot.course.first==hoi5::BotCourse::warPreparation) {
                if(plan.kind!=K::logistics)support(0,K::logistics,plan.target);
                if(plan.kind!=K::warChest)support(1,K::warChest,plan.target);
            }else {
                if(dependency>=0 && plan.kind!=K::supplyInsurance)support(0,K::supplyInsurance,dependency);
                if(partner>=0 && partner!=plan.target)support(1,K::backupPartner,partner);
            }
            strategyCampaign.record({botHours,owner,plan.target,plan.id,int(plan.kind),R::selected,plan.score});
        }
        updateSupportingStrategicPlans(bot);
        bot.aggression=.15+.75*personality[T::aggression];
        for(auto& bias:bot.courseBias)bias=0.;
        switch(plan.kind) {
        case K::protector:case K::counterweight:case K::tradeFriendship:case K::backupPartner:case K::jointDeterrence:
            if(plan.target>=0) {
                if(diplomacy.allied(owner,plan.target))plan.progress=1.;
                else {
                    if(plan.kind==K::counterweight || plan.kind==K::jointDeterrence)
                        for(int threat=0;threat<int(profiles.size());++threat)
                            if(threat!=owner && threat!=plan.target && strategicThreat(owner,threat) && strategicThreat(plan.target,threat)) {
                                proposeStrategicCooperation(owner,plan.target,threat);break;
                            }
                    const auto action=diplomacy.relation(owner,plan.target).treaties.contains(A::trade)?A::alliance:A::trade;
                    strategicDiplomaticAction(owner,plan.target,action);
                }
            }break;
        case K::repayFriend:case K::investPartner:case K::rescueAlly:case K::buffer:
            if(plan.target>=0 && profiles[owner].budget>1e7 && plan.progress<.5) {
                const double amount=std::min(1e6,profiles[owner].budget*.025);
                if(strategicDiplomaticAction(owner,plan.target,A::aid,amount))plan.progress=plan.kind==K::investPartner?1.:.5;
            }
            if(plan.target>=0 && plan.progress>=.5 && botHours-plan.created>=720 && land[plan.target]>0 && !botCapitalThreatened(plan.target))plan.progress=1.;
            break;
        case K::supplyInsurance:case K::sovereignty:case K::independence:
            bot.nextEconomy=std::min(bot.nextEconomy,double(botHours));
            bot.courseBias[std::size_t(hoi5::BotCourse::development)]=15.;
            if(plan.kind==K::supplyInsurance) {
                const int alternative=alternativeStrategicSupplier(bot,plan.target);
                if(alternative>=0)strategicDiplomaticAction(owner,alternative,A::trade);
                double current=0.;for(const auto& [key,value]:bot.dependencies)if(key.first==plan.target)current=std::max(current,value.share);
                plan.progress=current<.2 && diplomacy.countries[owner].food>=.9 && diplomacy.countries[owner].goods>=.9?1.:0.;
            }else plan.progress=dependence<.2 && diplomacy.countries[owner].food>=.9 && diplomacy.countries[owner].goods>=.9?1.:std::clamp(1.-dependence,0.,.9);
            break;
        case K::recovery:
            bot.courseBias[std::size_t(hoi5::BotCourse::recovery)]=25.;
            if(crisis) {
                if(enemy>=0)strategicDiplomaticAction(owner,enemy,A::peace);
                if(partner>=0 && profiles[partner].budget>2e7 && brain.personality[T::cooperation]>.3)
                    strategicDiplomaticAction(owner,partner,A::requestLoan,std::min(5e6,std::max(1e6,-profiles[owner].budget)));
                bot.nextFiscalReview=std::min(bot.nextFiscalReview,botHours);
            }
            if(!crisis && botHours-plan.created>=720)plan.progress=1.;break;
        case K::exitBeforeDisaster:case K::refuseSacrifice:case K::changeProtector:
            if(plan.kind==K::changeProtector && plan.partner>=0 && !diplomacy.allied(owner,plan.partner))
                strategicDiplomaticAction(owner,plan.partner,A::alliance);
            else if(plan.target>=0 && (!diplomacy.allied(owner,plan.target) || strategicDiplomaticAction(owner,plan.target,A::leaveAlliance)))plan.progress=1.;
            break;
        case K::betrayal:
            if(plan.target>=0) {
                if(diplomacy.allied(owner,plan.target)) {
                    if(botHours-plan.created>=720)strategicDiplomaticAction(owner,plan.target,A::leaveAlliance);
                } else if(!diplomacy.hostile(owner,plan.target)) {
                    strategicDiplomaticAction(owner,plan.target,A::breakTreaties);
                    strategicDiplomaticAction(owner,plan.target,A::justify);
                    bot.course={hoi5::BotCourse::warPreparation,plan.target};
                }else if(land[owner]>plan.initialLand)plan.progress=1.;
            }break;
        case K::embargo:
            if(plan.target>=0 && !diplomacy.relation(owner,plan.target).embargoes.contains(owner))
                strategicDiplomaticAction(owner,plan.target,A::embargo);
            if(profiles[owner].budget<0 || (plan.initialBudget>0 && profiles[owner].budget<plan.initialBudget*.5 && taxedTreasury(owner).balance()+bot.tradeBalance<0)) {
                if(plan.target>=0 && diplomacy.relation(owner,plan.target).embargoes.contains(owner) && strategicDiplomaticAction(owner,plan.target,A::embargo)) {
                    if(plan.target==controlledCountry && strategyCampaign.sanctionInitiator==owner && strategyCampaign.sanctionPeak>=2)awardStrategicAchievement(17);
                    finishStrategicPlan(owner,P::failed,R::unaffordable);return;
                }
            }
            if(plan.target>=0 && botHours-plan.created>=720 &&
                ((plan.initialTargetBudget>0 && profiles[plan.target].budget<plan.initialTargetBudget*.5) || diplomacy.countries[plan.target].food<.8 || diplomacy.countries[plan.target].goods<.8))plan.progress=1.;
            break;
        case K::neutrality:
            bot.courseBias[std::size_t(hoi5::BotCourse::development)]=15.;
            if(!atWar && botHours-plan.created>=2160)plan.progress=1.;break;
        case K::twoFronts:case K::frontAndRear:case K::commonWindow:
            proposeStrategicCooperation(owner,plan.partner,plan.target);
            if(plan.partner>=0 && diplomacy.hostile(plan.partner,plan.target)) {
                if(plan.kind==K::frontAndRear)supportBotCoalition(bot);
                if(land[owner]>plan.initialLand)plan.progress=1.;
            }break;
        case K::diversion:
            bot.nextFrontPlan=std::min(bot.nextFrontPlan,botHours);
            if(bot.frontPlan.enemy>=0)plan.phase=P::executing;
            if(land[owner]>plan.initialLand)plan.progress=1.;break;
        case K::doctrineChange:
            bot.course={hoi5::BotCourse::recovery,-1};bot.nextEconomy=botHours;
            bot.nextSupplyPlan=bot.nextDefensePlan=botHours;
            if(!crisis)plan.progress=1.;break;
        case K::doubleGame:
            if(plan.target>=0 && !atWar) {
                strategicDiplomaticAction(owner,plan.target,A::trade);
                for(int rival=0;rival<int(profiles.size());++rival)if(rival!=owner && diplomacy.hostile(plan.target,rival) && !diplomacy.hostile(owner,rival)) {
                    strategicDiplomaticAction(owner,rival,A::trade);
                    const auto [flows,hours]=botLedger.rates(owner,botHours);
                    bool first=false,second=false;
                    for(const auto& [key,amount]:flows)if(amount>0 && (std::get<0>(key)==hoi5::FlowKind::import || std::get<0>(key)==hoi5::FlowKind::export_)) {
                        first|=std::get<2>(key)==plan.target;second|=std::get<2>(key)==rival;
                    }
                    if(hours>0 && first && second)plan.progress=1.;
                }
            }break;
        case K::logistics: {
            bot.nextSupplyPlan=bot.nextDefensePlan=botHours;
            double supplied=0.;int count=0;
            for(const auto& unit:divisions)if(unit.owner==owner && unit.combat.strength>0){supplied+=unit.lastSupplyRatio;++count;}
            plan.progress=count>0 && supplied/count>=.75 && botHours-plan.created>=168?1.:0.;break;
        }
        case K::attrition:
            bot.nextSupplyPlan=bot.nextDefensePlan=botHours;
            bot.courseBias[std::size_t(hoi5::BotCourse::defense)]=15.;
            plan.progress=botHours-plan.created>=1440 && land[owner]>=plan.initialLand?1.:0.;break;
        case K::limitedWar:case K::counterattack:case K::revenge:case K::secondFront:
            bot.courseBias[std::size_t(hoi5::BotCourse::warPreparation)]=20.;
            if(plan.target>=0 && !atWar && !(plan.kind==K::limitedWar && plan.region>=0 &&
                tiles[plan.region].owner==owner))strategicDiplomaticAction(owner,plan.target,A::justify);
            if(plan.kind==K::limitedWar && plan.region>=0 && tiles[plan.region].owner==owner) {
                plan.progress=diplomacy.hostile(owner,plan.target)?.75:1.;
            } else plan.progress=plan.region>=0 && tiles[plan.region].owner==owner?1.:0.;
            break;
        case K::warChest:
            plan.progress=profiles[owner].budget>=std::max(1e7,plan.moneyReserved*3.)?1.:0.;break;
        case K::rearmament: {
            double modern=0.;
            for(const auto& unit:divisions)if(unit.owner==owner && unit.combat.strength>0)
                for(const auto& [family,equipment]:unit.vehicleEquipment)for(const auto& [model,count]:equipment.models)if(model>0)modern+=count;
            plan.progress=owner<int(research.size()) && int(research[owner].completed.size())>plan.initialResearchCount && modern>plan.initialModernEquipment?1.:0.;
            break;
        }
        case K::militaryIndustryStrike:case K::escalation:
            planBotStrategicStrike(bot);
            plan.progress=std::ranges::any_of(strategic.strikes,[&](const auto& strike){return strike.order.owner==owner && strike.created>=plan.created && strike.result==hoi5::StrikeResult::success &&
                (plan.kind!=K::escalation || strike.order.nuclear) && std::ranges::any_of(strike.order.targets,[&](int tile){return tile>=0 && tile<int(tiles.size()) && tiles[tile].owner==plan.target;});})?1.:0.;break;
        case K::lastReserve:
            if(botEmergencySupport(bot))plan.progress=1.;break;
        default:break;
        }
        if(plan.phase==P::preparing && botHours-plan.created>=168) {plan.phase=P::executing;plan.phaseSince=botHours;}
        if(plan.progress>=1.)finishStrategicPlan(owner,P::succeeded,R::achieved);
    }

    double memoryOfWarLoss(int owner) const {
        double result=0.;
        for(const auto& [pair,relation]:diplomacy.relations)if(pair.first==owner || pair.second==owner)
            result=std::max(result,relation.crisis/100.);
        return result;
    }
