// Included inside World: simulation integration for national research and vehicle models.
    void ensureResearch() {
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
    std::vector<std::pair<std::string,double>> botResearchTargets(int owner) const {
        using Course=hoi5::BotCourse;
        const auto bot=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);
        const auto course=bot==supplyBots.end()?Course::development:bot->course.first;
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
        if(course==Course::defense) {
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
        return targets;
    }
    bool planResearchBots() {
        bool changed=false;
        for(int owner=0;owner<int(profiles.size());++owner) {
            if(owner==controlledCountry || profiles[owner].budget<=0 || owner>=int(treasury.size()))continue;
            if(std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner)==supplyBots.end())continue;
            const double limit=hoi5::legacyBotFinance()?std::max(std::max(0.,taxedTreasury(owner).operatingBalance())/30.*.08,profiles[owner].budget/720.):
                botFiscalEnvelope(owner).discretionary*.15/30.;
            const auto targets=botResearchTargets(owner);
            double spending=0;for(const auto& slot:research[owner].slots)if(const auto* t=hoi5::researchTechnology(slot.technology))spending+=t->dailyCost;
            for(int slot=0;slot<4;++slot)if(research[owner].slots[slot].technology.empty()) {
                const hoi5::ResearchTechnology* chosen=nullptr;double best=-1e9;
                for(const auto& [target,weight]:targets) {
                    const auto id=nextResearchPrerequisite(owner,target);const auto* t=hoi5::researchTechnology(id);
                    if(t && spending+t->dailyCost<=limit && profiles[owner].budget>60*(spending+t->dailyCost) && weight>best){chosen=t;best=weight;}
                }
                if(!chosen)for(const auto& t:hoi5::researchCatalog())if(research[owner].available(t.id) && spending+t.dailyCost<=limit && profiles[owner].budget>60*(spending+t.dailyCost)) {
                    const double score=(t.group==hoi5::ResearchGroup::industry?8.:t.group==hoi5::ResearchGroup::science?6.:botAtWar(owner)?10.:3.)-t.tier;
                    if(score>best){chosen=&t;best=score;}
                }
                if(chosen){research[owner].start(slot,chosen->id);spending+=chosen->dailyCost;}
            }
            std::vector<std::pair<int,double>> before;for(const auto& line:vehicleCountries[owner].lines)before.emplace_back(line.model,line.power);
            planBotVehicleModels(owner);
            std::vector<std::pair<int,double>> after;for(const auto& line:vehicleCountries[owner].lines)after.emplace_back(line.model,line.power);
            changed|=before!=after;
        }
        return changed;
    }
    void planBotVehicleModels(int owner) {
        if(owner==controlledCountry || owner<0 || owner>=int(stockpiles.size()) || profiles[owner].budget<100000)return;
        const auto bot=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);
        const auto course=bot==supplyBots.end()?hoi5::BotCourse::development:bot->course.first;
        const bool defensive=course==hoi5::BotCourse::defense || course==hoi5::BotCourse::deterrence;
        const bool recovery=course==hoi5::BotCourse::recovery;
        const bool offensive=course==hoi5::BotCourse::warPreparation || botAtWar(owner);
        std::array<double,2> demand{};
        for(const auto& unit:divisions)if(unit.owner==owner && unit.combat.strength>0) {
            demand[0]+=hoi5::value(unit.design->capacity,"tank");demand[1]+=hoi5::value(unit.design->capacity,"old_ifv");
        }
        const double total=hoi5::productionPower(tiles,owner,profiles[owner].industryEfficiency)*researchIndustryMultiplier(owner);
        const double allowance=total*(recovery?.05:offensive?.18:.12);
        auto& country=vehicleCountries[owner];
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
            if(hoi5::value(stockpiles[owner],"electronics")<20){d.atgm=0;d.topAttack=false;}
            if(hoi5::value(stockpiles[owner],"chemicals")<20){d.reactive=false;d.armor=std::min(2,d.armor);}
            if(!defensive && !offensive && recovery){d.armor=1;d.roof=0;d.atgm=0;d.reactive=false;d.topAttack=false;}
            if(d.chassis==1 && d.engine==1 && d.armor==1 && d.gun==1 && d.roof==0 && !d.atgm && !d.reactive)continue;
            if(!hoi5::vehicleDesignError(d,research[owner]).empty())continue;
            const std::string_view key=family==0?"tank":"old_ifv";
            auto line=std::ranges::find_if(country.lines,[&](const auto& l){const auto* r=vehicleModels.find(l.model);return r && hoi5::vehicleFamily(r->design.kind)==key;});
            const int parent=line==country.lines.end()?0:line->model;
            int model=parent;
            if(!model || !(vehicleModels.find(model)->design==d)) {
                model=createVehicleModel(owner,"ИИ · "+hoi5::vehicleKindName(d.kind)+" · "+std::to_string(vehicleModels.nextId),d,parent);
                line=std::ranges::find(country.lines,model,&hoi5::VehicleLine::model);
                if(line==country.lines.end()){country.lines.push_back({model,0});line=std::prev(country.lines.end());}
            }
            const auto& recipe=*vehicleModels.find(model);
            const double share=demand[family]/std::max(1.,demand[0]+demand[1]);
            const double financial=profiles[owner].budget/120.*recipe.work/recipe.money;
            line->power=std::max(0.,std::min(allowance*share,financial));
            if(hoi5::vehicleCount(vehicleModels,country.stock,key)>demand[family]*1.5)line->power=0;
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
        std::set<int> ids;
        for(const auto& model:vehicleModels.recipes) {
            if(!ids.insert(model.id).second || model.id>=vehicleModels.nextId || model.id<1 ||
               (model.parent && (!vehicleModels.find(model.parent) || model.parent>=model.id)))throw std::runtime_error("Invalid saved vehicle identity");
            const auto expected=hoi5::makeVehicleRecipe(model.id,model.parent,model.name,model.design,all);
            if(model.resources!=expected.resources || model.money!=expected.money || model.work!=expected.work)
                throw std::runtime_error("Invalid saved vehicle recipe");
            for(auto field:{&hoi5::VehiclePerformance::softAttack,&hoi5::VehiclePerformance::frontAttack,&hoi5::VehiclePerformance::topAttack,
                &hoi5::VehiclePerformance::frontPiercing,&hoi5::VehiclePerformance::topPiercing,&hoi5::VehiclePerformance::frontArmor,
                &hoi5::VehiclePerformance::topArmor,&hoi5::VehiclePerformance::speed,&hoi5::VehiclePerformance::fuel,&hoi5::VehiclePerformance::reliability})
                if(model.stats.*field!=expected.stats.*field)throw std::runtime_error("Invalid saved vehicle statistics");
        }
        const auto inventory=[&](const hoi5::VehicleInventory& stock) {
            for(auto [id,count]:stock.models)if(!vehicleModels.find(id) || !std::isfinite(count) || count<0)
                throw std::runtime_error("Invalid saved vehicle inventory");
        };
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
    hoi5::Production fundedProduction(int country,int hours) const {
        auto result=production[country];double money=std::max(0.,profiles[country].budget);
        if(!hoi5::legacyBotFinance() && country!=controlledCountry && fiscalBot(country))
            money=std::min(money,botFiscalEnvelope(country).equipment*hours/720.);
        for(auto& line:result.lines) {
            const double cost=equipmentProductionCost(line.recipe)*line.plannedUnits*hours/720.;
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
    double vehicleAssignedPower(int country,double total) const {
        double sum=0;if(country>=0 && country<int(vehicleCountries.size()))
            for(const auto& line:vehicleCountries[country].lines)sum+=std::max(0.,line.power);
        return std::clamp(sum,0.,total);
    }
    hoi5::Production buildResearchProduction(const std::vector<Tile>& source,int mapSize,int country,double population,
        const std::set<std::string_view>& technologies,const hoi5::ProductionPlan* plan=nullptr,double efficiency=1.,
        const std::vector<int>* territory=nullptr,const std::vector<int>* offshore=nullptr) const {
        const auto level=[&](const std::string& key){return researchLevel(country,key);};
        const double multiplier=researchIndustryMultiplier(country);
        const double total=hoi5::productionPower(source,country,efficiency*multiplier);
        const double ordinary=std::max(0.,total-vehicleAssignedPower(country,total));
        hoi5::ProductionPlan assignments=plan?*plan:hoi5::startingProductionPlan(ordinary);
        std::set<std::string_view> known=technologies;
        if(country<int(research.size()))for(const auto& id:research[country].completed)known.insert(id);
        std::set<std::string_view> blocked;
        for(auto& a:assignments) {
            const auto required=recipeResearch(a.recipe);
            if(!required.empty() && !known.contains(required)){blocked.insert(a.recipe);a.power=0;}
        }
        auto result=hoi5::buildProduction(source,mapSize,country,population,known,&assignments,
            total>0?efficiency*multiplier*ordinary/total:0.,territory,offshore);
        for(auto& line:result.lines) {
            if(blocked.contains(line.recipe))line.limits.push_back("technology");
            double input=1.-.03*level("precision");
            if(line.recipe=="steel")input*=1.-.04*level("metallurgy");
            if(line.recipe=="attack_helicopter")input*=1.-.04*std::max(0,level("helicopters")-1);
            if((line.recipe=="light_fighter" || line.recipe=="multirole_fighter" || line.recipe=="fighter_bomber" || line.recipe=="cas_aircraft") && level("aviation")>=3)input*=.96;
            for(auto& [key,amount]:line.inputs)amount*=input;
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
            const auto* recipe=hoi5::productionRecipe(line.recipe);if(!recipe)continue;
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
        if(parent)for(auto& line:vehicleCountries[country].lines)if(line.model==parent)line.model=id;
        return id;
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
