#include "../research_panel.hpp"
#include <filesystem>
#include <iostream>
int main(int argc,char** argv) try {
    const std::filesystem::path output=argc>1?argv[1]:"research-layout-ui";std::filesystem::create_directories(output);
    sf::RenderWindow window(sf::VideoMode({1920,1080}),"HOI5 research layout",sf::Style::Titlebar);
    window.setVisible(false);sf::Font font;
    if(!font.openFromFile("C:/Windows/Fonts/segoeui.ttf"))throw std::runtime_error("Font unavailable");
    hoi5::ResearchState state;state.completed={"electronics1","materials1","chemistry1","engines1","chassis1","armor1","gun1"};
    state.start(0,"materials2");state.slots[0].hours=100;
    hoi5::ResearchPanel panel;panel.tree=true;
    const auto capture=[&](int group,std::string selected,const std::string& name) {
        panel.group=group;panel.selected=std::move(selected);panel.pan={};panel.zoom=std::min(1.f,1530.f/hoi5::researchTreeLayout(hoi5::ResearchGroup(group)).width);
        panel.zoom=std::max(.45f,panel.zoom);
        if(!panel.selected.empty()) {
            const auto& node=hoi5::researchTreeLayout(hoi5::ResearchGroup(group)).nodes.at(panel.selected);
            panel.pan.x=std::min(0.f,750.f-(node.position.x+112)*panel.zoom);
        }
        for(int frame=0;frame<3;++frame) {
            while(window.pollEvent()){}
            window.clear({12,19,26});panel.draw(window,font,state);window.display();sf::sleep(sf::milliseconds(20));
        }
        sf::Texture texture(window.getSize());texture.update(window);
        if(!texture.copyToImage().saveToFile(output/(name+".png")))throw std::runtime_error("Capture failed");
    };
    capture(2,"","science-overview");capture(2,"materials2","science-selected");
    capture(1,"atgm1","military-selected");capture(0,"automation1","industry-selected");
    state.completed.insert("organization1");state.completed.insert("organization2");state.completed.insert("layout1");
    state.start(1,"concentration1");state.slots[1].hours=800;
    double money=1000000;panel.treasury=[&]{return money;};panel.switchBranch=[&](int slot,const std::string& id){return state.switchExclusiveBranch(slot,id,money,true);};
    capture(0,"dispersion1","exclusive-branches");
    panel.pending="__switch:dispersion1";capture(0,"dispersion1","exclusive-switch-confirmation");
    std::cout<<"Research layout captures written\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
