#pragma once
inline int checkStrategicInterface(const std::filesystem::path& output) {
    auto world=generateWorld(20,2,146591,1);world.air.defense.clear();world.air.wings.clear();world.divisions.clear();
    world.diplomacy.relation(0,1).war=true;
    for(int i=200;i<220;++i){world.tiles[i].water=0;world.tiles[i].natural.water=0;world.tiles[i].owner=i<209?0:1;world.tiles[i].supply=1.;}
    world.tiles[209].buildings[hoi5::city].area=1.;world.tiles[209].buildings[hoi5::city].health=1.;
    world.stockpiles[0]["missile_launcher"]=2;world.stockpiles[0]["tactical_cruise_missile"]=10;world.stockpiles[0]["nuclear_warhead"]=2;
    if(!world.deployMissileBattery(0,205).empty())throw std::runtime_error("UI fixture launcher deployment");
    sf::RenderWindow window(sf::VideoMode({1280,720}),"HOI5 strategic interface check",sf::Style::Titlebar);
    window.setVisible(false);
    sf::Font font;const auto* windows=std::getenv("WINDIR");
    if(!windows || !font.openFromFile(std::filesystem::path(windows)/"Fonts/segoeui.ttf"))throw std::runtime_error("UI font unavailable");
    const sf::View gui(sf::FloatRect({0,0},{1280,720}));
    const auto origin=center(5,10);const sf::View camera(sf::FloatRect(origin-sf::Vector2f{912.5f,450.f},{1600,900}));
    StrategicPanel panel;std::filesystem::create_directories(output);
    const auto render=[&](std::string name) {
        while(auto event=window.pollEvent())if(event->is<sf::Event::Closed>())throw std::runtime_error("UI check window closed");
        window.clear({13,21,30});window.setView(camera);
        for(int i=0;i<int(world.tiles.size());++i) {
            sf::CircleShape hex(radius-2,6);hex.setOrigin({radius-2,radius-2});hex.setPosition(center(i%20,i/20));
            hex.setFillColor(world.tiles[i].owner==0?sf::Color(39,76,83):sf::Color(91,56,54));hex.setOutlineColor({94,110,120});hex.setOutlineThickness(1);window.draw(hex);
        }
        panel.drawMap(window,world,camera,0,1.f/60.f);window.setView(gui);panel.draw(window,font,world,0);
        sf::Texture texture(window.getSize());texture.update(window);
        if(!texture.copyToImage().saveToFile(output/(name+".png")))throw std::runtime_error("UI capture failed");
        window.display();
    };
    const auto click=[&](sf::Vector2i point){panel.event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left,point},world,0,window,camera);};
    const auto control=[&](std::string_view caption) {
        const auto point=panel.controlPoint(caption);
        if(!point || point->x<0 || point->x>=1280 || point->y<0 || point->y>=720)
            throw std::runtime_error("Strategic UI control absent or outside window: "+std::string(caption));
        click(*point);
    };
    panel.show(0);render("01-operations");
    control("+ Новый удар");render("02-platform");
    control("Выбрать комплекс");render("02-source-picker");
    control("Комплекс №1 · (5, 10) · 100%");render("02-source-selected");
    control("Выбрать комплекс");render("02-map-source-picker");
    const auto sourcePoint=window.mapCoordsToPixel(origin+sf::Vector2f{0,42},camera);
    if(panel.event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Right,sourcePoint},world,0,window,camera) ||
        panel.event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Middle,sourcePoint},world,0,window,camera))
        throw std::runtime_error("Map source picker consumed camera panning");
    click(sourcePoint);render("02-map-source-selected");
    if(panel.picking())throw std::runtime_error("Map source click did not finish selecting launcher");
    control("[ ] Ядерная боевая часть");render("02-platform-nuclear");
    control("Далее: выбрать рубеж на карте");render("03-launch-pick");
    click(window.mapCoordsToPixel(origin,camera));render("03-launch-selected");
    panel.close();panel.show(0);render("03-restored-launch");
    control("Далее: выбрать цели");render("04-target-pick");
    for(int x:{996,1035,1074})if(panel.event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left,{x,142}},world,0,window,camera))
        throw std::runtime_error("Target picker consumed global clock control");
    world.tiles[208].owner=-1;
    click(window.mapCoordsToPixel(center(8,10),camera));render("04-neutral-selected");
    if(!panel.controlPoint("Далее: параметры и подтверждение"))throw std::runtime_error("Neutral hex could not be selected in interface");
    click(window.mapCoordsToPixel(center(8,10),camera));render("04-neutral-removed");
    click(window.mapCoordsToPixel(center(9,10),camera));render("04-target-selected");
    panel.close();panel.show(0);render("04-restored-target");
    control("Далее: параметры и подтверждение");render("05-confirmation");
    control("Подтвердить и начать подготовку");render("06-preparing");
    if(world.strategic.strikes.size()!=1 || world.strategic.strikes.front().order.targets!=std::vector<int>{209} ||
        !world.strategic.strikes.front().order.nuclear || hoi5::value(world.stockpiles[0],"nuclear_warhead")!=1)
        throw std::runtime_error("Strategic UI did not create the chosen operation");
    for(int i=0;i<15;++i)world.advanceStrategicStrikes(6);
    render("07-result");
    if(world.strategic.strikes.front().result!=hoi5::StrikeResult::success)throw std::runtime_error("UI-created strike failed");
    control("К списку");render("08-history");
    auto& launcher=world.strategic.batteries.front();
    const auto oldPosition=panel.launcherPoint(launcher,world.size);
    launcher.route={206};
    world.advanceStrategicStrikes(6);
    if (launcher.tile!=206) throw std::runtime_error("UI motion fixture could not move launcher");
    const auto newPosition=center(6,10);
    render("09-launcher-moving");
    const auto visual=panel.launcherPoint(launcher,world.size);
    if ((visual-oldPosition).dot(newPosition-oldPosition)<=0 ||
        (newPosition-visual).dot(newPosition-oldPosition)<=0)
        throw std::runtime_error("Launcher rendering snapped to destination instead of interpolating");
    std::cout<<"Strategic interface: real button -> platform -> launch hex -> target -> confirmation -> preparation -> result passed\n";
    return 0;
}
