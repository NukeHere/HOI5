#pragma once
inline int checkStrategicJournal(const std::filesystem::path& output) {
    auto world=generateWorld(30,3,918273,3);world.startBots(918273);
    world.controlledCountry=1;
    const auto initial=world.strategicDebugLines();
    if(initial.empty() || initial.front().text.find("ВЫБРАННЫЙ БОТ")==std::string::npos || !world.strategyCampaign.brains.empty())
        throw std::runtime_error("Inspection before first AI tick must show the bot without initializing its state");
    world.controlledCountry=0;world.ensureStrategicBrains();
    auto& plan=world.strategyCampaign.brains[1].plan;
    plan.id=71;plan.target=0;plan.kind=hoi5::StrategicKind::limitedWar;
    plan.phase=hoi5::StrategicPhase::preparing;plan.deadline=720;
    world.strategyCampaign.achievements[5]=87600;
    const auto inspect=[&]() {
        const auto rows=world.strategicDebugLines();
        for(const auto& definition:hoi5::strategicAchievements) {
            const bool found=std::ranges::any_of(rows,[&](const auto& row){return row.text.find(definition.condition)!=std::string::npos;});
            if(!found)throw std::runtime_error("Missing complete achievement condition");
        }
        return rows;
    };
    inspect();world.controlCountry(1);
    world.recordBotWarMotive(1,0,true,0);
    world.recordBotWarMotive(2,0,false,2,1);
    world.strategyCampaign.record({world.botHours,2,0,1,200,hoi5::StrategicReason::none,0.});
    world.strategyCampaign.record({world.botHours,2,0,1,201,hoi5::StrategicReason::emergency,1e6});
    const auto rows=inspect();
    if(rows.empty() || rows.front().text.find("ВЫБРАННЫЙ БОТ")==std::string::npos)
        throw std::runtime_error("Selected bot must be shown first");
    if(!std::ranges::any_of(rows,[](const auto& row){return row.text.starts_with("Условия прерывания:");}))
        throw std::runtime_error("Missing strategy interruption conditions");
    const auto before=world.strategyCampaign.events.size();
    sf::RenderWindow window(sf::VideoMode({1280,720}),"HOI5 F5 developer inspection check",sf::Style::Titlebar);
    window.setVisible(false);
    sf::Font font;const auto* windows=std::getenv("WINDIR");
    if(!windows || !font.openFromFile(std::filesystem::path(windows)/"Fonts/segoeui.ttf"))throw std::runtime_error("Debug font unavailable");
    std::filesystem::create_directories(output);
    hoi5::SimulationClock motiveClock;
    hoi5::save::writeGame(output/"war-motives.h5save",world,motiveClock,true);
    const auto restored=hoi5::save::readGame(output/"war-motives.h5save",motiveClock);
    const auto restoredReasons=restored.botWarReasonLines(2);
    if(std::ranges::none_of(restoredReasons,[](const auto& reason){return reason.find("призыв союзника")!=std::string::npos;}))
        throw std::runtime_error("War motive disappeared after save/load");
    hoi5::StrategicJournalPanel panel;panel.open=true;
    const auto draw=[&](const char* name) {
        window.clear({15,22,32});panel.draw(window,font,world);
        sf::Texture capture(window.getSize());capture.update(window);
        if(!capture.copyToImage().saveToFile(output/(std::string(name)+".png")))throw std::runtime_error("Debug screenshot failed");
        window.display();
    };
    draw("01-selected-bot");
    panel.event(sf::Event::KeyPressed{sf::Keyboard::Key::End});draw("02-achievements");
    panel.event(sf::Event::KeyPressed{sf::Keyboard::Key::Home});draw("03-top");
    panel.event(sf::Event::KeyPressed{sf::Keyboard::Key::F5});
    if(panel.open)throw std::runtime_error("F5 did not close inspection");
    panel.open=true;panel.event(sf::Event::KeyPressed{sf::Keyboard::Key::Escape});
    if(panel.open || world.strategyCampaign.events.size()!=before || world.strategyCampaign.brains[1].plan.id!=71)
        throw std::runtime_error("Inspection modified world or failed to close");
    std::cout<<"F5 read-only inspection, full achievement conditions, selected bot ordering and strategy rules passed\n";
    return 0;
}
