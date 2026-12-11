#define HOI5_SIMULATION_DRIVER
#include "../main.cpp"

namespace {
std::string csvText(std::string text) {
    std::string result="\"";for(char c:text){if(c=='\"')result+='\"';result+=c;}return result+'\"';
}
double fightingPower(const World& world,int owner) {
    double result=0.;for(const auto& unit:world.divisions)if(unit.owner==owner && unit.combat.strength>0)
        result+=World::botMilitaryVector(unit)[hoi5::attack];
    return result;
}
std::vector<int> mixedStarts(int size) {
    constexpr std::array<std::pair<int,int>,14> sites{{{50,92},{50,50},{15,15},{85,85},{15,85},{85,15},{15,50},{85,50},
        {38,50},{62,50},{44,40},{56,40},{44,60},{56,60}}};
    std::vector<int> result;for(auto [q,r]:sites)result.push_back((r*size/100)*size+q*size/100);return result;
}
void grantStrikeTools(World& world,int owner) {
    std::function<void(const std::string&)> finish=[&](const std::string& id) {
        if(world.research[owner].completed.contains(id))return;
        if(const auto* technology=hoi5::researchTechnology(id)) {
            for(const auto& parent:technology->prerequisites)finish(parent);
            world.research[owner].completed.insert(id);
        }
    };
    finish("cruise1");
    world.stockpiles[owner]["missile_launcher"]+=2;
    world.stockpiles[owner]["tactical_cruise_missile"]+=24;
    world.stockpiles[owner]["refined_fuel"]+=30000;
    world.rebuildEconomy();
}
int injectMixedShock(World& world,const std::string& scenario,std::ostream& log) {
    constexpr int target=1;
    if(scenario=="control")return -1;
    const auto alive=[&](int owner){return std::ranges::any_of(world.tiles,[&](const auto& t){return t.owner==owner && !t.water;});};
    const auto forceWar=[&](int attacker,int defender,int ally=-1) {
        if(!alive(attacker) || !alive(defender))throw std::runtime_error("Cannot inject war involving an eliminated country");
        auto& relation=world.diplomacy.relation(attacker,defender);
        if(relation.war){log<<world.botHours/24<<",already_at_war,"<<attacker<<','<<defender<<",0\n";return;}
        relation.war=true;relation.warStarted=world.diplomacy.day;relation.truceUntil=0;relation.treaties.clear();
        relation.initialLand={0,0};
        for(const auto& tile:world.tiles)if(!tile.water && (tile.owner==attacker || tile.owner==defender))++relation.initialLand[tile.owner>std::min(attacker,defender)];
        world.recordBotWarMotive(attacker,defender,false,ally>=0?2:5,ally);
        world.strategyCampaign.brains[attacker].nextReview=world.strategyCampaign.brains[defender].nextReview=world.botHours;
        for(auto& bot:world.supplyBots)if(bot.owner==attacker || bot.owner==defender){bot.urgent=true;bot.nextDaily=bot.nextDiplomacy=bot.nextMicro=world.botHours;}
        log<<world.botHours/24<<",forced_war,"<<attacker<<','<<defender<<",0\n";
    };
    if(scenario=="coalition") {
        std::vector<int> members;
        for(int owner=8;owner<=13;++owner)if(alive(owner))members.push_back(owner);
            else log<<world.botHours/24<<",unavailable_country,"<<owner<<",0,0\n";
        if(members.size()<2)throw std::runtime_error("Not enough living coalition participants");
        for(int a:members)for(int b:members)if(a<b) {
            auto& relation=world.diplomacy.relation(a,b);relation.war=false;
            relation.treaties.insert(hoi5::ForeignAction::alliance);relation.treaties.insert(hoi5::ForeignAction::nonaggression);
        }
        for(std::size_t i=0;i<members.size();++i)forceWar(members[i],target,members[(i+1)%members.size()]);
        return members.front();
    }
    int enemy=-1,best=world.size*4;
    for(int id=11;id<=13;++id)if(std::ranges::any_of(world.tiles,[&](const auto& t){return !t.water && t.owner==id;})) {
        int distance=world.size*4;
        for(int tile=0;tile<int(world.tiles.size());++tile)if(world.tiles[tile].owner==id)
            distance=std::min(distance,hoi5::supplyHexDistance(tile,world.capitals[target],world.size));
        if(distance<best){best=distance;enemy=id;}
    }
    if(enemy<0)throw std::runtime_error("No living Easy opponent at intervention; scenario invalid");
    world.profiles[enemy].budget+=250e6;
    int warehouses=0;
    for(int tile=0;tile<int(world.tiles.size()) && warehouses<3;++tile)if(world.tiles[tile].owner==enemy && !world.airDefenseWater(tile)) {
        const int spec=int(std::ranges::find(hoi5::constructionSpecs,hoi5::warehouse,&hoi5::ConstructionSpec::building)-std::begin(hoi5::constructionSpecs));
        auto& building=world.tiles[tile].buildings[hoi5::warehouse];
        if(hoi5::Construction::placementBlock(world.tiles,world.size,enemy,tile,spec,building.area).empty()) {
            building.area=std::min(1.,building.area+.4);building.health=1.;++warehouses;
        }
    }
    world.rebuildEconomy();
    for(auto key:{"food","consumer_goods","construction_goods","steel","chemicals","refined_fuel","machinery","electronics",
        "advanced_electronics","high_speed_electronics","composite_materials","iron_ore","coal","natural_gas","rare_earth_metals",
        "small_arms_ammo","field_supplies","tank","old_ifv","tank_ammo","light_artillery_ammo"}) {
        const double before=hoi5::value(world.stockpiles[enemy],key);
        world.stockpiles[enemy][key]+=std::string_view(key)=="food"?500000.:std::string_view(key)=="refined_fuel"?100000.:25000.;
        log<<world.botHours/24<<",resource_grant,"<<enemy<<','<<csvText(key)<<','<<hoi5::value(world.stockpiles[enemy],key)-before<<'\n';
    }
    hoi5::enforceStorageCapacity(world.stockpiles[enemy],world.capacities[enemy]);
    int site=world.capitals[enemy],distance=world.size*4;
    for(int tile=0;tile<int(world.tiles.size());++tile)if(world.tiles[tile].owner==enemy && !world.airDefenseWater(tile)) {
        const int d=hoi5::supplyHexDistance(tile,world.capitals[target],world.size);if(d<distance){distance=d;site=tile;}
    }
    for(int i=0;i<12;++i) {
        Division unit;unit.owner=enemy;unit.q=site%world.size;unit.r=site/world.size;
        unit.design=&hoi5::divisionTemplates[i%2];unit.combat=unit.design->combat;unit.supplies=unit.design->capacity;
        unit.manpower=unit.design->manpower;unit.speed=unit.design->speed;unit.organization=unit.maxOrganization=unit.design->organization;
        unit.lastSupplyRatio=1.;world.divisions.push_back(unit);
    }
    log<<world.botHours/24<<",cash_grant,"<<enemy<<",0,250000000\n";
    log<<world.botHours/24<<",division_grant,"<<enemy<<','<<site<<",12\n";
    log<<world.botHours/24<<",warehouse_sites,"<<enemy<<",0,"<<warehouses<<'\n';
    forceWar(enemy,target);
    if(scenario=="strike-tools") {grantStrikeTools(world,target);log<<world.botHours/24<<",conventional_strike_tools,"<<target<<",0,24\n";}
    world.rebuildEconomy();return enemy;
}
}

