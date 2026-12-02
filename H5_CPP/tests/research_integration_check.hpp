#pragma once
inline int checkResearchIntegration(const std::filesystem::path& output,bool ui=false) {
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    auto world=generateWorld(20,2,149987,1);world.ensureResearch();
    world.vehicleModels={};world.vehicleCountries.assign(world.profiles.size(),{});
    for(const auto& t:hoi5::researchCatalog())if(t.exclusiveGroup.empty())world.research[0].completed.insert(t.id);
    world.research[0].slots={};
    world.tiles[world.capitals[0]].buildings[hoi5::industry].area=4;
    world.profiles[0].budget=1e9;
    world.rebuildEconomy();
    for(auto key:{"steel","machinery","electronics","chemicals"})world.stockpiles[0][key]=100000;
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
    std::filesystem::create_directories(output);hoi5::SimulationClock clock;
    const auto path=output/"research-vehicles.h5save";hoi5::save::writeGame(path,world,clock,true);
    auto loaded=hoi5::save::readGame(path,clock);
    check(loaded.vehicleModels.find(modern) && loaded.vehicleCountries[0].owned.contains(modern),"Vehicle recipe lost in save");
    check(loaded.research[0].exclusiveConflict("concentration1"),"Save lost exclusive branch selection");
    check(loaded.divisions.back().vehicleEquipment["tank"].models[modern]==12,"Division model inventory lost in save");
    check(loaded.training.back().vehicleEquipment["tank"].models[modern]==3,"Training model inventory lost in save");
    loaded.refreshVehicleCombat(loaded.divisions.back());
    check(std::abs(loaded.divisions.back().combat.frontArmor-unit.combat.frontArmor)<1e-8,"Load changed vehicle combat stats");
    loaded.profiles[0].budget=0;const auto steel=loaded.stockpiles[0]["steel"];
    loaded.advanceVehicleProduction(6);
    check(loaded.vehicleCountries[0].lines[0].actual==0 && loaded.stockpiles[0]["steel"]==steel,"Unfunded vehicle line consumed resources");
    // Legacy formats omit vehicle fields; format 5 contains the original research state only.
    for(int version:{4,5,6}) {
    std::stringstream legacy(std::ios::in|std::ios::out|std::ios::binary);hoi5::save::Archive archive(legacy,false);
    archive.researchFormat=version>=5;archive.vehicleFormat=version>=6;archive.exclusiveResearchFormat=false;archive.strategyFormat=false;archive(world,clock);const auto bytes=legacy.str();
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
        const auto count=world.vehicleModels.recipes.size();
        const auto save=vehicles.hits.at(vehicles.hits.size()-2).bounds;
        vehicles.event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left,{int(save.position.x+10),int(save.position.y+10)}});
        check(world.vehicleModels.recipes.size()==count+1 && !vehicles.editing,"Designer save button did not create recipe");
        check(world.vehicleCountries[0].lines[0].model==world.vehicleModels.nextId-1,"Edited model did not switch future production");
        check(world.vehicleModels.find(modern)->name=="Танк модернизированный","Designer changed old model");
        render("vehicle-recipes",true);
        window.close();
    }
    std::cout<<"Research, vehicle production, division equipment and save integration passed\n";return 0;
}
