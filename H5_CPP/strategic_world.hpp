// Included inside World. Strategic projectiles own their AirSalvo, preserving
// the old salvo/save layout and using the same physical interception paths.
    // Uses the same validation, inventory reservation and interception as human orders.
    // One operation per country; no repeated free volleys or neutral target probing.
    void planBotStrategicStrike(const hoi5::BotSupplyState& bot) {
        const int owner=bot.owner;
        if(owner<0 || owner>=int(profiles.size()) || owner>=int(capitals.size()))return;
        if(!botAtWar(owner)) return;
        ensureStrategicBrains();
        auto& brain=strategyCampaign.brains[owner];
        if(botHours<brain.nextStrike)return;
        brain.nextStrike=botHours+168;
        const bool armed=std::ranges::any_of(hoi5::strategicWeapons,[&](int weapon){return hoi5::value(stockpiles[owner],hoi5::munitions[weapon].key)>=1.;});
        if(!armed)return;
        const bool carrier=hoi5::value(stockpiles[owner],"missile_launcher")>=1. ||
            std::ranges::any_of(strategic.batteries,[&](const auto& battery){return battery.owner==owner && battery.health>0;}) ||
            std::ranges::any_of(air.wings,[&](const auto& wing){return wing.owner==owner && wing.readyCount()>0;});
        if(!carrier)return;
        if(std::ranges::none_of(strategic.batteries,[&](const auto& battery){return battery.owner==owner && battery.health>0;}) &&
            hoi5::value(stockpiles[owner],"missile_launcher")>=1. && capitals[owner]>=0)
            deployMissileBattery(owner,capitals[owner]);
        const bool recordedRetaliation=brain.lastNuclearAttackHour>=0 && botHours-brain.lastNuclearAttackHour<=8760 &&
            brain.nuclearAttacker>=0 && diplomacy.hostile(owner,brain.nuclearAttacker);
        const bool retaliating=recordedRetaliation || std::ranges::any_of(strategic.strikes,[&](const auto& strike) {
            return strike.order.nuclear && strike.arrived>0 && diplomacy.hostile(owner,strike.order.owner) &&
                std::ranges::any_of(strike.affectedTargets,[&](int tile){return tiles[tile].owner==owner;});
        });
        const bool nuclear=brain.plan.active() && brain.plan.kind==hoi5::StrategicKind::escalation &&
            hoi5::value(stockpiles[owner],"nuclear_warhead")>=1. &&
            (retaliating || (botCapitalThreatened(owner) && brain.personality[hoi5::StrategicTrait::risk]>.75));
        for(const auto& strike:strategic.strikes)
            if(strike.order.owner==owner && (strike.active() || strategic.hours-strike.created<168.)) return;
        std::optional<hoi5::StrategicOrder> best;
        std::vector<std::pair<double,hoi5::StrategicOrder>> candidates;
        std::vector<std::pair<double,int>> targets;
        hoi5::AirWing probe{owner,capitals[owner],5,1};
        probe.targetPriorities={"supply_infrastructure","industry","bases","air_defense","missile_launcher"};
        std::vector<std::array<double,hoi5::buildingCount>> visibleAreas(profiles.size());
        for(const auto& tile:tiles)if(tile.owner>=0 && diplomacy.hostile(owner,tile.owner))
            for(int kind=0;kind<hoi5::buildingCount;++kind)visibleAreas[tile.owner][kind]+=tile.buildings[kind].area*tile.buildings[kind].health;
        for(int tile=0;tile<int(tiles.size());++tile) {
            if(tiles[tile].owner<0 || !diplomacy.hostile(owner,tiles[tile].owner)) continue;
            const auto [score,object]=strategicTileScore(probe,tile,true);
            if(score>0.) {
                double bottleneck=1.;
                if(object>=0 && object<hoi5::buildingCount) {
                    const auto& b=tiles[tile].buildings[object];
                    const double share=b.area*b.health/std::max(.001,visibleAreas[tiles[tile].owner][object]);
                    bottleneck+=share*(object==hoi5::supplyDepot || object==hoi5::refinery || object==hoi5::oilGasRig || object==hoi5::mine?4.:2.);
                }
                targets.emplace_back(score*bottleneck,tile);
            } else {
                // A strategic missile takes time to arrive. Moving formations
                // are poor substitutes for infrastructure that will still exist.
                double engaged=0.;for(const auto& unit:divisions)if(unit.battle==tile && unit.combat.strength>0 && diplomacy.hostile(owner,unit.owner))engaged+=1.;
                if(engaged>0.)targets.emplace_back(engaged*.25,tile);
            }
        }
        std::ranges::sort(targets,[](const auto& a,const auto& b) {
            return a.first!=b.first?a.first>b.first:a.second<b.second;
        });
        if(targets.empty()) return;
        const auto consider=[&](hoi5::StrategicOrder order) {
            order.nuclear=nuclear && order.weapon!=7;
            const auto& weapon=hoi5::munitions[order.weapon];
            if(hoi5::value(stockpiles[owner],weapon.key)<1.) return;
            int reachable=0;
            for(const auto& [score,target]:targets) {
                const int distance=hoi5::airHexDistance(order.origin,target,size);
                if(distance<weapon.minRange || distance>weapon.maxRange) continue;
                order.targets={target};
                if(order.nuclear) {
                    bool safe=true;
                    const auto check=[&](int tile) {
                        if(tiles[tile].owner>=0 && !diplomacy.hostile(owner,tiles[tile].owner))safe=false;
                    };
                    check(target);for(int tile:botGeography.adjacent(target))check(tile);
                    for(const auto& unit:divisions)if(unit.combat.strength>0 && !diplomacy.hostile(owner,unit.owner) &&
                        hoi5::airHexDistance(unit.r*size+unit.q,target,size)<=1)safe=false;
                    if(!safe)continue;
                }
                const double adjusted=score*weapon.accuracy*weapon.warhead/
                    ((1.+distance*.02)*std::max(1.,market.price(weapon.key)));
                candidates.emplace_back(adjusted,order);
                if(++reachable>=8)break; // Eight per platform/range, not eight for the entire world.
            }
        };
        std::vector<std::pair<double,int>> launchSites;
        for(const auto& region:bot.regions)for(int tile:region.borders) {
            if(tiles[tile].owner!=owner || tiles[tile].supply<.25 || airDefenseWater(tile))continue;
            int nearest=size*2;for(const auto& target:targets)nearest=std::min(nearest,hoi5::airHexDistance(tile,target.second,size));
            launchSites.emplace_back(nearest+(1.-tiles[tile].supply)*3.,tile);
        }
        std::ranges::sort(launchSites);
        if(launchSites.size()>3)launchSites.resize(3);
        for(const auto& battery:strategic.batteries) {
            if(battery.owner!=owner || battery.health<=0 || strategicBatteryBusy(battery.id)) continue;
            for(int weapon:hoi5::strategicWeapons) {
                if(weapon==7) continue;
                hoi5::StrategicOrder order;
                order.owner=owner;order.source=battery.id;order.origin=battery.tile;order.weapon=weapon;
                order.categories=(1u<<0)|(1u<<1)|(1u<<4)|(1u<<5)|(1u<<7)|(1u<<8);
                consider(order);
                for(const auto& site:launchSites)if(site.second!=battery.tile) {order.origin=site.second;consider(order);}
            }
        }
        for(int index=0;index<int(air.wings.size());++index) {
            const auto& wing=air.wings[index];
            if(wing.owner!=owner || strategicWingBusy(index)) continue;
            for(int weapon:hoi5::strategicWeapons) {
                hoi5::StrategicOrder order;
                order.owner=owner;order.source=index;order.origin=wing.base;order.weapon=weapon;
                order.platform=hoi5::StrikePlatform::air;
                order.categories=(1u<<0)|(1u<<1)|(1u<<4)|(1u<<5)|(1u<<7)|(1u<<8);
                if(strategicAircraftType(order)<0 || wing.cooldown>0 || wing.abortedHours>0 || !canUseAirbase(wing))continue;
                consider(order);
                for(const auto& site:launchSites)if(site.second!=wing.base) {order.origin=site.second;consider(order);}
            }
        }
        std::ranges::sort(candidates,[](const auto& a,const auto& b) {
            if(a.first!=b.first)return a.first>b.first;
            return std::tuple{a.second.weapon,a.second.source,a.second.origin,a.second.targets.front()}<
                std::tuple{b.second.weapon,b.second.source,b.second.origin,b.second.targets.front()};
        });
        for(std::size_t i=0;i<std::min<std::size_t>(8,candidates.size());++i)
            if(strategicOrderError(candidates[i].second).empty()){best=candidates[i].second;break;}
        if(best && createStrategicStrike(*best).empty()) {
            ++brain.strikes;if(best->nuclear)++brain.nuclearStrikes;
            strategyCampaign.record({botHours,owner,tiles[best->targets.front()].owner,brain.plan.id,200,hoi5::StrategicReason::none,double(best->nuclear)});
        }
    }

    hoi5::MissileBattery* missileBattery(int id) {
        auto found=std::ranges::find(strategic.batteries,id,&hoi5::MissileBattery::id);
        return found==strategic.batteries.end()?nullptr:&*found;
    }
    bool strategicWingBusy(int wing) const {
        return std::ranges::any_of(strategic.strikes,[&](const auto& strike) {
            return strike.active() && strike.order.platform==hoi5::StrikePlatform::air && strike.order.source==wing;
        });
    }
    bool strategicBatteryBusy(int battery) const {
        return std::ranges::any_of(strategic.strikes,[&](const auto& strike) {
            return strike.active() && strike.order.platform==hoi5::StrikePlatform::ground && strike.order.source==battery;
        });
    }
    std::string orderMissileBatteryMove(hoi5::MissileBattery& battery,int target,bool* accepted=nullptr) {
        if(accepted)*accepted=false;
        if(battery.health<=0)return "Комплекс уничтожен";
        if(strategicBatteryBusy(battery.id))return "Комплекс занят стратегическим ударом";
        if(target<0 || target>=int(tiles.size()) || tiles[target].owner!=battery.owner || tiles[target].water)
            return "Нужна своя сухопутная клетка";
        auto route=landRoute(battery.tile,target,[&](int next) {
            return tiles[next].owner==battery.owner && !tiles[next].water && !defended(next,battery.owner);
        });
        if(target!=battery.tile && route.empty())return "Нет маршрута для комплекса";
        battery.route=std::move(route);battery.movementHours=0.;
        if(accepted)*accepted=true;
        return "Комплекс: приказ перемещения принят";
    }
    bool strategicGroundCanEnter(int owner,int tile) const {
        return tile>=0 && tile<int(tiles.size()) && !tiles[tile].water && tiles[tile].supply>=.25 &&
            (tiles[tile].owner<0 || diplomacy.canTransit(owner,tiles[tile].owner)) && !defended(tile,owner);
    }
    std::string strategicLaunchError(const hoi5::StrategicOrder& order,int tile) const {
        if(!strategicGroundCanEnter(order.owner,tile))return "Нужна доступная сухопутная клетка со снабжением от 25%, вне боя";
        const auto battery=std::ranges::find(strategic.batteries,order.source,&hoi5::MissileBattery::id);
        if(battery==strategic.batteries.end())return "Выберите ракетный комплекс";
        if(battery->tile!=tile && landRoute(battery->tile,tile,[&](int next){return strategicGroundCanEnter(order.owner,next);}).empty())
            return "Комплекс не может добраться до выбранной клетки";
        return {};
    }
    std::string deployMissileBattery(int owner,int tile) {
        if(owner<0 || owner>=int(profiles.size()) || tile<0 || tile>=int(tiles.size()) ||
            tiles[tile].owner!=owner || tiles[tile].water || tiles[tile].supply<.25 || defended(tile,owner))
            return "Нужна своя снабжаемая клетка вне боя";
        if(hoi5::value(stockpiles[owner],"missile_launcher")<1.) return "Нет ракетного комплекса на складе: назначьте его производство";
        stockpiles[owner]["missile_launcher"]-=1.;
        strategic.batteries.push_back({strategic.nextBattery++,owner,tile});return {};
    }
    bool hostileMissileBattery(int owner,int tile) const {
        return std::ranges::any_of(strategic.batteries,[&](const auto& battery) {
            return battery.tile==tile && battery.health>0 && diplomacy.hostile(owner,battery.owner);
        });
    }
    bool strategicTargetValid(int owner,int target) const {
        return target>=0 && target<int(tiles.size()) &&
            (tiles[target].owner<0 || airTargetValid(owner,target,true));
    }
    std::string_view strategicObject(const hoi5::StrategicOrder& order,int target) const {
        if((order.categories&(1u<<8)) && hostileMissileBattery(order.owner,target))return "missile_launcher";
        hoi5::AirWing probe{order.owner,order.origin,5,1};
        for(unsigned i=0;i<hoi5::strikeCategories.size()-1;++i)
            if(order.categories&(1u<<i))probe.targetPriorities.push_back(hoi5::strikeCategories[i].first);
        // An explicitly selected launcher-only category must not fall back to buildings.
        if(probe.targetPriorities.empty())return {};
        const auto [score,object]=strategicTileScore(probe,target,true);
        if(score<=0)return {};
        return object==hoi5::buildingCount ? std::string_view("air_defense") :
            object==hoi5::buildingCount+1 ? std::string_view("enemy_units") : hoi5::airTargetObject(object);
    }
    int strategicAircraftType(const hoi5::StrategicOrder& order) const {
        if(order.source<0 || order.source>=int(air.wings.size()))return -1;
        const auto& wing=air.wings[order.source];
        if(order.weapon<0 || order.weapon>=int(std::size(hoi5::munitions)))return -1;
        for(int type:{5,2,1,3})if(wing.readyForType(type)>0 &&
            std::ranges::find(hoi5::aircraftMunitions[type],hoi5::munitions[order.weapon].key)!=hoi5::aircraftMunitions[type].end())return type;
        return -1;
    }
    std::string strategicOrderError(const hoi5::StrategicOrder& order,bool reserve=true) const {
        if(order.owner<0 || order.owner>=int(profiles.size()))return "Неизвестная страна";
        if(std::ranges::find(hoi5::strategicWeapons,order.weapon)==hoi5::strategicWeapons.end() ||
            order.count<1 || order.count>8 || order.categories==0 || order.categories>=(1u<<9))return "Неверный боеприпас, залп или категории целей";
        if(order.nuclear && order.weapon==7)return "Ядерный заряд совместим с крылатыми и баллистическими ракетами";
        if(order.origin<0 || order.origin>=int(tiles.size()))return "Выберите гекс запуска";
        if(order.targets.empty() || order.targets.size()>8 || int(order.targets.size())>order.count)return "Выберите от 1 до 8 целей; ракет должно хватить на каждую";
        if(order.repeat && (order.interval<24 || order.maximumVolleys<2 || order.maximumVolleys>20))return "Повтор: не чаще суток, от 2 до 20 залпов";
        if(order.platform==hoi5::StrikePlatform::ground) {
            const auto battery=std::ranges::find(strategic.batteries,order.source,&hoi5::MissileBattery::id);
            if(battery==strategic.batteries.end() || battery->owner!=order.owner || battery->health<=0)return "Выберите исправный наземный комплекс";
            if(order.weapon==7)return "Проникающая бомба требует авиации";
            if(reserve && strategicBatteryBusy(order.source))return "Комплекс уже выполняет удар";
            if(auto error=strategicLaunchError(order,order.origin);!error.empty())return error;
        } else {
            const int type=strategicAircraftType(order);
            if(type<0)return "Нет готовых самолётов, совместимых с боеприпасом";
            const auto& wing=air.wings[order.source];
            if(wing.owner!=order.owner || !canUseAirbase(wing) || wing.cooldown>0 || wing.abortedHours>0)return "Носитель или авиабаза не готовы";
            if(reserve && strategicWingBusy(order.source))return "Авиакрыло уже выполняет удар";
            if(!airWingCanReach(wing,order.origin,type))return "Рубеж пуска вне радиуса самолётов";
            if(wing.readyForType(type)<order.count)return "Для залпа нужен один готовый самолёт на боеприпас";
            if(reserve && hoi5::value(stockpiles[order.owner],"refined_fuel")<order.count*(2.+hoi5::airHexDistance(wing.base,order.origin,size)))return "Не хватает топлива для вылета и возвращения";
        }
        const auto& weapon=hoi5::munitions[order.weapon];
        for(int target:order.targets) {
            if(!strategicTargetValid(order.owner,target))return "Выберите нейтральный гекс или гекс противника, с которым идёт война";
            const int distance=hoi5::airHexDistance(order.origin,target,size);
            if(distance<weapon.minRange || distance>weapon.maxRange)return "Цель вне минимальной / максимальной дальности боеприпаса";
        }
        if(reserve && hoi5::value(stockpiles[order.owner],weapon.key)<order.count)return "Не хватает спецбоеприпасов";
        if(reserve && order.nuclear && hoi5::value(stockpiles[order.owner],"nuclear_warhead")<order.count)return "Не хватает ядерных боевых частей";
        return {};
    }
    std::string createStrategicStrike(const hoi5::StrategicOrder& order,int parent=-1) {
        if(auto error=strategicOrderError(order);!error.empty())return error;
        if(std::ranges::count_if(strategic.strikes,[&](const auto& strike){return strike.order.owner==order.owner && strike.active();})>=32)
            return "Одновременно допускается до 32 операций страны";
        auto& stock=stockpiles[order.owner];stock[hoi5::munitions[order.weapon].key]-=order.count;
        if(order.nuclear)stock["nuclear_warhead"]-=order.count;
        hoi5::StrategicStrike strike;strike.id=strategic.nextStrike++;strike.order=order;strike.parent=parent;
        strike.created=strategic.hours;strike.current=order.origin;
        strike.preparation=order.platform==hoi5::StrikePlatform::ground ? 12. : 18.;
        if(order.platform==hoi5::StrikePlatform::ground) {
            auto* battery=missileBattery(order.source);
            battery->route=landRoute(battery->tile,order.origin,[&](int next) {
                return strategicGroundCanEnter(order.owner,next);
            });
        } else {
            const auto& wing=air.wings[order.source];strike.sourceBase=wing.base;strike.current=wing.base;
            strike.aircraftType=strategicAircraftType(order);strike.carrierCount=order.count;strike.survivingCarriers=order.count;
            strike.routeDistance=hoi5::airHexDistance(wing.base,order.origin,size);
            stock["refined_fuel"]-=order.count*(2.+strike.routeDistance);
        }
        strategic.strikes.push_back(std::move(strike));return {};
    }
    void endStrategicStrike(hoi5::StrategicStrike& strike,std::string reason,bool refund=false,bool cancelled=false) {
        if(strike.order.platform==hoi5::StrikePlatform::ground) {
            const auto* battery=missileBattery(strike.order.source);
            if(!battery || battery->health<=0) {strike.carrierLosses=1;strike.order.repeat=false;}
        }
        if(refund && strike.order.platform==hoi5::StrikePlatform::ground) {
            const auto* battery=missileBattery(strike.order.source);
            refund=battery && battery->health>0 && tiles[battery->tile].owner==strike.order.owner;
        }
        if(refund && strike.order.platform==hoi5::StrikePlatform::air)
            refund=strike.order.source>=0 && strike.order.source<int(air.wings.size()) &&
                air.wings[strike.order.source].owner==strike.order.owner && canUseAirbase(air.wings[strike.order.source]) &&
                air.wings[strike.order.source].base==strike.sourceBase;
        if(refund && strike.payloadHeld) {
            stockpiles[strike.order.owner][hoi5::munitions[strike.order.weapon].key]+=strike.order.count;
            if(strike.order.nuclear)stockpiles[strike.order.owner]["nuclear_warhead"]+=strike.order.count;
        }
        strike.payloadHeld=false;strike.finished=strategic.hours;strike.reason=std::move(reason);
        strike.phase=cancelled ? hoi5::StrikePhase::cancelled : hoi5::StrikePhase::finished;
        const bool effect=strike.buildingDamage>1e-8 || strike.troopLosses>0 || strike.civilianLosses>0 || !strike.affectedTargets.empty();
        strike.result=!effect ? hoi5::StrikeResult::failed :
            strike.launched==strike.order.count && strike.intercepted==0 && strike.affectedTargets.size()==strike.order.targets.size() ?
                hoi5::StrikeResult::success : hoi5::StrikeResult::partial;
        if(strike.order.platform==hoi5::StrikePlatform::ground)if(auto* battery=missileBattery(strike.order.source))battery->route.clear();
        if(strike.order.repeat && !cancelled && strike.order.maximumVolleys>1 && strike.launched>0)
            strike.repeatAt=strategic.hours+strike.order.interval;
        else strike.order.repeat=false;
        news.report(diplomacy.day,"strategic_strike","Стратегический удар: "+std::string(hoi5::strikeResultName(strike.result)),
            strike.reason+" Запущено: "+std::to_string(strike.launched)+", перехвачено: "+std::to_string(strike.intercepted)+
            ", достигло цели: "+std::to_string(strike.arrived)+".",hoi5::NewsPriority::regular,strike.order.owner);
    }
    bool cancelStrategicStrike(int owner,int id) {
        auto found=std::ranges::find(strategic.strikes,id,&hoi5::StrategicStrike::id);
        if(found==strategic.strikes.end() || found->order.owner!=owner)return false;
        found->order.repeat=false;found->repeatAt=0;
        if(!found->active())return true;
        if(found->phase==hoi5::StrikePhase::missiles)return false; // Already launched weapons cannot be recalled.
        if(found->phase==hoi5::StrikePhase::approaching && found->order.platform==hoi5::StrikePlatform::air) {
            found->reason="Вылет уже начался; автоматические повторы отключены";return true;
        }
        bool safe=found->order.platform==hoi5::StrikePlatform::air ? found->phase==hoi5::StrikePhase::preparing :
            missileBattery(found->order.source) && missileBattery(found->order.source)->health>0;
        endStrategicStrike(*found,"Операция отменена; дальнейшие повторы отключены",safe,true);return true;
    }
    void damageMissileBatteries(const hoi5::AirSalvo& salvo) {
        for(auto& battery:strategic.batteries)if(battery.tile==salvo.target && battery.health>0 && diplomacy.hostile(salvo.owner,battery.owner)) {
            const int hits=hoi5::sampleCombatHits(salvo.count,std::clamp(salvo.weapon->accuracy*.75,0.,1.),combatRandom);
            battery.health=std::max(0.,battery.health-hits*salvo.weapon->damageMult*.45);
        }
    }
    bool strategicImpact(hoi5::StrategicStrike& strike,hoi5::AirSalvo& salvo) {
        const auto scatter=hoi5::strategicImpactOffset(strike.id,salvo.visualSeed,salvo.target,campaignSeed);
        const sf::Vector2f impactOffset{float(scatter[0]/38.),float(-scatter[1]/38.)};
        const auto* flight=matchingProjectileVisual(salvo,impactOffset);
        const double visualDelay=flight?std::max(0.,flight->start+flight->duration-airVisualSeconds):0.;
        struct Snapshot {double buildings{},civilians{};int soldiers{};};
        const auto inside=[&](int tile) {return hoi5::airHexDistance(tile,salvo.target,size)<=(strike.order.nuclear?1:0);};
        const auto measure=[&] {
            Snapshot state;
            for(int i=0;i<int(tiles.size());++i)if(inside(i)) {
                if(tiles[i].owner>=0 && tiles[i].owner<int(profiles.size()) && tiles[i].owner!=strike.order.owner) {
                    ensureStrategicBrains();auto& victim=strategyCampaign.brains[tiles[i].owner];
                    victim.lastNuclearAttackHour=botHours;victim.nuclearAttacker=strike.order.owner;
                    victim.memories[strike.order.owner].grievance=1.;
                }
                state.civilians+=tiles[i].population;
                for(const auto& b:tiles[i].buildings)state.buildings+=b.area*b.health;
            }
            for(const auto& unit:divisions)if(unit.combat.strength>0 && inside(unit.r*size+unit.q))state.soldiers+=unit.manpower;
            return state;
        };
        const auto before=measure();bool changed=false;const auto firstEffect=visualState.nextId;
        const double batteryHealth=[&]{double n=0;for(const auto& b:strategic.batteries)if(inside(b.tile))n+=b.health;return n;}();
        if(strike.order.nuclear) {
            if(strategyCampaign.firstNuclearOwner<0) {
                strategyCampaign.firstNuclearOwner=strike.order.owner;strategyCampaign.firstNuclearHour=botHours;
                ensureStrategicBrains();
                const auto& history=strategyCampaign.brains[strike.order.owner];
                if(strike.order.owner==controlledCountry && history.peacefulBeforeAggression && history.friendlyBeforeAggression &&
                    history.aggressionHour>=0 && botHours-history.aggressionHour<=8760)awardStrategicAchievement(3);
                if(strike.order.owner!=controlledCountry && history.peacefulBeforeAggression &&
                    (history.friendlyBeforeAggression || strategyCampaign.brains[controlledCountry].memories[strike.order.owner].aidGiven>1e6) &&
                    tiles[salvo.target].owner==controlledCountry)awardStrategicAchievement(2);
            }
            if(strike.arrived==1)news.report(diplomacy.day,"nuclear_strike","Применено ядерное оружие",
                std::string(countryNames[strike.order.owner])+": взрыв на клетке ("+std::to_string(salvo.target%size)+", "+
                std::to_string(salvo.target/size)+"). Поражены также соседние гексы.",hoi5::NewsPriority::critical);
            // Fictional game effect, not a physical yield calculation.
            for(int i=0;i<int(tiles.size());++i)if(inside(i)) {
                const bool centre=i==salvo.target;const double destruction=centre?.85:.40;
                for(auto& b:tiles[i].buildings)b.health=std::max(0.,b.health-destruction);
                ensureDemographics();demographics[i].reconcile(tiles[i].population);
                for(auto& cohort:demographics[i].cohorts)cohort*=centre?.80:.94;
                tiles[i].population=demographics[i].total();
                for(auto& battery:strategic.batteries)if(battery.tile==i)battery.health=std::max(0.,battery.health-destruction*1.5);
                for(auto& battery:air.defense)if(battery.tile==i)battery.health=std::max(0.,battery.health-destruction);
            }
            for(auto& unit:divisions)if(unit.combat.strength>0 && inside(unit.r*size+unit.q))
                applyWarStrengthLoss(unit,strike.order.owner,unit.combat.strength*(unit.r*size+unit.q==salvo.target?.80:.40));
            for(auto& profile:profiles)profile.population=0.;
            for(const auto& tile:tiles)if(tile.owner>=0)profiles[tile.owner].population+=tile.population;
            demographicEconomyDirty=changed=true;
            addAirVisual(salvo.owner,salvo.target,salvo.target,5,true,false,2,impactOffset,visualDelay);
        } else {
            salvo.targetObject=strategicObject(strike.order,salvo.target);
            if(!salvo.targetObject.empty())resolveAirImpact(salvo,changed,true,impactOffset,-1,visualDelay);
            else addAirVisual(salvo.owner,salvo.target,salvo.target,5,true,false,3,impactOffset,visualDelay);
        }
        // A missile still reaches the ground when its damage roll misses.
        if(visualState.nextId==firstEffect)addAirVisual(salvo.owner,salvo.target,salvo.target,5,true,false,3,impactOffset,visualDelay);
        const auto after=measure();
        double survivingBatteries=0.;for(const auto& b:strategic.batteries)if(inside(b.tile))survivingBatteries+=b.health;
        strike.buildingDamage+=std::max(0.,before.buildings-after.buildings);
        strike.civilianLosses+=std::max(0.,before.civilians-after.civilians);
        strike.troopLosses+=std::max(0,before.soldiers-after.soldiers);
        if(before.buildings>after.buildings+1e-8 || before.civilians>after.civilians+.1 || before.soldiers>after.soldiers || batteryHealth>survivingBatteries+1e-8)
            if(std::ranges::find(strike.affectedTargets,salvo.target)==strike.affectedTargets.end())strike.affectedTargets.push_back(salvo.target);
        return changed;
    }
    bool advanceStrategicStrikes(int hours) {
        if(hours<=0)return false;
        strategic.hours+=hours;bool changed=false;
        std::set<int> arrivedBatteries;
        for(auto& battery:strategic.batteries)if(battery.health>0) {
            const bool moving=!battery.route.empty();
            if(battery.tile<0 || battery.tile>=int(tiles.size()) ||
                (tiles[battery.tile].owner>=0 && !diplomacy.canTransit(battery.owner,tiles[battery.tile].owner)) || defended(battery.tile,battery.owner)) {
                battery.health=0.;battery.route.clear();continue;
            }
            battery.movementHours+=hours;
            while(!battery.route.empty() && battery.movementHours>=6.) {
                const int next=battery.route.front();
                const bool canEnter=strategicBatteryBusy(battery.id)?strategicGroundCanEnter(battery.owner,next):
                    next>=0 && next<int(tiles.size()) && tiles[next].owner==battery.owner && !tiles[next].water && !defended(next,battery.owner);
                if(!canEnter)break;
                battery.tile=next;battery.route.pop_front();battery.movementHours-=6.;
            }
            if(battery.route.empty()) {battery.movementHours=0.;if(moving)arrivedBatteries.insert(battery.id);}
        }
        std::vector<std::pair<hoi5::StrategicOrder,int>> repeats;
        for(auto& strike:strategic.strikes) {
            auto& order=strike.order;
            if(!strike.active()) {
                if(order.repeat && strategic.hours>=strike.repeatAt) {
                    auto next=order;--next.maximumVolleys;
                    if(next.maximumVolleys==1)next.repeat=false;
                    if(auto error=strategicOrderError(next);error.empty()) {repeats.emplace_back(next,strike.id);}
                    else strike.reason="Автоудар ожидает: "+error;
                }
                continue;
            }
            // Revalidate ownership and diplomacy at every phase; no stale queued hits after peace.
            if(std::ranges::any_of(order.targets,[&](int target){return !strategicTargetValid(order.owner,target);})) {
                endStrategicStrike(strike,"Цель захвачена или боевые действия прекращены",strike.phase==hoi5::StrikePhase::preparing);continue;
            }
            if(strike.phase==hoi5::StrikePhase::preparing) {
                if(order.platform==hoi5::StrikePlatform::ground) {
                    auto* battery=missileBattery(order.source);
                    if(!battery || battery->health<=0) {endStrategicStrike(strike,"Комплекс уничтожен или захвачен вместе с загруженными ракетами");continue;}
                    strike.current=battery->tile;
                    if(arrivedBatteries.contains(battery->id))continue;
                    if(!battery->route.empty()) {
                        if(battery->movementHours>=24.)endStrategicStrike(strike,"Путь к рубежу пуска перекрыт",true);
                        continue;
                    }
                    if(battery->tile!=order.origin || tiles[order.origin].supply<.25)continue;
                } else if(order.source<0 || order.source>=int(air.wings.size()) ||
                    air.wings[order.source].owner!=order.owner || air.wings[order.source].base!=strike.sourceBase || !canUseAirbase(air.wings[order.source])) {
                    endStrategicStrike(strike,"Авиабаза потеряна или носитель перемещён; подготовленный боезапас потерян");continue;
                }
                strike.preparation=std::max(0.,strike.preparation-hours);
                if(strike.preparation>0)continue;
                strike.phase=hoi5::StrikePhase::approaching;
                if(order.platform==hoi5::StrikePlatform::air)continue;
            }
            if(strike.phase==hoi5::StrikePhase::approaching) {
                if(order.platform==hoi5::StrikePlatform::air) {
                    auto& wing=air.wings[order.source];
                    if(wing.owner!=order.owner || wing.base!=strike.sourceBase) {endStrategicStrike(strike,"Носитель передан или перебазирован во время вылета");continue;}
                    const int ready=std::min(strike.survivingCarriers,wing.readyForType(strike.aircraftType));
                    strike.carrierLosses+=strike.survivingCarriers-ready;strike.survivingCarriers=ready;
                    if(ready<=0 || !canUseAirbase(wing)) {endStrategicStrike(strike,"Носители потеряны до пуска вместе с боеприпасами");continue;}
                    // One-hour approach steps prevent six-hour simulation ticks from
                    // skipping air-defence coverage along a long route.
                    const double advance=strike.routeProgress<strike.routeDistance || strike.routeProgress==0. ?
                        std::min(double(hours),std::max(1.,strike.routeDistance-strike.routeProgress)) : 0.;
                    for(int hour=0;hour<int(std::ceil(advance)) && strike.survivingCarriers>0;++hour) {
                        strike.routeProgress=std::min(strike.routeDistance,strike.routeProgress+1.);
                        strike.current=hoi5::airTileBetween(strike.sourceBase,order.origin,size,
                            strike.routeDistance>0?strike.routeProgress/strike.routeDistance:1.);
                        const int before=wing.readyForType(strike.aircraftType);
                        groundAirDefense(wing,strike.current,strike.survivingCarriers,false,strike.aircraftType);
                        const int lost=std::max(0,before-wing.readyForType(strike.aircraftType));
                        strike.carrierLosses+=std::min(strike.survivingCarriers,lost);
                        strike.survivingCarriers=std::max(0,strike.survivingCarriers-lost);
                        if(strike.survivingCarriers>0)interceptAircraft(order.source,strike.current,strike.survivingCarriers,strike.aircraftType);
                    }
                    if(strike.routeDistance==0)strike.routeProgress=.001;
                    addAirVisual(order.owner,strike.sourceBase,order.origin,strike.aircraftType);
                    if(strike.survivingCarriers<=0) {endStrategicStrike(strike,"Носители уничтожены до рубежа пуска");continue;}
                    if(strike.routeProgress<strike.routeDistance || std::ranges::any_of(aircraftInterceptors,[&](const auto& inbound){return inbound.targetWing==order.source;}))continue;
                    strike.launched=std::min(strike.survivingCarriers,wing.readyForType(strike.aircraftType));
                    strike.carrierLosses=strike.carrierCount-strike.launched;
                    wing.cooldown=std::max(wing.cooldown,12.);
                } else {
                    auto* battery=missileBattery(order.source);
                    if(!battery || battery->health<=0){endStrategicStrike(strike,"Комплекс уничтожен до пуска");continue;}
                    strike.launched=order.count;
                }
                if(strike.launched<=0){endStrategicStrike(strike,"Носителей для пуска не осталось");continue;}
                const auto* weapon=&hoi5::munitions[order.weapon];
                std::map<int,int> visibleAt;
                for(int i=0;i<strike.launched;++i) {
                    const int target=order.targets[i%order.targets.size()];
                    const double distance=hoi5::airHexDistance(order.origin,target,size);
                    hoi5::AirSalvo salvo{order.owner,order.origin,target,order.origin,1,weapon,distance,distance,
                        hoi5::weaponInterceptability(*weapon,distance),true,-1};
                    salvo.sourceAircraft=strike.aircraftType;
                    salvo.visualSeed=unsigned(i+1);
                    const int visible=visibleAt[target]++;
                    if(visible<3) {
                        const auto scatter=hoi5::strategicImpactOffset(strike.id,salvo.visualSeed,target,campaignSeed);
                        const auto art=hoi5::visual::projectileArt(weapon->type);
                        queueProjectileVisual(salvo.owner,salvo.origin,target,art,visible*.085,
                            float(std::clamp(.65+.16*distance,.75,2.7)),
                            {float(scatter[0]/38.),float(-scatter[1]/38.)});
                    }
                    strike.projectiles.push_back(std::move(salvo));
                }
                strike.payloadHeld=false;strike.phase=hoi5::StrikePhase::missiles;continue;
            }
            if(strike.phase==hoi5::StrikePhase::missiles) {
                std::erase_if(strike.projectiles,[&](auto& salvo) {
                    for(auto it=salvo.inbound.begin();it!=salvo.inbound.end();) {
                        it->remaining-=hours*2.5;
                        if(it->remaining>0){++it;continue;}
                        if(diplomacy.hostile(it->owner,salvo.owner))salvo.count-=hoi5::sampleCombatHits(std::min(salvo.count,it->count),it->chance,combatRandom);
                        it=salvo.inbound.erase(it);
                    }
                    for(int hour=0;hour<hours && salvo.count>0 && salvo.remaining>0;++hour) {
                        salvo.remaining=std::max(0.,salvo.remaining-(salvo.remaining<=1?salvo.weapon->terminal:salvo.weapon->cruise));
                        salvo.current=hoi5::airTileBetween(salvo.origin,salvo.target,size,1-salvo.remaining/salvo.distance);
                        resolveGroundSalvoDefense(salvo);if(salvo.count>0)launchFighterInterceptors(salvo);
                    }
                    if(salvo.count<=0){
                        const auto scatter=hoi5::strategicImpactOffset(strike.id,salvo.visualSeed,salvo.target,campaignSeed);
                        discardProjectileVisual(salvo,{float(scatter[0]/38.),float(-scatter[1]/38.)});
                        ++strike.intercepted;
                        return true;
                    }
                    if(salvo.remaining>0 || !salvo.inbound.empty())return false;
                    ++strike.arrived;changed|=strategicImpact(strike,salvo);return true;
                });
                if(strike.projectiles.empty())endStrategicStrike(strike,strike.affectedTargets.empty()?"Выбранные объекты не повреждены":"Оценка поражения целей завершена");
            }
        }
        for(const auto& [order,parent]:repeats) {
            const auto error=createStrategicStrike(order,parent);
            auto previous=std::ranges::find(strategic.strikes,parent,&hoi5::StrategicStrike::id);
            if(previous!=strategic.strikes.end()) {
                if(error.empty())previous->order.repeat=false;
                else previous->reason="Автоудар ожидает: "+error;
            }
        }
        while(strategic.strikes.size()>256) {
            auto oldest=std::ranges::find_if(strategic.strikes,[](const auto& strike){return !strike.active() && !strike.order.repeat;});
            if(oldest==strategic.strikes.end())break;strategic.strikes.erase(oldest);
        }
        return changed;
    }
