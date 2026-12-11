#pragma once
inline int checkResearchIntegration(const std::filesystem::path& output,bool ui=false) {
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    auto world=generateWorld(20,2,149987,1);world.ensureResearch();
    for(const auto& production:world.production)for(auto recipe:{"steel","chemicals","copper_wire","machinery",
        "construction_goods","consumer_goods","fertilizer","electronics"}) {
        const auto line=std::ranges::find(production.lines,recipe,&hoi5::ProductionLine::recipe);
        check(line!=production.lines.end() && line->plannedUnits>0.,"New campaign omitted a starter commodity line");
    }
    {
        auto notification=world;
        const int player=notification.controlledCountry;
        const auto* technology=hoi5::researchTechnology("organization1");
        auto& state=notification.research[player];
        state.completed.erase(technology->id);
        check(state.start(0,technology->id),"Could not start notification fixture");
        state.slots[0].hours=technology->days*24.-1.;
        notification.profiles[player].budget=1e9;
        notification.advance(6);
        const auto* item=notification.news.latestImportant(player,"research_completed",0);
        check(item && item->title==technology->name &&
              !notification.news.latestImportant((player+1)%int(notification.profiles.size()),"research_completed",0),
            "Research completion did not publish a private important notification");
    }
    world.vehicleModels={};world.vehicleCountries.assign(world.profiles.size(),{});
    for(const auto& t:hoi5::researchCatalog())if(t.exclusiveGroup.empty())world.research[0].completed.insert(t.id);
    world.research[0].slots={};
    world.tiles[world.capitals[0]].buildings[hoi5::industry].area=4;
    world.profiles[0].budget=1e9;
    world.rebuildEconomy();
    for(auto key:{"steel","machinery","electronics","chemicals","composite_materials","advanced_electronics","high_speed_electronics"})world.stockpiles[0][key]=100000;
    world.capacities[0]["finished"]=1e9;world.capacities[0]["semi_finished"]=1e9;
    hoi5::VehicleDesign base;
    const int original=world.createVehicleModel(0,"Танк базовый",base);
    auto design=base;design.chassis=3;design.armor=3;design.gun=3;design.roof=2;design.engine=3;design.atgm=2;design.topAttack=true;design.reactive=true;
    const int modern=world.createVehicleModel(0,"Танк модернизированный",design,original);
    check(world.vehicleModels.find(original)->design.armor==1,"Editing modified old vehicles");
    world.vehicleCountries[0].lines.push_back({modern,100});
    const double money=world.profiles[0].budget;
    const double genericBefore=hoi5::value(world.stockpiles[0],"tank");
    world.advanceVehicleProduction(720);
    const auto& line=world.vehicleCountries[0].lines.front();
    check(line.actual>0 && line.moneySpent>0,"Vehicle production did not run");
    check(std::abs(world.profiles[0].budget-(money-line.moneySpent))<1e-6,"Vehicle payment mismatch");
    check(std::abs(hoi5::value(world.stockpiles[0],"tank")-genericBefore-line.actual)<1e-7,"Model and generic stock mismatch");
    const auto model=world.buildResearchProduction(world.tiles,world.size,0,world.profiles[0].population,{},&world.productionPlans[0],world.profiles[0].industryEfficiency);
    const double total=hoi5::productionPower(world.tiles,0,world.profiles[0].industryEfficiency)*1.26;
    check(std::abs(model.totalPower-std::max(0.,total-100))<1e-6,"Model production double-counted power");
    auto shared=world;
    const auto modelKey=hoi5::vehicleRecipeKey(modern);
    shared.productionPlans[0]={{"steel",total}};
    shared.rebuildEconomy();
    check(shared.vehicleCountries[0].lines.empty() && shared.productionPlans[0].back().recipe==modelKey &&
          shared.production[0].lines.back().availablePower==0.,"Legacy line escaped the shared priority queue");
    hoi5::moveProductionLine(shared.productionPlans[0],1,0);
    shared.rebuildEconomy();
    check(shared.production[0].lines.front().availablePower==100. &&
          std::abs(shared.production[0].lines.back().availablePower-(total-100.))<1e-6,
          "Model and steel do not share capacity in queue order");
    const double openingModel=shared.vehicleCountries[0].stock.models.at(modern);
    shared.advance(6);
    check(shared.vehicleCountries[0].stock.models.at(modern)>openingModel &&
          shared.productionReports[0].front().recipe==modelKey,"Common production step did not store tagged vehicles");
    auto conversion=world;
    const auto upgradeKey=hoi5::vehicleRecipeKey(modern,true);
    conversion.vehicleCountries[0].lines.clear();
    conversion.productionPlans[0]={{upgradeKey,100.}};
    conversion.vehicleCountries[0].stock.models[original]=5.;
    conversion.stockpiles[0]["tank"]=5.+conversion.vehicleCountries[0].stock.models[modern];
    conversion.rebuildEconomy();
    const auto& upgrade=conversion.production[0].lines.front();
    const double units=200./conversion.vehicleModels.find(modern)->work;
    check(std::abs(upgrade.plannedUnits-units)<1e-8 &&
          std::abs(hoi5::value(upgrade.inputs,hoi5::vehicleRecipeKey(original))-units)<1e-8,
          "Upgrade did not use half the work and one hull per unit");
    const double expectedSteel=hoi5::vehicleUpgradeMaterial(conversion.vehicleModels.find(original),"steel",
        conversion.vehicleModels.find(modern)->resources.at("steel"))*(1.-.03*conversion.researchLevel(0,"precision"))*units;
    check(std::abs(hoi5::value(upgrade.inputs,"steel")-expectedSteel)<1e-8,"Upgrade should consume only the material delta");
    const double oldCount=conversion.vehicleCountries[0].stock.models.at(original);
    const double newCount=conversion.vehicleCountries[0].stock.models.at(modern);
    const double familyCount=hoi5::value(conversion.stockpiles[0],"tank");
    conversion.advance(6);
    const auto& converted=conversion.vehicleCountries[0].stock.models;
    const double moved=oldCount-converted.at(original);
    check(moved>0 && std::abs(converted.at(modern)-newCount-moved)<1e-8 &&
          std::abs(hoi5::value(conversion.stockpiles[0],"tank")-familyCount)<1e-8 &&
          !conversion.stockpiles[0].contains(hoi5::vehicleRecipeKey(original)),
          "Upgrade must replace the exact old model and preserve total equipment stock");
    hoi5::ProductionPlan electronics{{"advanced_electronics",20},{"high_speed_electronics",20}};
    const auto locked=world.buildResearchProduction(world.tiles,world.size,1,world.profiles[1].population,{},&electronics);
    check(std::ranges::all_of(locked.lines,[](const auto& entry){return entry.plannedUnits==0;}),
        "Unresearched electronics production was allowed");
    const auto unlocked=world.buildResearchProduction(world.tiles,world.size,0,world.profiles[0].population,{},&electronics);
    check(hoi5::value(unlocked[hoi5::semiFinished].inputs,"advanced_electronics")>0 &&
          hoi5::value(unlocked[hoi5::semiFinished].outputs,"high_speed_electronics")>0,
          "Advanced electronics production chain is missing");
    world.research[0].industryPolicy=1;
    world.research[0].completed.insert("concentration1");world.research[0].completed.insert("concentration2");
    world.research[0].exclusiveSelections["industrial_layout"]="concentration";
    check(std::abs(world.researchIndustryMultiplier(0)-1.34)<1e-9,"Concentrated industry bonus missing");
    const auto switchFee=world.research[0].exclusiveSwitchFee("dispersion1"),beforeSwitch=world.profiles[0].budget;
    check(world.switchResearchBranch(0,0,"dispersion1"),"World could not switch exclusive branches");
    check(std::abs(world.profiles[0].budget-beforeSwitch+switchFee)<1e-7 && std::abs(world.researchIndustryMultiplier(0)-1.26)<1e-9,"Branch switch retained old bonuses or charged the wrong fee");
    world.research[0].slots={};
    Division unit;unit.owner=0;unit.q=world.capitals[0]%world.size;unit.r=world.capitals[0]/world.size;
    unit.design=&hoi5::divisionTemplates[1];unit.combat=unit.design->combat;unit.supplies=unit.design->capacity;
    unit.speed=unit.design->speed;unit.manpower=unit.design->manpower;unit.maxOrganization=unit.design->organization;
    unit.vehicleEquipment["tank"].models[modern]=12;
    const double armor=unit.combat.frontArmor;
    world.refreshVehicleCombat(unit);const double upgradedArmor=unit.combat.frontArmor;
    check(upgradedArmor>armor,"New tank armor did not affect division");
    const auto combat=unit.combat;world.refreshVehicleCombat(unit);
    check(std::abs(combat.frontArmor-unit.combat.frontArmor)<1e-10,"Vehicle bonuses accumulated every tick");
    unit.consume("tank",12);
    check(std::abs(unit.vehicleEquipment["tank"].models[modern]-11.4)<1e-8,"Losses did not remove model share");
    unit.vehicleEquipment["tank"].models.clear();world.refreshVehicleCombat(unit);
    check(std::abs(unit.combat.frontArmor-armor)<1e-9,"Removed equipment left permanent bonus");
    unit.vehicleEquipment["tank"].models[modern]=12;world.refreshVehicleCombat(unit);
    world.divisions.push_back(unit);
    TrainingProject training{0,world.capitals[0],1,0,0,world.nextTrainingId++};
    training.vehicleEquipment["tank"].models[modern]=3;
    world.training.push_back(training);
    world.ensureDemographics();world.rebuildEconomy();
    world.vehicleCountries[0].stock.models[original]=3.;
    world.vehicleCountries[0].stock.models[modern]=8.;
    world.stockpiles[0]["tank"]=21.;
    world.stockpiles[1]["tank"]=0.;
    world.capacities[1]["finished"]=1e9;
    world.profiles[1].budget=1e9;
    check(world.untaggedMarketStock(0,"tank")==10.,"Generic market could sell tagged stock");
    check(world.listVehicleOffer(0,original,3,20000.),"Could not list the original model");
    const auto buyerFunds=world.profiles[1].budget;
    check(world.listVehicleOffer(0,modern,2,20000.),"Could not list the advanced model");
    check(!world.buyVehicleOffer(1,0,modern,1) && world.profiles[1].budget==buyerFunds,
        "An exact-model order bypassed research");
    check(world.listVehicleOffer(0,modern,0,0.),"Could not remove the test offer");
    check(!world.buyVehicleOffer(1,0,original,4) && world.profiles[1].budget==buyerFunds,
        "An oversized order changed the budget");
    check(world.buyVehicleOffer(1,0,original,2),"Could not purchase a specific model");
    check(world.vehicleCountries[1].stock.models.at(original)==2. &&
          !world.vehicleCountries[1].stock.models.contains(modern) &&
          world.vehicleCountries[0].stock.models.at(modern)==8. &&
          world.stockpiles[0].at("tank")==19. && world.stockpiles[1].at("tank")==2. &&
          world.profiles[1].budget==buyerFunds-40000.,
          "Market purchase changed the model or did not settle the sale");
    hoi5::VehicleDesign jet;
    jet.kind=hoi5::VehicleKind::multirole;
    jet.engine=2;jet.roof=1;jet.reactive=true;jet.gun=4;jet.topAttack=true;jet.atgm=1;
    check(!hoi5::vehicleDesignError(jet,{}).empty(),"Aircraft upgrades ignored research");
    const int jetId=world.createVehicleModel(0,"Двухдвигательный испытательный",jet);
    auto singleJet=jet;singleJet.reactive=false;
    const auto twin=hoi5::aircraftModelPerformance(jet), single=hoi5::aircraftModelPerformance(singleJet);
    check(twin.thrust>single.thrust && twin.emptyMass>single.emptyMass && twin.reliability>single.reliability,
        "Twin engines did not change the aircraft design");
    world.vehicleCountries[0].stock.models[jetId]=4.;
    world.stockpiles[0]["multirole_fighter"]=4.;
    check(world.untaggedMarketStock(0,"multirole_fighter")==0. &&
          world.listVehicleOffer(0,jetId,2,100000.),"Aircraft model was not marketable by name");
    const int wing=world.deployAircraftModel(0,jetId,1);
    check(wing>=0 && world.airWingModels.at(wing)==jetId &&
          world.airWingDisplayRange(world.air.wings[wing])==twin.range &&
          world.vehicleCountries[0].stock.models.at(jetId)==3.,"Model characteristics did not reach the deployed air wing");
    hoi5::VehicleDesign rotorcraft;
    rotorcraft.kind=hoi5::VehicleKind::attackHelicopter;
    check(!hoi5::vehicleDesignError(rotorcraft,{}).empty(),"Helicopter research was bypassed");
    const int heli=world.createVehicleModel(0,"Испытательный вертолёт",rotorcraft);
    world.vehicleCountries[0].stock.models[heli]=2.;
    world.stockpiles[0]["attack_helicopter"]=2.;
    const int helicopterWing=world.deployAircraftModel(0,heli,1);
    check(helicopterWing>=0 && world.air.wings[helicopterWing].type==4 &&
          world.airWingModels.at(helicopterWing)==heli &&
          world.airWingDisplayRange(world.air.wings[helicopterWing])<twin.range,
        "Helicopter model was not deployed as rotorcraft");
    std::filesystem::create_directories(output);hoi5::SimulationClock clock;
    const auto path=output/"research-vehicles.h5save";hoi5::save::writeGame(path,world,clock,true);
    auto loaded=hoi5::save::readGame(path,clock);
    check(loaded.vehicleModels.find(modern) && loaded.vehicleCountries[0].owned.contains(modern),"Vehicle recipe lost in save");
    check(loaded.airWingModels.at(wing)==jetId && loaded.aircraftWingModel(loaded.air.wings[wing])->id==jetId,
        "Aircraft wing model association lost in save");
    check(loaded.airWingModels.at(helicopterWing)==heli && loaded.vehicleModels.find(heli)->design.kind==hoi5::VehicleKind::attackHelicopter,
        "Helicopter design or wing was lost in save");
    const auto offer=loaded.vehicleOffers.at({0,original});
    check(offer.quantity==1 && offer.price==20000. && loaded.startingExternalTrade==world.startingExternalTrade,
        "Equipment offer or starting external quota lost in save");
    check(loaded.research[0].exclusiveConflict("concentration1"),"Save lost exclusive branch selection");
    check(loaded.divisions.back().vehicleEquipment["tank"].models[modern]==12,"Division model inventory lost in save");
    check(loaded.training.back().vehicleEquipment["tank"].models[modern]==3,"Training model inventory lost in save");
    loaded.refreshVehicleCombat(loaded.divisions.back());
    check(std::abs(loaded.divisions.back().combat.frontArmor-unit.combat.frontArmor)<1e-8,"Load changed vehicle combat stats");
    loaded.profiles[0].budget=0;
    const auto unfunded=loaded.fundedProduction(0,6);
    const auto unfundedModel=std::ranges::find(unfunded.lines,modelKey,&hoi5::ProductionLine::recipe);
    check(unfundedModel!=unfunded.lines.end() && unfundedModel->plannedUnits==0. &&
          hoi5::value(unfundedModel->inputs,"steel")==0.,"Unfunded vehicle line requested resources");
    // Legacy formats omit vehicle fields; format 5 contains the original research state only.
    for(int version:{4,5,6}) {
    std::stringstream legacy(std::ios::in|std::ios::out|std::ios::binary);hoi5::save::Archive archive(legacy,false);
    archive.researchFormat=version>=5;archive.vehicleFormat=version>=6;archive.exclusiveResearchFormat=false;archive.strategyFormat=false;archive.visualFormat=false;archive(world,clock);const auto bytes=legacy.str();
    const auto legacyPath=output/("research-format"+std::to_string(version)+".h5save");
    {std::ofstream file(legacyPath,std::ios::binary);file<<"HOI5_SAVE\n"<<version<<' '<<std::quoted(std::string(gameVersion))<<' '<<world.campaignSeed<<' '<<clock.elapsedHours<<' '<<std::quoted(std::string(world.countryNames[0]))<<' '<<bytes.size()<<' '<<hoi5::save::hash(bytes)<<'\n';file.write(bytes.data(),bytes.size());}
    const auto migrated=hoi5::save::readGame(legacyPath,clock);
    check((version>=6 || migrated.vehicleModels.recipes.empty()) && migrated.research[0].completed.contains("chassis1"),"Legacy research migration failed");
    check(version==4 || migrated.research[0].completed.contains("nuclear4"),"Format 5 lost completed research");
    }
    if(ui) {
        sf::RenderWindow window(sf::VideoMode({1280,800}),"HOI5 research and vehicle check",sf::Style::Titlebar);
        sf::Font font;const auto* windows=std::getenv("WINDIR");
        check(windows && font.openFromFile(std::filesystem::path(windows)/"Fonts/segoeui.ttf"),"UI font unavailable");
        auto uiResearch=hoi5::ResearchState{};
        uiResearch.completed={"electronics1","materials1","chemistry1","engines1","chassis1","armor1","gun1"};
        check(uiResearch.start(0,"electronics2"),"UI research fixture");uiResearch.slots[0].hours=240;
        hoi5::ResearchPanel research;research.tree=true;research.group=1;research.selected="armor3";
        hoi5::VehiclePanel vehicles;vehicles.newModel();vehicles.edit(*world.vehicleModels.find(modern));
        vehicles.create=[&](std::string name,const auto& d,int parent){return world.createVehicleModel(0,std::move(name),d,parent);};
        const auto render=[&](const std::string& name,bool vehicle) {
            while(window.pollEvent()){}
            for(int frame=0;frame<3;++frame) {
                window.clear({12,19,26});
                if(vehicle)vehicles.draw(window,font,world.vehicleModels,world.vehicleCountries[0],world.research[0],total,world.profiles[0].budget);
                else research.draw(window,font,uiResearch);
                window.display();sf::sleep(sf::milliseconds(20));
            }
            sf::Texture texture(window.getSize());texture.update(window);
            check(texture.copyToImage().saveToFile(output/(name+".png")),"UI screenshot failed");
        };
        render("research-tree",false);
        const float before=research.zoom;
        check(research.event(sf::Event::MouseWheelScrolled{sf::Mouse::Wheel::Vertical,1,{400,400}}) && research.zoom>before,"Research zoom failed");
        research.event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Right,{400,400}});
        const auto pan=research.pan;research.event(sf::Event::MouseMoved{{450,420}});
        check(research.pan!=pan,"Research pan failed");research.event(sf::Event::MouseButtonReleased{sf::Mouse::Button::Right,{450,420}});
        research.selected="radar1";research.draw(window,font,uiResearch);
        const auto pressResearch=[&](std::size_t index) {
            const auto r=research.hits.at(index).bounds;
            research.event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left,{int(r.position.x+r.size.x/2),int(r.position.y+r.size.y/2)}});
        };
        pressResearch(research.hits.size()-2);
        check(research.pending=="radar1" && uiResearch.slots[0].hours==240,"Replacement skipped confirmation");
        research.draw(window,font,uiResearch);pressResearch(1);
        check(research.pending.empty() && uiResearch.slots[0].technology=="electronics2","Replacement cancel changed research");
        research.draw(window,font,uiResearch);pressResearch(research.hits.size()-2);
        research.draw(window,font,uiResearch);pressResearch(0);
        check(uiResearch.slots[0].technology=="radar1" && uiResearch.slots[0].hours==0,"Confirmed replacement did not reset progress");
        render("vehicle-designer",true);
        const auto module=vehicles.hits.at(3).bounds;
        vehicles.event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left,{int(module.position.x+20),int(module.position.y+20)}});
        check(vehicles.dropdown==1,"Chassis dropdown did not open");
        vehicles.draw(window,font,world.vehicleModels,world.vehicleCountries[0],world.research[0],total,world.profiles[0].budget);
        const auto choice=vehicles.hits.at(vehicles.hits.size()-3).bounds;
        vehicles.event(sf::Event::MouseMoved{{int(choice.position.x+20),int(choice.position.y+16)}});
        render("vehicle-module-compare",true);
        vehicles.event(sf::Event::KeyPressed{sf::Keyboard::Key::Escape});
        render("vehicle-designer",true);
        const auto count=world.vehicleModels.recipes.size();
        const auto save=vehicles.hits.at(vehicles.hits.size()-2).bounds;
        vehicles.event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left,{int(save.position.x+10),int(save.position.y+10)}});
        check(world.vehicleModels.recipes.size()==count+1 && !vehicles.editing,"Designer save button did not create recipe");
        check(hoi5::vehicleRecipeId(world.productionPlans[0].back().recipe)==world.vehicleModels.nextId-1,"Edited model did not switch future production");
        check(world.vehicleModels.find(modern)->name=="Танк модернизированный","Designer changed old model");
        render("vehicle-recipes",true);
        window.close();
    }
    std::cout<<"Research, vehicle production, division equipment and save integration passed\n";return 0;
}
