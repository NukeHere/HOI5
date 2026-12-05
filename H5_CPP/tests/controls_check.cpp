#include "../controls.hpp"
#include "../settings.hpp"
#include <stdexcept>
#include <iostream>
void require(bool v,const char* msg){if(!v)throw std::runtime_error(msg);}
int main(int argc,char** argv){try{
    using S=sf::Keyboard::Scancode;
    hoi5::Controls active;
    auto key=[](S scan,int mods=0){sf::Event::KeyPressed k{};k.scancode=scan;k.code=sf::Keyboard::localize(scan);k.control=mods&1;k.shift=mods&2;k.alt=mods&4;return k;};
    for(int i=0;i<int(active.bindings.size());++i)for(int j=0;j<i;++j) {
        const auto& a=active.bindings[i];const auto& b=active.bindings[j];
        require(!(a.scan==b.scan&&a.mods==b.mods&&(a.context==b.context||a.context=="global"||b.context=="global")),"default binding conflict");
    }
    require(active.hit("trade",key(S::Q)),"trade default");
    require(!active.hit("speed1",key(S::Num1,1)),"army must not change speed");
    require(active.hit("army0",key(S::Num1,1)),"army shortcut");
    require(active.hit("mission0",key(S::Num1,2)),"air shortcut");
    hoi5::ControlScreen ui;ui.begin(active);ui.capture=20;
    ui.event(sf::Event(key(S::F8)),{1280,720});
    require(ui.capture<0,"capture ended");require(active.bindings[20].scan!=S::F8,"draft isolated");
    ui.begin(active);ui.capture=20;ui.event(sf::Event(key(S::F8,3)),{1280,720});
    require(ui.draft.bindings[20].mods==3,"modifier capture");
    auto encoded=ui.draft.encode();hoi5::Controls decoded;decoded.decode(encoded);require(decoded.encode()==encoded,"roundtrip");
    ui.begin(active);ui.capture=20;ui.event(sf::Event(key(S::Space)),{1280,720});require(ui.capture==20&&!ui.message.empty(),"conflict rejected");
    ui.event(sf::Event(key(S::Escape)),{1280,720});require(ui.capture<0&&ui.open,"escape capture only");
    ui.event(sf::Event(key(S::Escape)),{1280,720});require(!ui.open,"escape cancels screen");
    ui.begin(active);ui.capture=20;ui.event(sf::Event(key(S::Delete)),{1280,720});require(ui.draft.bindings[20].scan==S::Unknown,"unbind");
    auto unbound=ui.draft.encode();hoi5::Controls restoredUnbound;restoredUnbound.decode(unbound);require(restoredUnbound.encode()==unbound,"unbound roundtrip");require(!restoredUnbound.hit(active.bindings[20].id,key(S::Unknown)),"unassigned key must never trigger");
    ui.begin(active);ui.event(sf::Event(sf::Event::MouseWheelScrolled{sf::Mouse::Wheel::Vertical,-100,{100,200}}),{800,600});require(ui.scroll>0,"scroll");
    auto folder=std::filesystem::path(argc>1?argv[1]:"controls-test");std::filesystem::create_directories(folder);
    hoi5::Settings settings;settings.controlBindings=encoded;
    require(hoi5::saveSettings(folder/"settings.json",settings),"save");require(hoi5::saveSettings(folder/"settings.json",settings),"overwrite");
    auto restored=hoi5::loadSettings(folder/"settings.json",5);require(restored.controlBindings==encoded,"persisted bindings");
    sf::Font font;require(font.openFromFile("C:/Windows/Fonts/segoeui.ttf"),"font");
    for(auto size:{sf::Vector2u{800,600},sf::Vector2u{1280,720},sf::Vector2u{1920,1080}}){
        sf::RenderWindow window(sf::VideoMode(size),"Controls validation");ui.begin(active);while(window.pollEvent()){}
        window.clear({14,20,28});
        const auto box=[&](sf::Vector2f pos,sf::Vector2f extent){sf::RectangleShape r(extent);r.setPosition(pos);r.setFillColor({30,39,50});r.setOutlineColor({92,112,136});r.setOutlineThickness(-1);window.draw(r);};
        ui.draw(window,font,[&](const std::string& value,sf::Vector2f pos,unsigned n){sf::Text t(font,sf::String::fromUtf8(value.begin(),value.end()),n);t.setPosition(pos);window.draw(t);},box,
                [&](sf::Vector2f pos,sf::Vector2f extent,bool){box(pos,extent);});
        sf::Texture capture(size);capture.update(window);window.display();require(capture.copyToImage().saveToFile(folder/(std::to_string(size.x)+".png")),"screenshot");
        const int left=int(size.x)/2-350;
        require(ui.event(sf::Event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left,{left+500,int(size.y)-45}}),size)==1,"apply click");
        ui.begin(active);ui.capture=20;ui.event(sf::Event(sf::Event::MouseButtonPressed{sf::Mouse::Button::Left,{left+30,int(size.y)-45}}),size);require(!ui.open&&ui.capture<0,"cancel click during capture");
    }
    std::cout<<"Controls: dispatch, modifiers, draft, conflict, cancel, scrolling, persistence, layout passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
