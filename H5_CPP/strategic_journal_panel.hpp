#pragma once
#include <SFML/Graphics.hpp>
#include "ai_strategy.hpp"
#include <chrono>
namespace hoi5 {
// Developer-only, read-only inspection. Never accepts offers or spends money.
class StrategicJournalPanel {
    std::vector<StrategyDebugLine> snapshot;
    int observer=-1,scroll{},maximumScroll{};
    unsigned width{};
    std::chrono::steady_clock::time_point refreshed{};
    sf::FloatRect closeHit;
public:
    bool open{};
    void event(const sf::Event& event,sf::Keyboard::Key toggleKey=sf::Keyboard::Key::F5) {
        if(!open)return;
        if(const auto* key=event.getIf<sf::Event::KeyPressed>()) {
            if(key->code==sf::Keyboard::Key::Escape || (toggleKey!=sf::Keyboard::Key::Unknown && key->code==toggleKey))open=false;
            if(key->code==sf::Keyboard::Key::PageDown)scroll+=20;
            if(key->code==sf::Keyboard::Key::PageUp)scroll-=20;
            if(key->code==sf::Keyboard::Key::Down)++scroll;
            if(key->code==sf::Keyboard::Key::Up)--scroll;
            if(key->code==sf::Keyboard::Key::Home)scroll=0;
            if(key->code==sf::Keyboard::Key::End)scroll=maximumScroll;
        }
        if(const auto* wheel=event.getIf<sf::Event::MouseWheelScrolled>())scroll+=wheel->delta<0?4:-4;
        if(const auto* click=event.getIf<sf::Event::MouseButtonPressed>();click && click->button==sf::Mouse::Button::Left && closeHit.contains(sf::Vector2f(click->position)))open=false;
        scroll=std::clamp(scroll,0,maximumScroll);
    }
    void invalidate() {refreshed={};observer=-1;scroll=0;}
    template<class World>
    void draw(sf::RenderTarget& target,const sf::Font& font,const World& world) {
        if(!open)return;
        const auto now=std::chrono::steady_clock::now();
        if(observer!=world.controlledCountry || width!=target.getSize().x || now-refreshed>std::chrono::milliseconds(500)) {
            snapshot.clear();observer=world.controlledCountry;width=target.getSize().x;
            const auto source=world.strategicDebugLines();
            const std::size_t characters=std::max(40,int(std::min(1160u,width-40)/8)-5);
            for(const auto& row:source) {
                const auto unicode=sf::String::fromUtf8(row.text.begin(),row.text.end());
                for(std::size_t start=0;start<unicode.getSize();) {
                    auto end=std::min(unicode.getSize(),start+characters);
                    if(end<unicode.getSize()){auto split=end;while(split>start && unicode[split]!=U' ')--split;if(split>start)end=split;}
                    const auto bytes=unicode.substring(start,end-start).toUtf8();
                    snapshot.push_back({std::string(bytes.begin(),bytes.end()),row.state});
                    start=end;while(start<unicode.getSize() && unicode[start]==U' ')++start;
                }
            }
            refreshed=now;
        }
        const auto size=sf::Vector2f(target.getSize());
        const float panelWidth=std::min(1200.f,size.x-24),left=(size.x-panelWidth)/2;
        const auto box=[&](sf::FloatRect rect,sf::Color color){sf::RectangleShape shape(rect.size);shape.setPosition(rect.position);shape.setFillColor(color);target.draw(shape);};
        const auto label=[&](std::string_view value,sf::Vector2f position,unsigned pixels,sf::Color color){sf::Text text(font,sf::String::fromUtf8(value.begin(),value.end()),pixels);text.setPosition(position);text.setFillColor(color);target.draw(text);};
        box({{0,0},size},{0,0,0,185});box({{left,12},{panelWidth,size.y-24}},{20,29,41});
        label("F5 · Отладка ИИ и достижений текущей партии",{left+20,23},21,sf::Color::White);
        label("Просмотр без изменения мира · F4 — смена наблюдаемой страны",{left+20,54},14,{155,175,195});
        closeHit={{left+panelWidth-42,22},{28,28}};box(closeHit,{90,45,50});label("X",closeHit.position+sf::Vector2f{7,2},17,sf::Color::White);
        const int visible=std::max(1,int((size.y-135)/21));maximumScroll=std::max(0,int(snapshot.size())-visible);scroll=std::clamp(scroll,0,maximumScroll);
        for(int row=0;row<visible && scroll+row<int(snapshot.size());++row) {
            const auto& line=snapshot[scroll+row];
            const sf::Color color=line.state==2?sf::Color{235,204,145}:line.state>0?sf::Color{140,225,165}:line.state<0?sf::Color{235,155,145}:sf::Color{195,208,225};
            label(line.text,{left+20,float(90+row*21)},14,color);
        }
        label("Строки "+std::to_string(scroll+1)+"–"+std::to_string(std::min(int(snapshot.size()),scroll+visible))+" / "+std::to_string(snapshot.size())+" · колесо, PageUp/PageDown, Home/End · Esc — закрыть",{left+20,size.y-35},13,{150,170,190});
    }
};
}
