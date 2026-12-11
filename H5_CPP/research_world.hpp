// Included inside World: simulation integration for national research and vehicle models.
    void ensureResearch() {
        if(startingExternalTrade.empty())for(const auto& profile:profiles)
            startingExternalTrade.push_back(hoi5::Market::startingExternalCapacity(profile.scale));
        const auto before=research.size();research.resize(profiles.size());vehicleCountries.resize(profiles.size());
        for(std::size_t i=before;i<research.size();++i)
            research[i].completed={"electronics1","materials1","chemistry1","engines1","chassis1","armor1","gun1","aviation1","bombs1"};
    }
    void migrateExclusiveResearch() {
        // Preserve the full effect of the old freely selected industrial policy.
        for(auto& state:research)if(state.industryPolicy && state.completed.contains("layout1") && !state.exclusiveSelections.contains("industrial_layout")) {
            const std::string branch=state.industryPolicy==1?"concentration":"dispersion";
            state.exclusiveSelections["industrial_layout"]=branch;state.completed.insert(branch+"1");state.completed.insert(branch+"2");
        }
    }
    bool switchResearchBranch(int owner,int slot,const std::string& id) {
        ensureResearch();if(owner<0 || owner>=int(profiles.size()))return false;
        if(!research[owner].switchExclusiveBranch(slot,id,profiles[owner].budget,true))return false;
        rebuildEconomy();return true;
    }
    std::string nextResearchPrerequisite(int owner,const std::string& target) const {
        if(owner<0 || owner>=int(research.size()))return {};
        const auto& state=research[owner];std::set<std::string> seen;
        std::function<std::string(const std::string&)> visit=[&](const std::string& id)->std::string {
            const auto* t=hoi5::researchTechnology(id);
            if(!t || state.completed.contains(id) || state.exclusiveConflict(id) || !seen.insert(id).second)return {};
            if(std::ranges::any_of(state.slots,[&](const auto& s){return s.technology==id;}))return {};
            for(const auto& parent:t->prerequisites)if(!state.completed.contains(parent)) {
                const auto next=visit(parent);if(!next.empty())return next;
            }
            return state.available(id)?id:std::string{};
        };
        return visit(target);
    }
    bool botRearming(int owner) const {
        if(owner>=0 && owner<int(strategyCampaign.brains.size())) {
            const auto& plan=strategyCampaign.brains[owner].plan;
            if(plan.id && plan.active() && (plan.kind==hoi5::StrategicKind::rearmament || plan.kind==hoi5::StrategicKind::doctrineChange))return true;
        }
        const auto bot=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);
        return bot!=supplyBots.end() && bot->course.first==hoi5::BotCourse::warPreparation;
    }
    static double botModelQuality(const hoi5::VehicleRecipe& model) {
        if(hoi5::isAircraftModel(model.design.kind)) {
            const auto s=hoi5::aircraftModelPerformance(model.design);
            return s.range/10.+s.detection*10.+s.maneuver*5.+s.missiles+s.reliability*3.;
        }
        const auto& s=model.stats;return s.frontArmor+s.frontAttack+s.topAttack+s.frontPiercing*.3+s.speed*3.;
    }
    static double botBaselineModelQuality(hoi5::VehicleKind kind) {
        if(hoi5::isAircraftModel(kind)) {
            hoi5::VehicleDesign basic;basic.kind=kind;const auto s=hoi5::aircraftModelPerformance(basic);
            return s.range/10.+s.detection*10.+s.maneuver*5.+s.missiles+s.reliability*3.;
        }
        const auto& s=hoi5::baselineVehiclePerformance(kind);return s.frontArmor+s.frontAttack+s.topAttack+s.frontPiercing*.3+s.speed*3.;
    }
    double botModernEquipmentNeed(int owner,std::string_view family,int desired=0) const {
        if(owner<0 || owner>=int(vehicleCountries.size()))return 0.;
        const auto* goal=vehicleModels.find(desired);
        if(!goal)for(const auto& line:vehicleCountries[owner].lines)if(const auto* model=vehicleModels.find(line.model);model && line.power>0 && hoi5::vehicleFamily(model->design.kind)==family)
            if(!goal || botModelQuality(*model)>botModelQuality(*goal))goal=model;
        const auto eligible=[&](int id) {
            const auto* model=vehicleModels.find(id);if(!model || hoi5::vehicleFamily(model->design.kind)!=family)return false;
            if(goal)return botModelQuality(*model)+1e-6>=botModelQuality(*goal);
            return botModelQuality(*model)>botBaselineModelQuality(model->design.kind)+1e-6;
        };
        double required=0.,modern=0.;
        for(const auto& unit:divisions)if(unit.owner==owner && unit.combat.strength>0) {
            required+=hoi5::value(unit.design->capacity,family);
            if(const auto stock=unit.vehicleEquipment.find(std::string(family));stock!=unit.vehicleEquipment.end())
                for(auto [id,amount]:stock->second.models)if(eligible(id))modern+=amount;
        }
        for(int i=0;i<int(air.wings.size());++i)if(air.wings[i].owner==owner) {
            for(int type:hoi5::configuredAircraftTypes)if(hoi5::aircraftTypes[type].key==family)required+=air.wings[i].typeCount(type);
            if(const auto model=airWingModels.find(i);model!=airWingModels.end() && eligible(model->second))modern+=air.wings[i].count;
        }
        for(auto [id,amount]:vehicleCountries[owner].stock.models)if(eligible(id))modern+=vehicleStock(owner,id);
        return std::max(0.,required-modern);
    }
    hoi5::Stockpile botTechnologyMaterials(int owner) const {
        hoi5::Stockpile demand;
        if(owner<0 || owner>=int(research.size()) || owner>=int(vehicleCountries.size()))return demand;
        const bool rearming=botRearming(owner);const auto envelope=botFiscalEnvelope(owner);
        double purchaseBudget=std::max(0.,profiles[owner].budget-envelope.reserve);
        for(const auto& line:vehicleCountries[owner].lines)if(const auto* model=vehicleModels.find(line.model);model && line.power>0) {
            double units=std::max(1.,line.power/model->work);
            if(rearming) {
                double missing=botModernEquipmentNeed(owner,hoi5::vehicleFamily(model->design.kind),model->id);
                for(const auto& [identity,offer]:vehicleOffers)if(const auto* offered=vehicleModels.find(identity.second);
                    offered && hoi5::vehicleFamily(offered->design.kind)==hoi5::vehicleFamily(model->design.kind) && botModelQuality(*offered)+1e-6>=botModelQuality(*model)) {
                    const double price=offer.price>0?offer.price:vehicleAutomaticPrice(*offered);
                    const double buy=std::min({missing,double(vehiclePurchaseLimit(owner,identity.first,identity.second)),std::floor(purchaseBudget/price)});
                    missing-=buy;purchaseBudget-=buy*price;
                }
                units=std::max(units,missing/12.); // A year's planned replacement flow, not a single tank.
            }
            for(const auto& [key,amount]:model->resources)if(auto stable=hoi5::TRADE_BASE_PRICES.find(key);stable!=hoi5::TRADE_BASE_PRICES.end())
                demand[stable->first]+=amount*units;
        }
        if(const auto bot=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);bot!=supplyBots.end())
            for(const auto& task:bot->tasks)if(task.active() && task.kind==hoi5::BotTask::Kind::recruit && task.trainingType>=0)
                for(auto [key,amount]:trainingDesign(task.trainingType).capacity)demand[key]+=amount/6.;
        for(const auto& slot:research[owner].slots) {
            const auto& id=slot.technology;
            if(id=="electronics2" || id.starts_with("avionics") || id.starts_with("atgm"))demand["advanced_electronics"]+=20.;
            if(id=="electronics3" || id=="chassis3" || id=="topattack1")demand["high_speed_electronics"]+=8.;
            if(id=="armor3" || id=="roof2" || id.starts_with("airframe"))demand["composite_materials"]+=20.;
        }
        return demand;
    }
    bool botMaterialSupplyAvailable(int owner,std::string_view key,double monthly,double tradeLimit=std::numeric_limits<double>::infinity()) const {
        double native=0.;
        if(owner<int(production.size()))native=hoi5::value(production[owner].passive[hoi5::raw].outputs,key);
        if(native>=monthly)return true;
        const auto envelope=botFiscalEnvelope(owner);
        const double cash=std::max(0.,envelope.coreBalance)+std::max(0.,profiles[owner].budget-envelope.reserve)/6.;
        const double missing=monthly-native;
        if(missing>tradeLimit || missing*market.unitPrice(owner,key,true)>cash)return false;
        double supplied=native;
        if(diplomacy.countries[owner].externalAccess)supplied+=hoi5::value(market.externalSupply,key);
        for(const auto& order:market.contracts)if(!order.buy && order.country!=owner && order.resource==key &&
            order.country>=0 && order.country<int(profiles.size()) && diplomacy.countries[order.country].exportLimit>0 && diplomacy.tradeAllowed(owner,order.country))
            supplied+=std::min(order.amount,std::max(0.,hoi5::value(stockpiles[order.country],key))/hoi5::Market::weeklyFraction);
        return supplied>=monthly;
    }
    std::vector<std::pair<std::string,double>> botResearchTargets(int owner) const {
        using Course=hoi5::BotCourse;
        const auto bot=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);
        const auto course=bot==supplyBots.end()?Course::development:bot->course.first;
        const int staging=botMobilizationTarget(owner);
        const bool defensiveMobilization=staging>=0 && diplomacy.goals.contains({staging,owner});
        std::vector<std::pair<std::string,double>> targets;
        const auto add=[&](std::string id,double weight){targets.emplace_back(std::move(id),weight);};
        if(owner<int(strategyCampaign.brains.size())) {
            const auto& brain=strategyCampaign.brains[owner];
            if(brain.plan.active() && brain.plan.id) {
                using K=hoi5::StrategicKind;
                if(brain.plan.kind==K::militaryIndustryStrike || brain.plan.kind==K::escalation) {
                    add("cruise1",150);add("ballistic2",145);
                }
                if(brain.plan.kind==K::logistics || brain.plan.kind==K::frontAndRear)add("logistics2",150);
                if(brain.plan.kind==K::sovereignty || brain.plan.kind==K::independence) {add("precision2",148);add("mining2",145);}
                if(brain.plan.kind==K::jointDeterrence && brain.personality[hoi5::StrategicTrait::patience]>.65)add("nuclear4",105);
                if(brain.plan.kind==K::escalation)add("nuclear4",155);
            }
        }
        if(owner<int(production.size()) && owner<int(stockpiles.size())) {
            const auto& model=production[owner];const auto& stock=stockpiles[owner];
            if(hoi5::value(stock,"food")<hoi5::value(model.passive[hoi5::upkeep].inputs,"food")*.7) {add("agronomy2",150);add("fertilizers2",142);add("mechanization2",138);}
            if(hoi5::value(stock,"refined_fuel")<hoi5::value(model.passive[hoi5::upkeep].inputs,"refined_fuel")) {add("refining2",145);add("mining2",136);}
            if(hoi5::value(stock,"consumer_goods")<hoi5::value(model.passive[hoi5::upkeep].inputs,"consumer_goods")*.7) {
                add("organization2",148);add("automation2",144);add("precision2",140);
            }
            hoi5::Stockpile inputs;for(const auto& stage:model)for(auto [key,amount]:stage.inputs)inputs[key]+=amount;
            bool rawShortage=false,metalShortage=false,componentsShortage=false;
            for(auto [key,amount]:inputs)if(amount>0 && hoi5::value(stock,key)<amount*.5) {
                const auto bucket=hoi5::storageBucket(key);
                rawShortage|=bucket=="raw" || key=="coal" || key=="oil" || key=="natural_gas";
                metalShortage|=key=="iron_ore" || key=="coal" || key=="steel";
                componentsShortage|=key=="machinery" || key=="electronics" || key=="chemicals";
            }
            if(rawShortage){add("mining2",147);add("precision2",146);}
            if(metalShortage){add("metallurgy2",146);add("precision2",145);}
            if(componentsShortage){add("precision2",146);add("automation2",144);add("electronics2",142);}
            if(hoi5::value(stock,"fertilizer")<hoi5::value(model.passive[hoi5::agriculture].inputs,"fertilizer")*.5)add("fertilizers2",144);
        }
        if(course==Course::defense || defensiveMobilization) {
            add("airdefense2",140);add("roof2",134);add("chassis3",132);add("armor3",130);add("atgm2",125);add("forts2",120);
            add("dispersion2",114);add("logistics2",112);
        } else if(course==Course::warPreparation || botAtWar(owner)) {
            add("gun4",140);add("chassis3",136);add("engines3",130);add("atgm2",128);add("topattack1",124);
            add("aviation2",118);add("logistics2",116);
        } else if(course==Course::recovery) {
            add("precision2",140);add("organization2",136);add("construction2",130);add("metallurgy2",126);add("logistics2",124);
        } else if(course==Course::deterrence) {
            add("radar2",140);add("airdefense2",138);add("armor2",130);add("chassis2",125);add("engines2",120);
        } else {
            add("organization2",140);add("automation2",136);add("precision2",132);add("science2",126);
            add("concentration2",122);add("construction2",118);add("chassis2",110);add("engines2",108);
        }
        add("organization2",90);add("electronics2",88);add("science2",86);add("chassis2",84);add("gun2",82);add("engines2",80);
        bool armorForce=false,airForce=false;
        for(const auto& unit:divisions)if(unit.owner==owner && unit.combat.strength>0)
            armorForce|=hoi5::value(unit.design->capacity,"tank")+hoi5::value(unit.design->capacity,"old_ifv")>0;
        for(const auto& wing:air.wings)airForce|=wing.owner==owner && wing.count>0;
        // Keep modernization progressing even during a long economic course.
        if(armorForce){add("chassis3",112);add("armor3",110);add("gun4",109);add("roof2",108);add("atgm2",107);}
        if(airForce){add("airframe3",113);add("jetengines3",112);add("airborneradar2",111);
            add("airborneew3",110);add("airhardpoints2",109);add("airweapons4",108);add("avionics2",107);}
        return targets;
    }
    bool automaticResearch(int owner) const {
        // F4 changes the local controls but keeps the existing bot controller.
        return fiscalBot(owner) && (!networkGame || !humanProduction(owner));
    }
    bool planResearchBots() {
        bool changed=false;
        for(int owner=0;owner<int(profiles.size());++owner) {
            if(profiles[owner].budget<=0 || owner>=int(treasury.size()) || !automaticResearch(owner))continue;
            const double limit=hoi5::legacyBotFinance()?std::max(std::max(0.,taxedTreasury(owner).operatingBalance())/30.*.08,profiles[owner].budget/720.):
                botFiscalEnvelope(owner).discretionary*.15/30.;
            const auto targets=botResearchTargets(owner);
            double spending=0;for(const auto& slot:research[owner].slots)if(const auto* t=hoi5::researchTechnology(slot.technology))spending+=t->dailyCost;
            for(int slot=0;slot<4;++slot)if(research[owner].slots[slot].technology.empty()) {
                const hoi5::ResearchTechnology* chosen=nullptr;double best=-1e9;
                const bool modernizing=std::ranges::any_of(research[owner].slots,[](const auto& s){
                    const auto* t=hoi5::researchTechnology(s.technology);return t && t->group==hoi5::ResearchGroup::military;});
                for(const auto& [target,weight]:targets) {
                    const auto id=nextResearchPrerequisite(owner,target);const auto* t=hoi5::researchTechnology(id);
                    const auto* goal=hoi5::researchTechnology(target);
                    const bool safe=diplomacy.countries[owner].food>=.8 && diplomacy.countries[owner].goods>=.8 &&
                        hoi5::value(stockpiles[owner],"consumer_goods")>=hoi5::value(production[owner].passive[hoi5::upkeep].inputs,"consumer_goods");
                    const double score=weight+(slot>=2 && !modernizing && safe && goal && goal->group==hoi5::ResearchGroup::military?65.:0.);
                    if(t && spending+t->dailyCost<=limit && profiles[owner].budget>60*(spending+t->dailyCost) && score>best){chosen=t;best=score;}
                }
                if(!chosen)for(const auto& t:hoi5::researchCatalog())if(research[owner].available(t.id) && spending+t.dailyCost<=limit && profiles[owner].budget>60*(spending+t.dailyCost)) {
                    const double score=(t.group==hoi5::ResearchGroup::industry?8.:t.group==hoi5::ResearchGroup::science?6.:botAtWar(owner)?10.:3.)-t.tier;
                    if(score>best){chosen=&t;best=score;}
                }
                if(chosen){research[owner].start(slot,chosen->id);spending+=chosen->dailyCost;}
            }
            if(humanProduction(owner))continue;
            std::vector<std::pair<int,double>> before;for(const auto& line:vehicleCountries[owner].lines)before.emplace_back(line.model,line.power);
            planBotVehicleModels(owner);
            std::vector<std::pair<int,double>> after;for(const auto& line:vehicleCountries[owner].lines)after.emplace_back(line.model,line.power);
            changed|=before!=after;
            // Return released model capacity to civilian lines immediately,
            // rather than waiting for next week's economy review.
            if(before!=after || (production[owner].unusedPower>1. && diplomacy.countries[owner].goods<.8)) {
                const auto bot=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);
                if(bot!=supplyBots.end()){replanBotProduction(*bot);changed=true;}
            }
        }
        return changed;
    }
    void planBotVehicleModels(int owner) {
        if(owner==controlledCountry || owner<0 || owner>=int(stockpiles.size()) || profiles[owner].budget<100000)return;
        const auto bot=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);
        const auto course=bot==supplyBots.end()?hoi5::BotCourse::development:bot->course.first;
        const int staging=botMobilizationTarget(owner);
        const bool defensive=course==hoi5::BotCourse::defense || course==hoi5::BotCourse::deterrence ||
            (staging>=0 && diplomacy.goals.contains({staging,owner}));
        const bool recovery=course==hoi5::BotCourse::recovery;
        const bool offensive=course==hoi5::BotCourse::warPreparation || botAtWar(owner);
        const bool modernization=botRearming(owner);
        std::array<double,2> demand{};
        for(const auto& unit:divisions)if(unit.owner==owner && unit.combat.strength>0) {
            demand[0]+=hoi5::value(unit.design->capacity,"tank");demand[1]+=hoi5::value(unit.design->capacity,"old_ifv");
        }
        const double total=hoi5::productionPower(tiles,owner,profiles[owner].industryEfficiency)*researchIndustryMultiplier(owner);
        const bool civilianCrisis=diplomacy.countries[owner].food<.8 || diplomacy.countries[owner].goods<.8;
        const double allowance=total*(civilianCrisis?.03:recovery?.05:(offensive || staging>=0)?.18:.12);
        auto& country=vehicleCountries[owner];
        // Recompute the whole portfolio; obsolete and no-longer-needed lines must
        // not reserve industry forever after the situation changes.
        for(auto& line:country.lines)line.power=0.;
        for(int family=0;family<2;++family)if(demand[family]>0) {
            hoi5::VehicleDesign d;
            d.kind=family==0?hoi5::VehicleKind::tank:recovery?hoi5::VehicleKind::apc:hoi5::VehicleKind::ifv;
            if(family==1 && offensive && bot!=supplyBots.end() && bot->personality==hoi5::BotPersonality::opportunist)d.kind=hoi5::VehicleKind::airborne;
            const auto level=[&](const std::string& key,int maximum){return std::clamp(researchLevel(owner,key),1,maximum);};
            d.chassis=level("chassis",3);d.engine=level("engines",3);d.armor=std::min(d.chassis,level("armor",3));
            d.gun=std::min(d.chassis==3?4:d.chassis,level("gun",4));d.roof=std::min(2,researchLevel(owner,"roof"));
            d.atgm=std::min(2,researchLevel(owner,"atgm"));d.reactive=researchLevel(owner,"reactive")>0;
            d.topAttack=d.atgm>0 && researchLevel(owner,"topattack")>0;
            if(d.kind==hoi5::VehicleKind::airborne){d.armor=1;d.roof=std::min(1,d.roof);d.gun=std::min(2,d.gun);}
            if(d.kind==hoi5::VehicleKind::apc)d.gun=1;
            const bool advanced=research[owner].completed.contains("electronics2");
            const bool highSpeed=research[owner].completed.contains("electronics3");
            if(!advanced || (!modernization && hoi5::value(stockpiles[owner],"electronics")<20)){d.atgm=0;d.topAttack=false;}
            if(!advanced)d.engine=1;
            if(!research[owner].completed.contains("materials2"))d.reactive=false;
            if(!highSpeed) {
                d.chassis=std::min(d.chassis,2);
                d.armor=std::min(d.armor,2);
                d.gun=std::min(d.gun,2);
                d.topAttack=false;
            }
            if(!modernization && hoi5::value(stockpiles[owner],"chemicals")<20){d.reactive=false;d.armor=std::min(2,d.armor);}
            if(!defensive && !offensive && recovery){d.armor=1;d.roof=0;d.atgm=0;d.reactive=false;d.topAttack=false;}
            if(d.chassis==1 && d.engine==1 && d.armor==1 && d.gun==1 && d.roof==0 && !d.atgm && !d.reactive)continue;
            if(!hoi5::vehicleDesignError(d,research[owner]).empty())continue;
            const std::string_view key=family==0?"tank":"old_ifv";
            auto line=std::ranges::find_if(country.lines,[&](const auto& l){const auto* r=vehicleModels.find(l.model);return r && hoi5::vehicleFamily(r->design.kind)==key;});
            const int parent=line==country.lines.end()?0:line->model;
            int model=parent;
            if(!model || !(vehicleModels.find(model)->design==d)) {
                model=0;
                for(int id:country.owned)if(vehicleModels.find(id)->design==d){model=id;break;}
                if(!model)model=createVehicleModel(owner,"ИИ · "+hoi5::vehicleKindName(d.kind)+" · "+std::to_string(vehicleModels.nextId),d,parent);
                line=std::ranges::find(country.lines,model,&hoi5::VehicleLine::model);
                if(line==country.lines.end()){country.lines.push_back({model,0});line=std::prev(country.lines.end());}
            }
            const auto& recipe=*vehicleModels.find(model);
            const double share=demand[family]/std::max(1.,demand[0]+demand[1]);
            const double financial=profiles[owner].budget/120.*recipe.work/recipe.money;
            line->power=std::max(0.,std::min(allowance*.7*share,financial));
            if(hoi5::vehicleCount(vehicleModels,country.stock,key)>demand[family]*1.5)line->power=0;
        }
        for(int type:hoi5::configuredAircraftTypes) {
            double wanted=0.;
            for(const auto& wing:air.wings)if(wing.owner==owner)wanted+=wing.typeCount(type)*.25;
            if(wanted<=0.)continue;
            const auto family=hoi5::aircraftTypes[type].key;
            if(hoi5::value(stockpiles[owner],family)+air.reserves[owner][type]>=wanted+2.)continue;
            hoi5::VehicleDesign best;double bestScore=-1.;
            for(int tier=1;tier<=3;++tier) {
                hoi5::VehicleDesign d;
                d.kind=hoi5::aircraftModelKind(type);
                d.chassis=std::max(1,std::min(tier,researchLevel(owner,"airframe")));
                d.engine=std::max(1,std::min(tier,researchLevel(owner,"jetengines")));
                d.armor=std::max(1,std::min(tier,researchLevel(owner,"airborneew")));
                d.roof=std::min(tier-1,researchLevel(owner,"airborneradar"));
                d.atgm=std::min(tier-1,researchLevel(owner,"airhardpoints"));
                d.topAttack=tier>1 && researchLevel(owner,"avionics")>=2;
                d.gun=std::max(1,std::min(tier==3?4:tier,researchLevel(owner,"airweapons")));
                if(!hoi5::vehicleDesignError(d,research[owner]).empty())continue;
                const auto recipe=hoi5::makeVehicleRecipe(1,0,"candidate",d,research[owner]);
                double available=1.;
                for(const auto& [key,amount]:recipe.resources)if(amount>0)
                    available=std::min(available,hoi5::value(stockpiles[owner],key)/(amount*2.));
                const auto stats=hoi5::aircraftModelPerformance(d);
                const double score=(stats.range+stats.detection*10.+stats.maneuver*5.+stats.missiles)*
                    (modernization?.85+.15*std::clamp(available,0.,1.):.25+.75*std::clamp(available,0.,1.));
                if(score>bestScore){best=d;bestScore=score;}
            }
            if(bestScore<0)continue;
            int model=0;for(int id:country.owned)if(vehicleModels.find(id)->design==best){model=id;break;}
            if(!model)model=createVehicleModel(owner,"ИИ · "+hoi5::vehicleKindName(best.kind)+" · "+std::to_string(vehicleModels.nextId),best);
            auto line=std::ranges::find(country.lines,model,&hoi5::VehicleLine::model);
            if(line==country.lines.end()){country.lines.push_back({model,0});line=std::prev(country.lines.end());}
            const auto& recipe=*vehicleModels.find(model);
            line->power=std::min(allowance*.3/std::size(hoi5::configuredAircraftTypes),profiles[owner].budget/120.*recipe.work/recipe.money);
        }
    }
    double untaggedMarketStock(int country,std::string_view family) const {
        const double total=hoi5::value(stockpiles[country],family);
        if(std::ranges::find(hoi5::modeledEquipment,family)==hoi5::modeledEquipment.end() || country>=int(vehicleCountries.size()))return total;
        return std::max(0.,total-hoi5::vehicleCount(vehicleModels,vehicleCountries[country].stock,family));
    }
    double vehicleAutomaticPrice(const hoi5::VehicleRecipe& recipe) const {
        double price=recipe.money+recipe.work*250.;
        for(const auto& [key,amount]:recipe.resources)price+=amount*market.price(key);
        double quality=0.;
        if(hoi5::isAircraftModel(recipe.design.kind)) {
            hoi5::VehicleDesign basic;
            basic.kind=recipe.design.kind;
            const auto stats=hoi5::aircraftModelPerformance(recipe.design), base=hoi5::aircraftModelPerformance(basic);
            quality=.12*(stats.range/base.range-1.)+.10*(stats.detection/base.detection-1.)+
                .08*(stats.maneuver/base.maneuver-1.)+.08*(stats.reliability/base.reliability-1.)+
                .07*(stats.missiles/double(base.missiles)-1.)+.05*(stats.ew-base.ew);
        } else {
            const auto& base=hoi5::baselineVehiclePerformance(recipe.design.kind);
            const auto& stats=recipe.stats;
            quality=.12*(stats.frontArmor/base.frontArmor-1.)+.09*(stats.frontAttack/base.frontAttack-1.)+
                .06*(stats.speed/base.speed-1.)+.07*(stats.reliability/base.reliability-1.)+.005*stats.topAttack;
        }
        return std::ceil(price*(1.10+std::clamp(quality,-.10,.50)));
    }
    int vehicleStock(int seller,int model) const {
        if(seller<0 || seller>=int(vehicleCountries.size()) || seller>=int(stockpiles.size()))return 0;
        const auto* recipe=vehicleModels.find(model);
        if(!recipe)return 0;
        const auto& stock=vehicleCountries[seller].stock;
        const auto held=stock.models.find(model);
        if(held==stock.models.end())return 0;
        const auto family=hoi5::vehicleFamily(recipe->design.kind);
        const double tagged=hoi5::vehicleCount(vehicleModels,stock,family);
        if(tagged<=0)return 0;
        const double fraction=std::clamp(hoi5::value(stockpiles[seller],family)/tagged,0.,1.);
        return int(std::clamp(std::floor(held->second*fraction),0.,1e9));
    }
    bool listVehicleOffer(int seller,int model,int quantity,double price) {
        if(quantity<0 || !std::isfinite(price) || price<0 || price>1e12 || quantity>vehicleStock(seller,model))return false;
        if(quantity==0)vehicleOffers.erase({seller,model});
        else vehicleOffers[{seller,model}]={quantity,price};
        return true;
    }
    int vehiclePurchaseLimit(int buyer,int seller,int model) const {
        const auto found=vehicleOffers.find({seller,model});
        const auto* recipe=vehicleModels.find(model);
        if(found==vehicleOffers.end() || !recipe || buyer==seller || buyer<0 || buyer>=int(capacities.size()) ||
           buyer>=int(vehicleCountries.size()) || buyer>=int(profiles.size()) || buyer>=int(stockpiles.size()) ||
           seller<0 || seller>=int(diplomacy.countries.size()) || diplomacy.countries[seller].exportLimit<=0 ||
           !diplomacy.tradeAllowed(buyer,seller) || buyer>=int(research.size()) ||
           !canAcquireResource(buyer,hoi5::vehicleFamily(recipe->design.kind)) ||
           !hoi5::vehicleDesignError(recipe->design,research[buyer]).empty())return 0;
        const double price=found->second.price>0?found->second.price:vehicleAutomaticPrice(*recipe);
        const double space=hoi5::freeStorage(capacities[buyer],stockpiles[buyer],hoi5::vehicleFamily(recipe->design.kind));
        return int(std::floor(std::max(0.,std::min({double(found->second.quantity),double(vehicleStock(seller,model)),
            space,profiles[buyer].budget/price}))));
    }
    bool buyVehicleOffer(int buyer,int seller,int model,int quantity) {
        if(quantity<=0 || quantity>vehiclePurchaseLimit(buyer,seller,model))return false;
        auto found=vehicleOffers.find({seller,model});
        const auto& recipe=*vehicleModels.find(model);
        const auto family=hoi5::vehicleFamily(recipe.design.kind);
        const double price=found->second.price>0?found->second.price:vehicleAutomaticPrice(recipe);
        const double total=quantity*price;
        auto& from=vehicleCountries[seller].stock;
        hoi5::reconcileVehicles(vehicleModels,from,family,hoi5::value(stockpiles[seller],family));
        auto& to=vehicleCountries[buyer].stock;
        hoi5::reconcileVehicles(vehicleModels,to,family,hoi5::value(stockpiles[buyer],family));
        from.models[model]-=quantity;
        to.models[model]+=quantity;
        stockpiles[seller][family]-=quantity;
        stockpiles[buyer][family]+=quantity;
        profiles[seller].budget+=total;
        profiles[buyer].budget-=total;
        if((found->second.quantity-=quantity)==0)vehicleOffers.erase(found);
        exportRevenueEarned.resize(profiles.size());
        importMoneySpent.resize(profiles.size());
        exportRevenueEarned[seller]+=total;
        importMoneySpent[buyer]+=total;
        recordFinance(seller,hoi5::FinanceKind::exports,total);
        recordFinance(buyer,hoi5::FinanceKind::imports,-total);
        if(seller==controlledCountry)strategyCampaign.playerEquipmentDeliveries.emplace(buyer,model);
        return true;
    }
    const hoi5::VehicleRecipe* aircraftWingModel(const hoi5::AirWing& wing) const {
        if(airWingModels.empty() || air.wings.empty())return nullptr;
        // All operational wings belong to the layer. Fixtures may pass an independent wing.
        const auto address=reinterpret_cast<std::uintptr_t>(&wing);
        const auto start=reinterpret_cast<std::uintptr_t>(air.wings.data());
        if(address<start || address-start>=air.wings.size()*sizeof(wing) || (address-start)%sizeof(wing))return nullptr;
        const auto found=airWingModels.find(int((address-start)/sizeof(wing)));
        return found==airWingModels.end()?nullptr:vehicleModels.find(found->second);
    }
    int deployAircraftModel(int owner,int id,int requested,int base=-1) {
        const auto* model=vehicleModels.find(id);
        if(!model || !hoi5::isAircraftModel(model->design.kind) || owner<0 || owner>=int(air.reserves.size()))return -1;
        const int offered=std::min(requested,vehicleStock(owner,id));
        if(offered<=0)return -1;
        const int type=hoi5::aircraftModelType(model->design.kind);
        auto& reserve=air.reserves[owner][type];
        const int opening=reserve;
        reserve=offered;
        const int wing=air.createWing(tiles,owner,type,offered,{},base);
        reserve=opening;
        if(wing<0)return -1;
        const int count=air.wings[wing].count;
        airWingModels[wing]=id;
        stockpiles[owner][hoi5::vehicleFamily(model->design.kind)]-=count;
        vehicleCountries[owner].stock.models[id]-=count;
        return wing;
    }
    int aircraftInterceptorCapacity(const hoi5::AirWing& wing) const {
        const auto* model=aircraftWingModel(wing);
        return model && hoi5::aircraftTypes[wing.type].airSuperiority?wing.count*hoi5::aircraftModelPerformance(model->design).missiles:wing.interceptorCapacity();
    }
    void executeVehicleMarket() {
        std::vector<std::array<double,hoi5::modeledEquipment.size()>> demand(profiles.size());
        const auto demandIndex=[](auto family) {
            return std::size_t(std::ranges::find(hoi5::modeledEquipment,family)-hoi5::modeledEquipment.begin());
        };
        for(int country=0;country<int(air.reserves.size());++country)for(int type:hoi5::configuredAircraftTypes)
            demand[country][demandIndex(hoi5::aircraftTypes[type].key)]=std::max(0.,8.-air.reserves[country][type]);
        for(const auto& wing:air.wings)if(wing.owner>=0 && wing.owner<int(demand.size()))
            for(int type:hoi5::configuredAircraftTypes) {
                auto& needed=demand[wing.owner][demandIndex(hoi5::aircraftTypes[type].key)];
                needed=std::max(0.,needed-wing.typeCount(type));
            }
        for(const auto& unit:divisions)if(unit.owner>=0 && unit.owner<int(demand.size()) && unit.combat.strength>0)
            for(int i=0;i<2;++i) {
                const auto family=i==0?"tank":"old_ifv";
                const double capacity=hoi5::value(unit.design->capacity,family);
                demand[unit.owner][i]+=std::max(0.,capacity-hoi5::value(unit.supplies,family))+capacity*.2;
            }
        for(int country=0;country<int(profiles.size());++country) {
            if(country==controlledCountry)continue;
            for(const auto& [model,amount]:vehicleCountries[country].stock.models) {
                const auto* recipe=vehicleModels.find(model);
                if(!recipe)continue;
                const auto family=hoi5::vehicleFamily(recipe->design.kind);
                const auto i=demandIndex(family);
                const double surplus=std::max(0.,hoi5::value(stockpiles[country],family)-demand[country][i]*1.5-2.);
                const int quantity=int(std::min(std::floor(surplus*.25),double(vehicleStock(country,model))));
                listVehicleOffer(country,model,quantity,0.);
            }
        }
        std::vector<std::pair<int,int>> offers;
        for(const auto& [key,offer]:vehicleOffers)offers.push_back(key);
        std::ranges::sort(offers,[&](const auto& a,const auto& b) {
            const auto evaluation=[&](const auto& key) {
                const auto* recipe=vehicleModels.find(key.second);
                if(!recipe)return std::pair{2.,1e12};
                const double reference=vehicleAutomaticPrice(*recipe);
                const double manual=vehicleOffers.at(key).price;
                const double price=manual>0?manual:reference;
                return std::pair{price/reference,price};
            };
            return evaluation(a)<evaluation(b);
        });
        for(int buyer=0;buyer<int(profiles.size());++buyer) {
            if(buyer==controlledCountry)continue;
            const bool urgent=botAtWar(buyer) || botPreparationTarget(buyer)>=0;
            double remainingBudget=std::max(0.,profiles[buyer].budget)*(urgent?.08:.025);
            if(fiscalBot(buyer) && !hoi5::legacyBotFinance()) {
                const auto envelope=botFiscalEnvelope(buyer);
                // Weekly equipment purchases share the discretionary budget and
                // cannot consume the civilian operating reserve.
                remainingBudget=std::min({remainingBudget,std::max(0.,profiles[buyer].budget-envelope.reserve),
                    std::max(0.,envelope.discretionary-envelope.research)*hoi5::Market::weeklyFraction*.2});
            }
            for(const auto& [seller,model]:offers) {
                const auto found=vehicleOffers.find({seller,model});
                const auto* recipe=vehicleModels.find(model);
                if(found==vehicleOffers.end() || !recipe)continue;
                const auto family=hoi5::vehicleFamily(recipe->design.kind);
                const auto i=demandIndex(family);
                double needed=std::ceil(std::max(0.,demand[buyer][i]-hoi5::value(stockpiles[buyer],family)));
                if(botRearming(buyer)) {
                    bool meetsGoal=true;
                    for(const auto& line:vehicleCountries[buyer].lines)if(const auto* desired=vehicleModels.find(line.model);desired && line.power>0 && hoi5::vehicleFamily(desired->design.kind)==family &&
                        botModelQuality(*recipe)+1e-6<botModelQuality(*desired))meetsGoal=false;
                    if(meetsGoal && botModelQuality(*recipe)>botBaselineModelQuality(recipe->design.kind)+1e-6)
                        needed=std::max(needed,std::ceil(botModernEquipmentNeed(buyer,family)));
                }
                const double reference=vehicleAutomaticPrice(*recipe);
                const double price=found->second.price>0?found->second.price:reference;
                if(price>reference*(urgent?1.45:1.10))continue;
                const int count=int(std::min({needed,std::floor(remainingBudget/price),double(vehiclePurchaseLimit(buyer,seller,model))}));
                if(buyVehicleOffer(buyer,seller,model,count)) {
                    remainingBudget-=count*price;
                    if(hoi5::isAircraftModel(recipe->design.kind) && deployAircraftModel(buyer,model,count)>=0)
                        demand[buyer][i]=std::max(0.,demand[buyer][i]-count);
                }
            }
        }
    }
    void validateResearchVehicles() const {
        if(research.size()>profiles.size() || vehicleCountries.size()>profiles.size() || vehicleModels.recipes.size()>10000)
            throw std::runtime_error("Invalid saved research size");
        for(const auto& state:research) {
            if(state.industryPolicy<0 || state.industryPolicy>2 || (state.industryPolicy && !state.completed.contains("layout1")))throw std::runtime_error("Invalid saved industry policy");
            for(const auto& [group,branch]:state.exclusiveSelections)
                if(std::ranges::none_of(hoi5::researchCatalog(),[&](const auto& t){return t.exclusiveGroup==group && t.branch==branch;}))throw std::runtime_error("Invalid saved exclusive branch");
            for(const auto& t:hoi5::researchCatalog())if(!t.exclusiveGroup.empty() && state.exclusiveConflict(t.id) &&
                (state.completed.contains(t.id) || std::ranges::any_of(state.slots,[&](const auto& s){return s.technology==t.id;})))
                throw std::runtime_error("Conflicting saved research branches");
            for(const auto& id:state.completed)if(!hoi5::researchTechnology(id))throw std::runtime_error("Unknown saved technology");
            std::set<std::string> active;
            for(const auto& slot:state.slots)if(!slot.technology.empty()) {
                const auto* t=hoi5::researchTechnology(slot.technology);
                if(!t || !std::isfinite(slot.hours) || slot.hours<0 || slot.hours>=t->days*24 || state.completed.contains(slot.technology) || !active.insert(slot.technology).second)
                    throw std::runtime_error("Invalid saved research slot");
                for(const auto& id:t->prerequisites)if(!state.completed.contains(id))throw std::runtime_error("Missing saved research prerequisite");
            }
        }
        hoi5::ResearchState all;for(const auto& t:hoi5::researchCatalog())all.completed.insert(t.id);
        if(startingExternalTrade.size()>profiles.size() || std::ranges::any_of(startingExternalTrade,[](double capacity) {
            return !std::isfinite(capacity) || capacity<0 || capacity>1e9;
        }))throw std::runtime_error("Invalid saved external market capacity");
        std::set<int> ids;
        for(const auto& model:vehicleModels.recipes) {
            if(!ids.insert(model.id).second || model.id>=vehicleModels.nextId || model.id<1 ||
               (model.parent && (!vehicleModels.find(model.parent) || model.parent>=model.id)))throw std::runtime_error("Invalid saved vehicle identity");
            const auto expected=hoi5::makeVehicleRecipe(model.id,model.parent,model.name,model.design,all);
            const auto matches=[&](const auto& recipe) {
                if(model.resources!=recipe.resources || model.money!=recipe.money || model.work!=recipe.work)return false;
                for(auto field:{&hoi5::VehiclePerformance::softAttack,&hoi5::VehiclePerformance::frontAttack,&hoi5::VehiclePerformance::topAttack,
                    &hoi5::VehiclePerformance::frontPiercing,&hoi5::VehiclePerformance::topPiercing,&hoi5::VehiclePerformance::frontArmor,
                    &hoi5::VehiclePerformance::topArmor,&hoi5::VehiclePerformance::speed,&hoi5::VehiclePerformance::fuel,&hoi5::VehiclePerformance::reliability})
                    if(model.stats.*field!=recipe.stats.*field)return false;
                return true;
            };
            if(!matches(expected) &&
               !matches(hoi5::makeVehicleRecipe(model.id,model.parent,model.name,model.design,all,false,true)) &&
               !matches(hoi5::makeVehicleRecipe(model.id,model.parent,model.name,model.design,all,true,false,true)) &&
               !matches(hoi5::makeVehicleRecipe(model.id,model.parent,model.name,model.design,all,false,false,true)) &&
               !matches(hoi5::makeVehicleRecipe(model.id,model.parent,model.name,model.design,all,false,true,true)))
                throw std::runtime_error("Invalid saved vehicle recipe or performance");
        }
        for(const auto& [wing,id]:airWingModels) {
            const auto* model=vehicleModels.find(id);
            if(wing<0 || wing>=int(air.wings.size()) || !model || !hoi5::isAircraftModel(model->design.kind) ||
               air.wings[wing].type!=hoi5::aircraftModelType(model->design.kind))
                throw std::runtime_error("Invalid saved aircraft model assignment");
        }
        const auto inventory=[&](const hoi5::VehicleInventory& stock) {
            for(auto [id,count]:stock.models)if(!vehicleModels.find(id) || !std::isfinite(count) || count<0)
                throw std::runtime_error("Invalid saved vehicle inventory");
        };
        for(const auto& [identity,offer]:vehicleOffers) {
            const auto [seller,model]=identity;
            if(seller<0 || seller>=int(vehicleCountries.size()) || !vehicleModels.find(model) ||
               offer.quantity<1 || offer.quantity>1000000000 || !std::isfinite(offer.price) || offer.price<0 || offer.price>1e12)
                throw std::runtime_error("Invalid saved vehicle offer");
        }
        for(const auto& country:vehicleCountries) {
            inventory(country.stock);
            for(int id:country.owned)if(!vehicleModels.find(id))throw std::runtime_error("Invalid saved vehicle ownership");
            for(const auto& line:country.lines)if(!country.owned.contains(line.model) || !std::isfinite(line.power) || line.power<0 || line.power>1e9)
                throw std::runtime_error("Invalid saved vehicle line");
        }
        const auto equipment=[&](const auto& groups) {
            for(const auto& [family,stock]:groups) {
                if(family!="tank" && family!="old_ifv")throw std::runtime_error("Invalid saved vehicle family");
                inventory(stock);
                for(auto [id,count]:stock.models)if(hoi5::vehicleFamily(vehicleModels.find(id)->design.kind)!=family)
                    throw std::runtime_error("Mismatched saved vehicle family");
            }
        };
        for(const auto& unit:divisions)equipment(unit.vehicleEquipment);
        for(const auto& project:training)equipment(project.vehicleEquipment);
    }
    static double equipmentProductionCost(std::string_view key) {
        for(auto equipment:{"tank","old_ifv","vehicles","old_light_artillery","old_light_aa_artillery","light_fighter",
            "multirole_fighter","fighter_bomber","cas_aircraft","attack_helicopter","strategic_bomber","missile_launcher",
            "short_range_aa","medium_range_sam","long_range_sam","radar_unit","ships"})
            if(key==equipment)return hoi5::value(hoi5::TRADE_BASE_PRICES,key);
        return 0;
    }
    double lineProductionCost(std::string_view key) const {
        if(const int id=hoi5::vehicleRecipeId(key))
            if(const auto* model=vehicleModels.find(id)) {
                if(hoi5::vehicleUpgrade(key))if(const auto* from=hoi5::vehicleUpgradeSource(vehicleModels,*model))
                    return std::max(0.,model->money-from->money);
                return model->money;
            }
        return equipmentProductionCost(key);
    }
    void mergePlayerVehicleLines() {
        // Countries managed by AI keep their own model selection policy.
        for(int country=0;country<int(productionPlans.size()) && country<int(vehicleCountries.size());++country) {
            if(humanProduction(country))continue;
            std::erase_if(productionPlans[country],[&](const auto& entry) {
                if(const int id=hoi5::vehicleRecipeId(entry.recipe)) {
                    if(!hoi5::vehicleUpgrade(entry.recipe) && vehicleCountries[country].owned.contains(id) && vehicleModels.find(id))
                        vehicleCountries[country].lines.push_back({id,entry.power});
                    return true;
                }
                return false;
            });
        }
        for(int country=0;country<int(productionPlans.size()) && country<int(vehicleCountries.size());++country) {
            if(!humanProduction(country))continue;
            auto& vehicle=vehicleCountries[country];
            for(const auto& line:vehicle.lines)if(vehicle.owned.contains(line.model) && vehicleModels.find(line.model))
                productionPlans[country].push_back({hoi5::vehicleRecipeKey(line.model),line.power});
            vehicle.lines.clear();
        }
    }
    hoi5::Production fundedProduction(int country,int hours) const {
        auto result=production[country];double money=std::max(0.,profiles[country].budget);
        if(!hoi5::legacyBotFinance() && country!=controlledCountry && fiscalBot(country))
            money=std::min(money,botFiscalEnvelope(country).equipment*hours/720.);
        for(auto& line:result.lines) {
            const double cost=lineProductionCost(line.recipe)*line.plannedUnits*hours/720.;
            if(cost<=0)continue;
            const double fraction=std::min(1.,money/cost);money-=cost*fraction;
            if(fraction<1.)line.limits.push_back("treasury");
            line.plannedUnits*=fraction;
            for(auto& [key,amount]:line.inputs)amount*=fraction;
            for(auto& [key,amount]:line.outputs)amount*=fraction;
        }
        return result;
    }
    int researchLevel(int country,const std::string& branch) const {
        return country>=0 && country<int(research.size())?research[country].level(branch):0;
    }
    double researchIndustryMultiplier(int country) const {
        return 1.+.05*researchLevel(country,"organization")+.08*researchLevel(country,"automation")+.04*researchLevel(country,"concentration");
    }
    static std::string recipeResearch(std::string_view key) {
        if(const auto* recipe=hoi5::productionRecipe(key);recipe && !recipe->technology.empty())
            return std::string(recipe->technology);
        if(key=="light_fighter" || key=="cas_aircraft")return "aviation1";
        if(key=="unguided_rockets")return "bombs1";
        if(key=="short_air_to_air_missile")return "missiles1";
        if(key=="medium_air_to_air_missile")return "guidance2";
        if(key=="manpads_team")return "airdefense1";
        if(key=="multirole_fighter" || key=="fighter_bomber")return "aviation2";
        if(key=="strategic_bomber")return "strategicair1";
        if(key=="attack_helicopter")return "helicopters1";
        if(key=="light_guided_missile")return "missiles1";
        if(key=="guided_bomb")return "bombs2";
        if(key=="glide_bomb" || key=="bunker_buster")return "bombs3";
        if(key=="tactical_cruise_missile")return "cruise1";
        if(key=="small_ballistic_missile" || key=="missile_launcher")return "ballistic1";
        if(key=="heavy_strategic_missile")return "ballistic2";
        if(key=="nuclear_warhead")return "nuclear4";
        if(key=="medium_range_sam")return "airdefense2";
        if(key=="short_range_aa")return "airdefense1";
        if(key=="long_range_sam")return "airdefense3";
        if(key=="radar_unit")return "radar1";
        return {};
    }
    bool canAcquireResource(int country,std::string_view key) const {
        const auto requirement=recipeResearch(key);
        return requirement.empty() || (country>=0 && country<int(research.size()) &&
            research[country].completed.contains(requirement));
    }
    bool changeResourceContract(int country,std::string_view key,bool buy,double delta,double limit) {
        return (!buy || delta<=0 || canAcquireResource(country,key)) &&
            market.changeContract(country,key,buy,delta,limit);
    }
    double vehicleAssignedPower(int country,double total) const {
        if(const auto* bot=fiscalBot(country);bot && botFiscalRecovery(*bot))return 0.;
        double sum=0;if(country>=0 && country<int(vehicleCountries.size()))
            for(const auto& line:vehicleCountries[country].lines)sum+=std::max(0.,line.power);
        return std::clamp(sum,0.,total);
    }
    hoi5::Production buildResearchProduction(const std::vector<Tile>& source,int mapSize,int country,double population,
        const std::set<std::string_view>& technologies,const hoi5::ProductionPlan* plan=nullptr,double efficiency=1.,
        const std::vector<int>* territory=nullptr,const std::vector<int>* offshore=nullptr) const {
        const auto level=[&](const std::string& key){return researchLevel(country,key);};
        const double multiplier=researchIndustryMultiplier(country);
        const double total=hoi5::productionPower(source,country,efficiency*multiplier,territory);
        const double ordinary=std::max(0.,total-vehicleAssignedPower(country,total));
        hoi5::ProductionPlan assignments=plan?*plan:hoi5::startingProductionPlan(ordinary);
        std::set<std::string_view> known=technologies;
        if(country>=0 && country<int(research.size()))for(const auto& id:research[country].completed)known.insert(id);
        std::set<std::string_view> blocked;
        for(auto& a:assignments) {
            const auto required=recipeResearch(a.recipe);
            if(!required.empty() && !known.contains(required)){blocked.insert(a.recipe);a.power=0;}
        }
        std::map<std::string_view,hoi5::Recipe> vehicleRecipes;
        const auto resolve=[&](std::string_view key)->const hoi5::Recipe* {
            const int id=hoi5::vehicleRecipeId(key);
            if(!id)return hoi5::productionRecipe(key);
            if(country<0 || country>=int(vehicleCountries.size()) || !vehicleCountries[country].owned.contains(id))return nullptr;
            if(auto existing=vehicleRecipes.find(key);existing!=vehicleRecipes.end())return &existing->second;
            const auto* vehicle=vehicleModels.find(id);
            if(!vehicle)return nullptr;
            const bool upgrade=hoi5::vehicleUpgrade(key);
            const auto* from=upgrade?hoi5::vehicleUpgradeSource(vehicleModels,*vehicle):nullptr;
            if(upgrade && !from)return nullptr;
            hoi5::Recipe recipe{hoi5::finished,hoi5::industry,"military","",1.,{},{{hoi5::vehicleFamily(vehicle->design.kind),1.}},key,
                vehicle->work*(upgrade?.5:1.)};
            for(const auto& [material,amount]:vehicle->resources)
                if(auto stable=hoi5::TRADE_BASE_PRICES.find(material);stable!=hoi5::TRADE_BASE_PRICES.end())
                    if(const double need=hoi5::vehicleUpgradeMaterial(from,material,amount);need>0.)recipe.inputs[stable->first]=need;
            if(from)recipe.inputs[hoi5::vehicleRecipeKey(from->id)]=1.;
            return &vehicleRecipes.emplace(key,std::move(recipe)).first->second;
        };
        auto result=hoi5::buildProduction(source,mapSize,country,population,known,&assignments,
            total>0?efficiency*multiplier*ordinary/total:0.,territory,offshore,resolve);
        for(auto& line:result.lines) {
            if(blocked.contains(line.recipe))line.limits.push_back("technology");
            double input=1.-.03*level("precision");
            if(line.recipe=="steel")input*=1.-.04*level("metallurgy");
            if(line.recipe=="attack_helicopter")input*=1.-.04*std::max(0,level("helicopters")-1);
            if((line.recipe=="light_fighter" || line.recipe=="multirole_fighter" || line.recipe=="fighter_bomber" || line.recipe=="cas_aircraft") && level("aviation")>=3)input*=.96;
            for(auto& [key,amount]:line.inputs)if(!hoi5::vehicleRecipeId(key))amount*=input;
        }
        auto& passive=result.passive;
        // Refineries are automatic building production, not assignable industry lines.
        if(level("refining")>0)for(auto key:{"refined_fuel","chemicals"})
            if(auto found=passive[hoi5::semiFinished].outputs.find(key);found!=passive[hoi5::semiFinished].outputs.end())found->second*=1.+.05*level("refining");
        for(auto& [key,amount]:passive[hoi5::raw].outputs)
            amount*=key=="food"?1.+.05*level("agronomy")+.05*level("mechanization")+.05*level("farming"):
                                  1.+.06*level("mining");
        passive[hoi5::agriculture].outputs["food"]*=1.+level("fertilizers")/6.+.05*level("farming");
        passive[hoi5::agriculture].inputs["fertilizer"]*=1.-.05*level("fertilizers")-.05*level("farming");
        static_cast<std::array<hoi5::ProductionFlows,hoi5::productionStages>&>(result)=passive;
        for(const auto& line:result.lines) {
            const auto* recipe=resolve(line.recipe);if(!recipe)continue;
            for(auto [key,amount]:line.inputs)result[recipe->stage].inputs[key]+=amount;
            for(auto [key,amount]:line.outputs)result[recipe->stage].outputs[key]+=amount;
        }
        return result;
    }
    int createVehicleModel(int country,std::string name,const hoi5::VehicleDesign& design,int parent=0) {
        ensureResearch();
        if(country<0 || country>=int(profiles.size()))throw std::invalid_argument("Неизвестная страна");
        if(parent && !vehicleCountries[country].owned.contains(parent))throw std::invalid_argument("Чужая модель");
        const int id=vehicleModels.create(std::move(name),design,research[country],parent);
        vehicleCountries[country].owned.insert(id);
        if(parent) {
            for(auto& line:vehicleCountries[country].lines)if(line.model==parent)line.model=id;
            if(country<int(productionPlans.size()))for(auto& line:productionPlans[country])
                if(hoi5::vehicleRecipeId(line.recipe)==parent && !hoi5::vehicleUpgrade(line.recipe))line.recipe=hoi5::vehicleRecipeKey(id);
        }
        return id;
    }
    // Temporarily represent old hulls as a distinct stock in the same storage bucket.
    // Consuming a hull frees its space before the common production step stores outputs.
    std::map<std::string_view,std::string_view> splitUpgradeStock(int country,const hoi5::Production& model,hoi5::Stockpile& opening) const {
        std::map<std::string_view,std::string_view> hulls;
        for(const auto& line:model.lines)if(hoi5::vehicleUpgrade(line.recipe))
            for(const auto& [key,amount]:line.inputs)if(const int id=hoi5::vehicleRecipeId(key)) {
                const auto* source=vehicleModels.find(id);
                if(!source || hulls.contains(key))continue;
                const auto family=hoi5::vehicleFamily(source->design.kind);
                const auto& tagged=vehicleCountries[country].stock.models;
                const auto held=tagged.find(id);
                const double amountHeld=held==tagged.end()?0.:std::max(0.,held->second);
                const double generic=std::max(0.,hoi5::value(opening,family));
                const double moved=std::min(amountHeld,generic);
                opening[family]-=moved;
                opening[key]=moved;
                hulls.emplace(key,family);
            }
        return hulls;
    }
    void advanceVehicleProduction(int hours) {
        ensureResearch();
        for(int country=0;country<int(profiles.size());++country) {
            auto& state=vehicleCountries[country];
            if((state.lines.empty() && state.stock.models.empty()) || country>=int(stockpiles.size()) || country>=int(capacities.size()))continue;
            auto& stock=stockpiles[country];
            for(auto family:{"tank","old_ifv"})hoi5::reconcileVehicles(vehicleModels,state.stock,family,hoi5::value(stock,family));
            const double total=hoi5::productionPower(tiles,country,profiles[country].industryEfficiency)*
                researchIndustryMultiplier(country);
            double free=total;
            double funded=std::max(0.,profiles[country].budget);
            if(!hoi5::legacyBotFinance() && country!=controlledCountry && fiscalBot(country))
                funded=std::min(funded,botFiscalEnvelope(country).vehicles*hours/720.);
            for(auto& line:state.lines) {
                line.actual=line.moneySpent=0;line.limit.clear();
                const auto* model=vehicleModels.find(line.model);if(!model || !state.owned.contains(line.model)){line.limit="Неизвестная модель";continue;}
                const double power=std::min(free,std::max(0.,line.power));free-=power;
                auto recipe=*model;
                const double economy=1.-.03*researchLevel(country,"precision");
                for(auto& [key,amount]:recipe.resources)amount*=economy;
                std::map<std::string,double> resources;for(auto [key,amount]:recipe.resources)resources[key]=hoi5::value(stock,key);
                const double before=profiles[country].budget;
                const auto family=hoi5::vehicleFamily(recipe.design.kind);
                const double capacity=hoi5::freeStorage(capacities[country],stock,family);
                const double available=funded;
                line.actual=hoi5::produceVehicles(recipe,power,hours,capacity,funded,resources,state.stock);
                profiles[country].budget-=available-funded;
                line.moneySpent=before-profiles[country].budget;
                for(auto [key,amount]:recipe.resources) {
                    // Resource keys refer to the immutable registry, not the temporary copy.
                    const auto stable=hoi5::TRADE_BASE_PRICES.find(key);if(stable!=hoi5::TRADE_BASE_PRICES.end())stock[stable->first]=resources[key];
                }
                stock[family]+=line.actual;
                const double planned=power*hours/(720.*recipe.work);
                if(line.actual+1e-8<planned)line.limit=capacity<=0?"Склад заполнен":profiles[country].budget<recipe.money?"Недостаточно денег":"Недостаточно ресурсов";
                if(power<line.power)line.limit="Недостаточно мощности";
            }
        }
    }
    int researchDefenseChannels(int owner,int channels) const {
        return channels+std::max(0,researchLevel(owner,"airdefense")-1);
    }
    void takeVehicleEquipment(int country,std::string_view family,double amount,double before,
                              std::map<std::string,hoi5::VehicleInventory>& destination) {
        if((family!="tank" && family!="old_ifv") || country<0 || country>=int(vehicleCountries.size()) || amount<=0)return;
        hoi5::transferVehicles(vehicleModels,vehicleCountries[country].stock,destination[std::string(family)],family,amount,before);
    }
    void refitVehicleEquipment(Division& unit,int hours) {
        if(hours<=0 || unit.owner<0 || unit.owner>=int(vehicleCountries.size()) || unit.owner>=int(stockpiles.size()) ||
            unit.battle>=0 || !unit.route.empty() || unit.lastSupplyRatio<.25 || unit.combat.strength<=0)return;
        if(!contains(unit.q,unit.r))return;
        const int host=at(unit.q,unit.r).owner;
        if(host!=unit.owner && (host<0 || !diplomacy.allied(unit.owner,host)))return;
        auto& national=vehicleCountries[unit.owner].stock;
        const auto quality=[](const hoi5::VehiclePerformance& s){return s.frontArmor+s.frontAttack+s.topAttack+s.frontPiercing*.3+s.speed*3;};
        std::vector<int> candidates;for(auto [id,count]:national.models)if(count>0)candidates.push_back(id);
        if(candidates.empty())return;
        std::ranges::sort(candidates,[&](int a,int b){return quality(vehicleModels.find(a)->stats)>quality(vehicleModels.find(b)->stats);});
        for(auto family:{"tank","old_ifv"}) {
            const double held=hoi5::value(unit.supplies,family),required=hoi5::value(unit.design->capacity,family);
            if(held<=0 || required<=0)continue;
            hoi5::reconcileVehicles(vehicleModels,national,family,hoi5::value(stockpiles[unit.owner],family));
            auto& equipment=unit.vehicleEquipment[family];hoi5::reconcileVehicles(vehicleModels,equipment,family,held);
            double remaining=required*.02*hours/24.*unit.lastSupplyRatio;
            double untagged=std::max(0.,held-hoi5::vehicleCount(vehicleModels,equipment,family));
            for(int id:candidates) {
                if(remaining<=0)break;
                const auto* fresh=vehicleModels.find(id);if(!fresh || hoi5::vehicleFamily(fresh->design.kind)!=family || remaining<=0)continue;
                if(national.models[id]<=0)continue;
                const double score=quality(fresh->stats);
                const auto& baseline=hoi5::baselineVehiclePerformance(family==std::string_view("tank")?hoi5::VehicleKind::tank:hoi5::VehicleKind::ifv);
                if(score>quality(baseline)+1e-6) {
                    const double moved=std::min({remaining,untagged,std::max(0.,national.models[id])});
                    national.models[id]-=moved;equipment.models[id]+=moved;remaining-=moved;untagged-=moved;
                }
                for(auto& [oldId,count]:equipment.models)if(oldId!=id && count>0 && remaining>0) {
                    const auto* oldModel=vehicleModels.find(oldId);if(!oldModel || quality(oldModel->stats)+1e-6>=score)continue;
                    const double moved=std::min({remaining,count,std::max(0.,national.models[id])});
                    count-=moved;national.models[oldId]+=moved;national.models[id]-=moved;equipment.models[id]+=moved;remaining-=moved;
                }
            }
        }
    }
    void refreshVehicleCombat(Division& unit) {
        if(unit.vehicleEquipment.empty())return;
        const bool hasModels=std::ranges::any_of(unit.vehicleEquipment,[](const auto& group){return std::ranges::any_of(group.second.models,[](const auto& model){return model.second>0;});});
        bool hasBonus=false;
        for(auto field:{&hoi5::CombatStats::softAttack,&hoi5::CombatStats::frontAttack,&hoi5::CombatStats::topAttack,
                       &hoi5::CombatStats::frontPiercing,&hoi5::CombatStats::topPiercing,&hoi5::CombatStats::frontArmor,&hoi5::CombatStats::topArmor})hasBonus|=unit.vehicleBonus.*field!=0;
        if(!hasModels && !hasBonus && unit.vehicleFuelMultiplier==1.)return;
        for(auto field:{&hoi5::CombatStats::softAttack,&hoi5::CombatStats::frontAttack,&hoi5::CombatStats::topAttack,
                       &hoi5::CombatStats::frontPiercing,&hoi5::CombatStats::topPiercing,&hoi5::CombatStats::frontArmor,&hoi5::CombatStats::topArmor}) {
            unit.combat.*field-=unit.vehicleBonus.*field;unit.vehicleBonus.*field=0;
        }
        double speedDelta=0,fuelDelta=0;
        const double tankCapacity=hoi5::value(unit.design->capacity,"tank"),ifvCapacity=hoi5::value(unit.design->capacity,"old_ifv");
        const double capacity=tankCapacity+ifvCapacity;
        if(capacity<=0){unit.vehicleFuelMultiplier=1.;return;}
        for(auto& [family,inventory]:unit.vehicleEquipment) {
            const double required=hoi5::value(unit.design->capacity,family);if(required<=0)continue;
            hoi5::reconcileVehicles(vehicleModels,inventory,family,hoi5::value(unit.supplies,family));
            for(auto [id,count]:inventory.models) {
                const auto* r=vehicleModels.find(id);if(!r || count<=0)continue;
                const auto& baseline=hoi5::baselineVehiclePerformance(r->design.kind);
                const double weight=std::clamp(count/required,0.,1.)*required/capacity*unit.design->combat.vehicles;
                const auto add=[&](double hoi5::CombatStats::* field,double actual,double base) {
                    const double baselineValue=unit.combat.*field;
                    unit.vehicleBonus.*field+=baselineValue*weight*(actual-base)/std::max(1.,base);
                };
                add(&hoi5::CombatStats::softAttack,r->stats.softAttack,baseline.softAttack);
                add(&hoi5::CombatStats::frontAttack,r->stats.frontAttack,baseline.frontAttack);
                // A baseline vehicle has no top-attack module: use its frontal attack as the reference scale.
                unit.vehicleBonus.topAttack+=unit.combat.frontAttack*weight*(r->stats.topAttack-baseline.topAttack)/std::max(1.,baseline.frontAttack);
                add(&hoi5::CombatStats::frontPiercing,r->stats.frontPiercing,baseline.frontPiercing);
                add(&hoi5::CombatStats::topPiercing,r->stats.topPiercing,baseline.topPiercing);
                add(&hoi5::CombatStats::frontArmor,r->stats.frontArmor,baseline.frontArmor);
                add(&hoi5::CombatStats::topArmor,r->stats.topArmor,baseline.topArmor);
                speedDelta+=weight*(r->stats.speed/baseline.speed-1.);
                fuelDelta+=weight*(r->stats.fuel/baseline.fuel-1.);
            }
        }
        for(auto field:{&hoi5::CombatStats::softAttack,&hoi5::CombatStats::frontAttack,&hoi5::CombatStats::topAttack,
                       &hoi5::CombatStats::frontPiercing,&hoi5::CombatStats::topPiercing,&hoi5::CombatStats::frontArmor,&hoi5::CombatStats::topArmor})
            unit.combat.*field=std::max(0.,unit.combat.*field+unit.vehicleBonus.*field);
        unit.speed=unit.design->speed*std::clamp(1.+speedDelta,.4,2.);
        unit.vehicleFuelMultiplier=std::clamp(1.+fuelDelta,.5,3.);
    }