int main(int argc,char** argv) try {
    if(argc<4)throw std::runtime_error("Usage: mixed_ai_campaign control|coalition|boosted|strike-tools days output [seed] [shock_day] [size] [base_save]");
    const std::string scenario=argv[1];const int days=std::stoi(argv[2]),shockDay=argc>5?std::stoi(argv[5]):1095,size=argc>6?std::stoi(argv[6]):100;
    const unsigned seed=argc>4?unsigned(std::stoul(argv[4])):918273;
    if(days<1 || days>3650 || shockDay<0 || size<50 || size>150 ||
        (scenario!="control" && scenario!="coalition" && scenario!="boosted" && scenario!="strike-tools"))return 2;
    const std::filesystem::path output=argv[3];std::filesystem::create_directories(output);
    const auto resources=std::filesystem::absolute(argv[0]).parent_path();hoi5::loadCountryNames(resources/"data");
    hoi5::SimulationClock clock;World world;
    if(argc>7)world=hoi5::save::readGame(argv[7],clock);
    else {
        world=generateWorld(size,14,seed,1,mixedStarts(size));
        for(int id=1;id<=13;++id)world.lobbyDifficulty[id]=id<=3?3:id<=7?2:id<=10?1:0;
        world.startBots(seed);world.ensureStrategicBrains();
    }
    if(world.size!=size || clock.elapsedHours>=days*24)throw std::runtime_error("Invalid base-save campaign time/map");
    std::ofstream countries(output/"countries.csv"),decisions(output/"decisions.csv"),events(output/"events.csv"),
        units(output/"units.csv"),battles(output/"battles.csv"),strikes(output/"strikes.csv"),interventions(output/"interventions.csv"),
        progress(output/"progress.csv"),reasons(output/"reasons.csv"),manifest(output/"manifest.csv"),
        pairLosses(output/"pair-losses.csv"),opportunities(output/"strike-opportunities.csv"),strikeTargets(output/"strike-targets.csv");
    countries<<"day,country,difficulty,land,population,budget,food,goods,divisions,power,mean_supply,moving,fighting,people_lost,divisions_lost,equipment_lost,production_power,idle_power,technologies,military_technologies,models,model_output,main_strategy,strategy_phase,strategy_target,strategy_score,emergency_uses,emergency_money,strikes,nuclear_strikes,completed_projects,war_enemies,contacts_with_impossible\n";
    decisions<<"hour,owner,difficulty,kind,target,base_score,fiscal_penalty,military_risk,loyalty_cost,utility,current_kind,current_score,current_age,own_actual_power,target_actual_power,own_estimated_power,target_estimated_power,budget,support,food,goods,launch_rule,own_report_age,target_report_age\n";
    events<<"hour,owner,target,plan,kind,reason,amount\n";
    units<<"day,unit,owner,difficulty,tile,strength,organization,supply,route_end,battle,retreating,manpower,attacking,ammo_infantry,ammo_heavy,ammo_top,front_post,army\n";
    battles<<"day,event,tile,attacker,defender,attackers,defenders,advance,winner,strength_damage_a,strength_damage_d\n";
    strikes<<"day,event,id,owner,weapon,origin,targets,target_countries,target_industry_before,phase,result,launched,intercepted,arrived,building_damage,troop_losses,civilian_losses,reason\n";
    strikeTargets<<"day,strike,event,tile,owner,building,area,health,resource,local_output,national_output,share_of_national_output\n";
    interventions<<"day,kind,country,detail,amount\n";progress<<"day,seconds,countries,divisions,models\n";
    reasons<<"day,owner,text\n";manifest<<"country,difficulty,capital\n";
    pairLosses<<"day,owner,enemy,war,people_lost,divisions_lost,equipment_lost\n";
    opportunities<<"day,owner,missiles,launchers,batteries,legal_ground_targets,best_legal_target,best_target_score,best_target_industry,best_target_supply_depot\n";
    countries<<std::setprecision(12);decisions<<std::setprecision(12);strikes<<std::setprecision(12);
    for(int id=0;id<14;++id)manifest<<id<<','<<world.botDifficulty(id)<<','<<world.capitals[id]<<'\n';
    world.strategicDecisionObserver=[&](int owner,const auto& candidates) {
        if(world.botDifficulty(owner)<2)return;
        const auto bot=std::ranges::find(world.supplyBots,owner,&hoi5::BotSupplyState::owner);if(bot==world.supplyBots.end())return;
        const auto& plan=world.strategyCampaign.brains[owner].plan;
        const auto age=[&](int country){const auto report=bot->militaryReports.find(country);return report==bot->militaryReports.end()?-1:world.botHours-report->second.divisions[hoi5::attack].observedHour;};
        for(const auto& c:candidates)decisions<<world.botHours<<','<<owner<<','<<world.botDifficulty(owner)<<','<<int(c.kind)<<','<<c.target<<','<<c.baseScore<<','
            <<c.scarcityCost<<','<<c.militaryRisk<<','<<c.relationCost<<','<<c.score<<','<<int(plan.kind)<<','<<plan.score<<','<<world.botHours-plan.created<<','
            <<fightingPower(world,owner)<<','<<(c.target>=0?fightingPower(world,c.target):0.)<<','<<world.botEstimatedAttack(*bot,owner)<<','
            <<(c.target>=0?world.botEstimatedAttack(*bot,c.target):0.)<<','<<world.profiles[owner].budget<<','<<world.diplomacy.countries[owner].support<<','
            <<world.diplomacy.countries[owner].food<<','<<world.diplomacy.countries[owner].goods<<','<<csvText(std::string(hoi5::strategicRules[std::size_t(c.kind)].launch))<<','<<age(owner)<<','<<age(c.target)<<'\n';
    };
    world.battleDecisionObserver=[&](std::string_view event,int tile,const hoi5::Battle& battle,int winner) {
        battles<<world.botHours/24<<','<<event<<','<<tile<<','<<battle.attacker<<','<<battle.defender<<','<<battle.attackers.size()<<','<<battle.defenders.size()<<','<<battle.advance<<','<<winner<<','<<battle.strengthDamage[0]<<','<<battle.strengthDamage[1]<<'\n';
    };
    const auto start=std::chrono::steady_clock::now();
    std::map<int,int> previousStrikePhase;
    int lastEventHour=-1;std::set<std::tuple<int,int,int,int,int,double>> eventKeys;
    bool firstReport=true;
    const auto report=[&](int day) {
        exportBotAdaptation(world,output/"adaptation.csv",day,firstReport);
        world.exportFinanceAudit(output/"finance.csv",day,firstReport);firstReport=false;
        for(int owner=0;owner<int(world.profiles.size());++owner) {
            int land=0,live=0,moving=0,fighting=0,military=0,enemies=0,contacts=0;double supply=0,modelOutput=0;hoi5::WarLosses losses;
            for(int tile=0;tile<int(world.tiles.size());++tile)if(world.tiles[tile].owner==owner && !world.tiles[tile].water){++land;
                if(owner!=1)for(int adjacent:world.botGeography.adjacent(tile))if(world.tiles[adjacent].owner==1){++contacts;break;}}
            for(const auto& unit:world.divisions)if(unit.owner==owner && unit.combat.strength>0){++live;supply+=unit.lastSupplyRatio;moving+=!unit.route.empty();fighting+=unit.battle>=0;}
            for(const auto& [pair,relation]:world.diplomacy.relations)if(pair.first==owner || pair.second==owner) {
                enemies+=relation.war;const auto& l=relation.warLosses[owner>pair.first];losses.people+=l.people;losses.divisions+=l.divisions;losses.equipmentValue+=l.equipmentValue;
                pairLosses<<day<<','<<owner<<','<<(owner==pair.first?pair.second:pair.first)<<','<<relation.war<<','<<l.people<<','<<l.divisions<<','<<l.equipmentValue<<'\n';}
            for(const auto& id:world.research[owner].completed)if(auto t=hoi5::researchTechnology(id);t && t->group==hoi5::ResearchGroup::military)++military;
            for(const auto& line:world.vehicleCountries[owner].lines)modelOutput+=line.actual*120.;
            const auto& brain=world.strategyCampaign.brains[owner];
            countries<<day<<','<<owner<<','<<world.botDifficulty(owner)<<','<<land<<','<<world.profiles[owner].population<<','<<world.profiles[owner].budget<<','
                <<world.diplomacy.countries[owner].food<<','<<world.diplomacy.countries[owner].goods<<','<<live<<','<<fightingPower(world,owner)<<','<<(live?supply/live:0.)<<','
                <<moving<<','<<fighting<<','<<losses.people<<','<<losses.divisions<<','<<losses.equipmentValue<<','<<world.production[owner].totalPower<<','<<world.production[owner].unusedPower<<','
                <<world.research[owner].completed.size()<<','<<military<<','<<world.vehicleCountries[owner].owned.size()<<','<<modelOutput<<','<<int(brain.plan.kind)<<','<<int(brain.plan.phase)<<','
                <<brain.plan.target<<','<<brain.plan.score<<','<<brain.emergencyUses<<','<<brain.emergencyMoney<<','<<brain.strikes<<','<<brain.nuclearStrikes<<','
                <<(owner<int(world.completedEconomyProjects.size())?world.completedEconomyProjects[owner]:0)<<','<<enemies<<','<<contacts<<'\n';
            if(world.botDifficulty(owner)>=2)for(const auto& reason:world.botWarReasonLines(owner))reasons<<day<<','<<owner<<','<<csvText(reason)<<'\n';
            if(world.botDifficulty(owner)>=2) {
                double missiles=0.;int batteries=0,legal=0,best=-1;double bestScore=-1.;
                for(int weapon:hoi5::strategicWeapons)if(weapon!=7)missiles+=hoi5::value(world.stockpiles[owner],hoi5::munitions[weapon].key);
                std::vector<int> targets;for(int tile=0;tile<int(world.tiles.size());++tile)
                    if(world.tiles[tile].owner>=0 && world.diplomacy.hostile(owner,world.tiles[tile].owner))targets.push_back(tile);
                hoi5::AirWing probe{owner,world.capitals[owner],5,1};probe.targetPriorities={"supply_infrastructure","industry","bases","air_defense","missile_launcher"};
                for(const auto& battery:world.strategic.batteries)if(battery.owner==owner && battery.health>0) {
                    ++batteries;
                    for(int target:targets)for(int weapon:hoi5::strategicWeapons)if(weapon!=7 && hoi5::value(world.stockpiles[owner],hoi5::munitions[weapon].key)>=1.) {
                        hoi5::StrategicOrder order;order.owner=owner;order.source=battery.id;order.origin=battery.tile;order.weapon=weapon;order.targets={target};
                        order.categories=(1u<<0)|(1u<<1)|(1u<<4)|(1u<<5)|(1u<<7)|(1u<<8);
                        if(!world.strategicOrderError(order).empty())continue;++legal;
                        const double score=world.strategicTileScore(probe,target,true).first;
                        if(score>bestScore){bestScore=score;best=target;}
                    }
                }
                const double industry=best>=0?world.tiles[best].buildings[hoi5::industry].area*world.tiles[best].buildings[hoi5::industry].health:0.;
                const double supplyDepot=best>=0?world.tiles[best].buildings[hoi5::supplyDepot].area*world.tiles[best].buildings[hoi5::supplyDepot].health:0.;
                opportunities<<day<<','<<owner<<','<<missiles<<','<<hoi5::value(world.stockpiles[owner],"missile_launcher")<<','<<batteries<<','<<legal<<','<<best<<','<<bestScore<<','<<industry<<','<<supplyDepot<<'\n';
            }
        }
        progress<<day<<','<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<','<<world.profiles.size()<<','<<world.divisions.size()<<','<<world.vehicleModels.recipes.size()<<'\n';
        countries.flush();progress.flush();decisions.flush();events.flush();strikes.flush();reasons.flush();
        battles.flush();pairLosses.flush();units.flush();opportunities.flush();strikeTargets.flush();
    };
    world.checkpointFinance(hoi5::FinanceKind::other);report(clock.elapsedHours/24);
    bool injected=false;
    for(int hour=clock.elapsedHours+6;hour<=days*24;hour+=6) {
        if(!injected && clock.elapsedHours>=shockDay*24) {
            if(argc>7)std::filesystem::copy_file(argv[7],output/"before-shock.h5save");
            else hoi5::save::writeGame(output/"before-shock.h5save",world,clock);
            injectMixedShock(world,scenario,interventions);injected=true;interventions.flush();
            hoi5::save::writeGame(output/"after-shock.h5save",world,clock);
        }
        const auto rotation=hour>=clock.nextMarketExecutionHour()?std::optional{clock.marketTickCount+1}:std::nullopt;
        world.advance(6,nullptr,rotation);clock.resumeAtHour(hour);
        const int day=hour/24;
        for(auto it=world.strategyCampaign.events.rbegin();it!=world.strategyCampaign.events.rend();++it) {
            const auto& e=*it;if(e.hour<lastEventHour)break;
            const auto key=std::tuple{e.hour,e.owner,e.target,e.plan,e.kind,e.amount};
            if(eventKeys.insert(key).second)events<<e.hour<<','<<e.owner<<','<<e.target<<','<<e.plan<<','<<e.kind<<','<<int(e.reason)<<','<<e.amount<<'\n';
        }
        if(!world.strategyCampaign.events.empty())lastEventHour=world.strategyCampaign.events.back().hour;
        std::erase_if(eventKeys,[&](const auto& key){return std::get<0>(key)<lastEventHour;});
        for(const auto& [tile,battle]:world.battles)if(hour%24==0)
            battles<<day<<",active,"<<tile<<','<<battle.attacker<<','<<battle.defender<<','<<battle.attackers.size()<<','<<battle.defenders.size()<<','<<battle.advance<<",-1,"<<battle.strengthDamage[0]<<','<<battle.strengthDamage[1]<<'\n';
        for(const auto& strike:world.strategic.strikes)if(!previousStrikePhase.contains(strike.id) || previousStrikePhase[strike.id]!=int(strike.phase)) {
            std::string targets,owners;double industry=0.;for(int tile:strike.order.targets){targets+=std::to_string(tile)+" ";owners+=std::to_string(world.tiles[tile].owner)+" ";const auto& b=world.tiles[tile].buildings[hoi5::industry];industry+=b.area*b.health;}
            for(int tile:strike.order.targets) {
                const int owner=world.tiles[tile].owner;if(owner<0)continue;
                const std::string event=previousStrikePhase.contains(strike.id)?"phase":"start";
                for(int building=0;building<hoi5::buildingCount;++building)if(world.tiles[tile].buildings[building].area>0.) {
                    const auto& b=world.tiles[tile].buildings[building];
                    strikeTargets<<day<<','<<strike.id<<','<<event<<','<<tile<<','<<owner<<','<<building<<','<<b.area<<','<<b.health<<",,0,0,0\n";
                }
                const std::vector<int> one{tile},none;const hoi5::ProductionPlan empty;
                const auto local=world.buildResearchProduction(world.tiles,size,owner,0,{},&empty,world.profiles[owner].industryEfficiency,&one,&none);
                for(int stage:{hoi5::raw,hoi5::semiFinished})for(auto [key,amount]:local.passive[stage].outputs)if(amount>0.) {
                    const double total=hoi5::value(world.production[owner].passive[stage].outputs,key);
                    strikeTargets<<day<<','<<strike.id<<','<<event<<','<<tile<<','<<owner<<",-1,0,0,"<<key<<','<<amount<<','<<total<<','<<(total>0?amount/total:0.)<<'\n';
                }
            }
            strikes<<day<<','<<(previousStrikePhase.contains(strike.id)?"phase":"start")<<','<<strike.id<<','<<strike.order.owner<<','<<strike.order.weapon<<','<<strike.order.origin<<','<<csvText(targets)<<','<<csvText(owners)<<','<<industry<<','<<int(strike.phase)<<','<<int(strike.result)<<','<<strike.launched<<','<<strike.intercepted<<','<<strike.arrived<<','<<strike.buildingDamage<<','<<strike.troopLosses<<','<<strike.civilianLosses<<','<<csvText(strike.reason)<<'\n';previousStrikePhase[strike.id]=int(strike.phase);
        }
        if(hour%168==0 || (hour%24==0 && day>=shockDay && day<=shockDay+180))for(int i=0;i<int(world.divisions.size());++i) {
            const auto& unit=world.divisions[i];if(world.botDifficulty(unit.owner)<2 || unit.combat.strength<=0)continue;
            const auto battle=world.battles.find(unit.battle);const bool attacking=battle!=world.battles.end()?battle->second.attacker==unit.owner:
                unit.attackRoute && !unit.route.empty();
            units<<day<<','<<i<<','<<unit.owner<<','<<world.botDifficulty(unit.owner)<<','<<unit.r*size+unit.q<<','<<unit.combat.strength<<','<<unit.organization<<','<<unit.lastSupplyRatio<<','<<(unit.route.empty()?-1:unit.route.back())<<','<<unit.battle<<','<<unit.retreating<<','<<unit.manpower<<','<<attacking<<','<<unit.lastCombatAmmo[0]<<','<<unit.lastCombatAmmo[1]<<','<<unit.lastCombatAmmo[2]<<','<<unit.assignedFrontPost<<','<<unit.armyId<<'\n';
        }
        if(hour%720==0 || hour==days*24 || hour==shockDay*24 || (hour%24==0 && day>=shockDay && day<=shockDay+90))report(day);
        if(hour==1825*24 || hour==3650*24)hoi5::save::writeGame(output/(hour==1825*24?"year-5.h5save":"year-10.h5save"),world,clock);
        if(hour%24==0)for(int owner=0;owner<int(world.profiles.size());++owner) {
            if(!std::isfinite(world.profiles[owner].budget))throw std::runtime_error("Nonfinite budget");
            for(auto [key,amount]:world.stockpiles[owner])if(!std::isfinite(amount) || amount<-.001)throw std::runtime_error("Invalid stockpile");
        }
    }
    hoi5::save::writeGame(output/"final.h5save",world,clock);
    world.strategicDecisionObserver={};
    world.battleDecisionObserver={};
    auto restored=hoi5::save::readGame(output/"final.h5save",clock);
    auto continued=world;
    for(int step=0;step<4;++step) {
        const int next=clock.elapsedHours+6;
        const auto rotation=next>=clock.nextMarketExecutionHour()?std::optional{clock.marketTickCount+1}:std::nullopt;
        continued.advance(6,nullptr,rotation);restored.advance(6,nullptr,rotation);clock.resumeAtHour(next);
    }
    if(continued.profiles.size()!=restored.profiles.size() || continued.divisions.size()!=restored.divisions.size())throw std::runtime_error("Save continuation diverged");
    for(int owner=0;owner<int(continued.profiles.size());++owner) {
        if(std::abs(continued.profiles[owner].budget-restored.profiles[owner].budget)>.01 || continued.research[owner].completed!=restored.research[owner].completed)
            throw std::runtime_error("Saved country continuation diverged");
        for(auto [key,amount]:continued.stockpiles[owner])if(std::abs(amount-hoi5::value(restored.stockpiles[owner],key))>.001)
            throw std::runtime_error("Saved resource continuation diverged");
    }
    std::cout<<"Mixed campaign complete: "<<scenario<<" days="<<days<<" seed="<<seed<<'\n';return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
