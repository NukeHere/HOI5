#pragma once
#include "production_panel.hpp"
#include "research_models.hpp"
#include "research_layout.hpp"

namespace hoi5 {
struct ResearchPanel {
    int slot=0, group=0;
    std::string selected, pending;
    bool tree=false, dragging=false;
    float zoom=1;
    sf::Vector2f pan{}, pointer{};
    sf::FloatRect bounds{}, canvas{};
    sf::FloatRect details{};
    float detailScroll=0,detailMaximum=0;
    struct Hit {sf::FloatRect bounds;std::function<void()> action;};
    std::vector<Hit> hits;
    ResearchState* state=nullptr;
    std::function<void()> close;
    std::function<bool(int,const std::string&)> switchBranch;
    std::function<bool(int,const std::string&,bool)> startResearch;
    std::function<void(int)> cancelResearch;
    std::function<double()> treasury;
    std::string switchError;
    std::string hoverTitle,hoverDetail;
    static std::string dollars(double amount,bool debit=true) {
        const auto rounded=std::llround(std::abs(amount));
        const long long divisor=rounded>=1000000?1000000:rounded>=1000?1000:1;
        std::string number=std::to_string(rounded/divisor);
        if(rounded%divisor) {
            auto decimal=std::to_string(divisor+rounded%divisor).substr(1);
            while(decimal.back()=='0')decimal.pop_back();
            number+=","+decimal;
        }
        const std::string unit=divisor==1000000?" млн":divisor==1000?" тыс.":"";
        return std::string(debit && rounded?"−":"")+number+unit+" $";
    }
    void drawSlotTooltip(sf::RenderWindow& target,const sf::Font& font) {
        if(hoverTitle.empty() || !pending.empty())return;
        const auto size=target.getSize();
        const sf::Vector2f p{std::clamp(pointer.x+12,12.f,std::max(12.f,float(size.x)-410)),std::min(pointer.y+16,float(size.y)-80)};
        sf::RectangleShape bg({394,68});bg.setPosition(p);bg.setFillColor({12,20,28,252});target.draw(bg);
        fitted(target,font,hoverTitle,p+sf::Vector2f{9,8},376,15);fitted(target,font,hoverDetail,p+sf::Vector2f{9,36},376,13);
    }
    static void text(sf::RenderTarget& target,const sf::Font& font,const std::string& value,sf::Vector2f p,unsigned size=15) {
        sf::Text label(font,sf::String::fromUtf8(value.begin(),value.end()),size);label.setPosition(p);target.draw(label);
    }
    static void fitted(sf::RenderTarget& target,const sf::Font& font,const std::string& value,sf::Vector2f p,float width,unsigned size) {
        auto content=sf::String::fromUtf8(value.begin(),value.end());sf::Text label(font,content,size);
        while(content.getSize()>1 && label.getLocalBounds().size.x>width) {
            content.erase(content.getSize()-1,1);auto shortened=content;shortened+=sf::String(U"…");label.setString(shortened);
        }
        label.setPosition(p);target.draw(label);
    }
    static float wrapped(sf::RenderTarget& target,const sf::Font& font,const std::string& value,sf::Vector2f p,float width,unsigned size=14) {
        const auto content=sf::String::fromUtf8(value.begin(),value.end());sf::String line;
        sf::Text measure(font,"",size);float y=p.y;
        for(std::size_t i=0;i<content.getSize();++i) {
            auto next=line;next+=content[i];measure.setString(next);
            if(content[i]=='\n' || (measure.getLocalBounds().size.x>width && !line.isEmpty())) {
                sf::Text label(font,line,size);label.setPosition({p.x,y});target.draw(label);y+=size+6;line={};
                if(content[i]=='\n')continue;
            }
            line+=content[i];
        }
        if(!line.isEmpty()){sf::Text label(font,line,size);label.setPosition({p.x,y});target.draw(label);y+=size+6;}
        return y;
    }
    static void routeMesh(sf::VertexArray& mesh,const std::vector<sf::Vector2f>& corners,sf::Color color,float thickness,float scale) {
        if(corners.size()<2)return;
        std::vector<sf::Vector2f> curve{corners.front()};
        for(std::size_t i=1;i+1<corners.size();++i) {
            const auto before=corners[i]-corners[i-1],after=corners[i+1]-corners[i];
            const float a=std::hypot(before.x,before.y),b=std::hypot(after.x,after.y);
            if(a<.01f || b<.01f)continue;
            const float radius=std::min({7*scale,a*.45f,b*.45f});
            const auto entry=corners[i]-before*(radius/a),exit=corners[i]+after*(radius/b);
            curve.push_back(entry);
            for(int step=1;step<=8;++step) {
                const float t=step/8.f;
                curve.push_back(entry*((1-t)*(1-t))+corners[i]*(2*t*(1-t))+exit*(t*t));
            }
        }
        curve.push_back(corners.back());
        const auto triangle=[&](sf::Vector2f a,sf::Vector2f b,sf::Vector2f c) {
            mesh.append(sf::Vertex{a,color});mesh.append(sf::Vertex{b,color});mesh.append(sf::Vertex{c,color});
        };
        for(std::size_t i=1;i<curve.size();++i) {
            const auto d=curve[i]-curve[i-1];const float length=std::hypot(d.x,d.y);if(length<.01f)continue;
            const sf::Vector2f normal{-d.y/length*thickness*.5f,d.x/length*thickness*.5f};
            triangle(curve[i-1]+normal,curve[i]+normal,curve[i]-normal);
            triangle(curve[i-1]+normal,curve[i]-normal,curve[i-1]-normal);
        }
        const auto end=corners.back();const float head=std::max(5.f,8*scale);
        triangle(end,end+sf::Vector2f{-head*.52f,-head},end+sf::Vector2f{head*.52f,-head});
    }
    void button(sf::RenderTarget& target,const sf::Font& font,sf::FloatRect rect,const std::string& value,
                std::function<void()> action,sf::Color color={44,64,82}) {
        sf::RectangleShape shape(rect.size);shape.setPosition(rect.position);shape.setFillColor(color);target.draw(shape);
        text(target,font,value,rect.position+sf::Vector2f{7,8});hits.push_back({rect,std::move(action)});
    }
    bool event(const sf::Event& e) {
        if(const auto* m=e.getIf<sf::Event::MouseMoved>()) {
            const auto next=sf::Vector2f(m->position);if(dragging)pan+=next-pointer;pointer=next;
            return dragging || bounds.contains(pointer);
        }
        if(const auto* b=e.getIf<sf::Event::MouseButtonReleased>();b && b->button==sf::Mouse::Button::Right) {
            const bool was=dragging;dragging=false;return was || bounds.contains(sf::Vector2f(b->position));
        }
        if(const auto* b=e.getIf<sf::Event::MouseButtonReleased>();b && bounds.contains(sf::Vector2f(b->position)))return true;
        if(const auto* w=e.getIf<sf::Event::MouseWheelScrolled>();w && bounds.contains(sf::Vector2f(w->position))) {
            if(details.contains(sf::Vector2f(w->position)) && pending.empty()) {
                detailScroll=std::clamp(detailScroll-w->delta*48,0.f,detailMaximum);return true;
            }
            if(tree && canvas.contains(sf::Vector2f(w->position)) && pending.empty()) {
                const auto local=sf::Vector2f(w->position)-canvas.position;
                const float next=std::clamp(zoom*std::pow(1.12f,w->delta),.45f,1.6f);
                pan=local-(local-pan)*(next/zoom);zoom=next;
            }return true;
        }
        if(const auto* b=e.getIf<sf::Event::MouseButtonPressed>();b && bounds.contains(sf::Vector2f(b->position))) {
            pointer=sf::Vector2f(b->position);
            if(b->button==sf::Mouse::Button::Right && tree && canvas.contains(pointer) && pending.empty())dragging=true;
            if(b->button==sf::Mouse::Button::Left)for(auto it=hits.rbegin();it!=hits.rend();++it)
                if(it->bounds.contains(pointer)){auto action=it->action;action();break;}
            return true;
        }
        return false;
    }
    void draw(sf::RenderWindow& target,const sf::Font& font,ResearchState& research) {
        state=&research;hits.clear();hoverTitle.clear();hoverDetail.clear();
        const auto size=target.getSize();bounds={{8,88},{float(size.x)-16,float(size.y)-100}};
        sf::RectangleShape background(bounds.size);background.setPosition(bounds.position);background.setFillColor({19,27,36,255});target.draw(background);
        text(target,font,"Исследования",{24,100},23);
        button(target,font,{{float(size.x)-110,98},{88,32}},"Закрыть",[this]{dragging=false;if(close)close();});
        const float width=(bounds.size.x-40)/4;
        for(int i=0;i<4;++i) {
            const auto& s=research.slots[i];const auto* t=researchTechnology(s.technology);
            const sf::FloatRect rect{{24+i*(width+6),144},{width,80}};
            std::string caption=t?t->name:"Свободное место";
            button(target,font,rect,"",[this,i]{slot=i;tree=true;pending.clear();detailScroll=0;
                selected=state->slots[i].technology;if(const auto* t=researchTechnology(selected))group=int(t->group);
            },i==slot?sf::Color(52,77,95):sf::Color(32,46,59));
            fitted(target,font,caption,rect.position+sf::Vector2f{7,8},width-14,15);
            productionGlyph(target,rect.position+sf::Vector2f{8,36},28,t?"electronics":"factory");
            if(t) {
                const double progress=std::clamp(s.hours/(t->days*24),0.,1.);
                text(target,font,s.fundingPaused?"Нет финансирования":std::to_string(int(std::ceil((t->days-s.hours/24)/(1.+.05*research.level("science")))))+" дн.",rect.position+sf::Vector2f{44,37},13);
                sf::RectangleShape bar({float((width-16)*progress),5});bar.setPosition(rect.position+sf::Vector2f{8,70});bar.setFillColor({112,193,148});target.draw(bar);
                if(rect.contains(pointer)) {
                    hoverTitle=t->name+" · "+std::to_string(int(progress*100))+"%";
                    const double remaining=research.remainingTime(*t,s.hours);
                    hoverDetail=dollars(t->dailyCost)+" / день · осталось "+dollars(remaining*t->dailyCost/24.);
                }
            }
        }
        if(!tree){text(target,font,"Выберите место исследования, чтобы открыть дерево технологий.",{24,248});drawSlotTooltip(target,font);return;}
        const std::array<std::string,3> names{"Промышленность","Военные технологии","Наука"};
        for(int i=0;i<3;++i)button(target,font,{{24+i*210.f,236},{200,34}},names[i],[this,i]{group=i;pan={};selected.clear();},i==group?sf::Color(62,88,108):sf::Color(36,51,66));
        canvas={{24,282},{std::max(100.f,bounds.size.x-370),std::max(100.f,bounds.size.y-210)}};
        const auto previous=target.getView();
        sf::View clipped(sf::FloatRect({0,0},canvas.size));
        clipped.setViewport({{canvas.position.x/size.x,canvas.position.y/size.y},{canvas.size.x/size.x,canvas.size.y/size.y}});
        target.setView(clipped);
        const auto& layout=researchTreeLayout(ResearchGroup(group));
        const auto position=[&](ResearchTreePoint p){return pan+sf::Vector2f{p.x,p.y}*zoom;};
        std::string focus=layout.nodes.contains(selected)?selected:"";
        if(canvas.contains(pointer))for(const auto& [id,node]:layout.nodes)
            if(sf::FloatRect(position(node.position),{ResearchTreeLayout::cardWidth*zoom,ResearchTreeLayout::cardHeight*zoom}).contains(pointer-canvas.position)){focus=id;break;}
        for(int pass=0;pass<2;++pass) {
            sf::VertexArray mesh(sf::PrimitiveType::Triangles);
            for(const auto& edge:layout.edges) {
                const bool incoming=edge.target==focus,outgoing=edge.source==focus,highlight=incoming || outgoing;
                if(highlight!=(pass==1))continue;
                const auto color=highlight?(incoming?sf::Color(231,195,119):sf::Color(117,193,232)):
                    focus.empty()?sf::Color(117,145,164,145):sf::Color(100,127,147,40);
                std::vector<sf::Vector2f> path;for(auto p:edge.points)path.push_back(position(p));
                routeMesh(mesh,path,color,highlight?2.4f:1.35f,zoom);
            }
            target.draw(mesh);
        }
        for(const auto& [a,b]:layout.exclusions) {
            auto left=position(layout.nodes.at(a).position),right=position(layout.nodes.at(b).position);
            if(left.x>right.x)std::swap(left,right);
            const float y=left.y+ResearchTreeLayout::cardHeight*zoom*.5f;
            const float start=left.x+ResearchTreeLayout::cardWidth*zoom+3,end=right.x-3;
            const sf::Color red{222,119,124};
            for(float x=start;x<end;x+=10) {
                sf::RectangleShape dash({std::min(5.f,end-x),1.8f});dash.setPosition({x,y});dash.setFillColor(red);target.draw(dash);
            }
            const sf::Vector2f middle{(start+end)*.5f,y};
            sf::RectangleShape backing({16,20});backing.setPosition(middle-sf::Vector2f{8,10});backing.setFillColor({19,27,36});target.draw(backing);
            sf::CircleShape shackle(4,16);shackle.setPosition(middle-sf::Vector2f{4,8});shackle.setFillColor(sf::Color::Transparent);shackle.setOutlineThickness(1.5f);shackle.setOutlineColor(red);target.draw(shackle);
            sf::RectangleShape lock({11,8});lock.setPosition(middle-sf::Vector2f{5.5f,1});lock.setFillColor(red);target.draw(lock);
        }
        for(const auto& t:researchCatalog())if(layout.nodes.contains(t.id)) {
            const auto p=position(layout.nodes.at(t.id).position);
            const sf::FloatRect rect{p,{ResearchTreeLayout::cardWidth*zoom,ResearchTreeLayout::cardHeight*zoom}};
            const bool active=std::ranges::any_of(research.slots,[&](const auto& s){return s.technology==t.id;});
            const bool excluded=research.exclusiveConflict(t.id);
            const auto color=excluded?sf::Color(71,43,49):research.completed.contains(t.id)?sf::Color(44,88,63):active?sf::Color(42,93,132):research.available(t.id)?sf::Color(44,67,90):sf::Color(43,46,53);
            sf::RectangleShape node(rect.size);node.setPosition(p);node.setFillColor(color);
            if(t.id==focus){node.setOutlineThickness(1.5f);node.setOutlineColor({227,196,129});}
            target.draw(node);
            productionGlyph(target,p+sf::Vector2f{5,5},22*zoom,t.group==ResearchGroup::industry?"factory":t.group==ResearchGroup::military?"tank":"electronics");
            fitted(target,font,t.name,p+sf::Vector2f{30*zoom,5},(ResearchTreeLayout::cardWidth-38)*zoom,unsigned(std::max(11.f,13*zoom)));
            fitted(target,font,excluded?"Взаимоисключено":research.completed.contains(t.id)?"Изучено":active?"Исследуется":std::to_string(int(t.days))+" дн.",p+sf::Vector2f{8,60*zoom},(ResearchTreeLayout::cardWidth-16)*zoom,unsigned(std::max(11.f,12*zoom)));
            if(auto hit=sf::FloatRect(canvas.position+p,rect.size).findIntersection(canvas))
                hits.push_back({*hit,[this,id=t.id]{selected=id;detailScroll=0;}});
        }
        target.setView(previous);
        details={{canvas.position.x+canvas.size.x+16,282},{300,canvas.size.y}};
        const float x=canvas.position.x+canvas.size.x+16;
        fitted(target,font,"ПКМ — двигать · колесо — масштаб · наведите на технологию: золотые стрелки — требования, голубые — что она открывает",{24,float(size.y)-30},bounds.size.x-30,13);
        if(const auto* t=researchTechnology(selected)) {
            details={{x,282},{300,canvas.size.y}};
            const auto hitStart=hits.size();const auto old=ProductionPanel::clip(target,details);
            float y=wrapped(target,font,t->name,{x,286-detailScroll},296,17)+10;
            const double duration=research.remainingTime(*t)/24.;
            text(target,font,std::to_string(int(std::ceil(duration)))+" дн. · "+dollars(t->dailyCost)+" / день",{x,y});y+=25;
            text(target,font,"За весь проект  "+dollars(duration*t->dailyCost),{x,y});y+=28;
            y=wrapped(target,font,t->description,{x,y},296)+12;
            y=wrapped(target,font,researchEffectText(*t),{x,y},296)+14;
            text(target,font,"Требуется (+ изучено):",{x,y});y+=27;
            for(const auto& id:t->prerequisites) {
                const auto* p=researchTechnology(id);
                text(target,font,(research.completed.contains(id)?"+ ":"- ")+(p?p->name:id),{x,y},13);y+=25;
            }
            if(t->prerequisites.empty()){text(target,font,"Нет",{x,y});y+=25;}
            if(research.exclusiveConflict(t->id)) {
                const ResearchTechnology* root=t;
                for(const auto& choice:researchCatalog())if(choice.branch==t->branch && choice.tier==1)root=&choice;
                const double fee=research.exclusiveSwitchFee(root->id);
                y=wrapped(target,font,"Ветка заблокирована другим направлением. Переход сбросит все его уровни и прогресс. Штраф: "+dollars(fee)+".",{x,y+8},296)+12;
                if(research.prerequisitesMet(root->id))button(target,font,{{x,y},{300,36}},"Перейти в эту ветку",[this,id=root->id]{pending="__switch:"+id;switchError.clear();});
                y+=46;
            }
            if(research.available(t->id))button(target,font,{{x,y+10},{300,36}},"Начать исследование",[this,id=t->id]{
                if(state->slots[slot].technology.empty()) {
                    if(startResearch) startResearch(slot,id,false);
                    else state->start(slot,id);
                }else pending=id;
            });
            y+=58;
            if(!research.slots[slot].technology.empty()) {
                button(target,font,{{x,y},{300,36}},"Отменить текущее исследование",[this]{pending="__cancel";});y+=48;
            }
            detailMaximum=std::max(0.f,y+detailScroll-details.position.y-details.size.y);
            target.setView(old);
            for(std::size_t i=hitStart;i<hits.size();++i)if(auto intersection=hits[i].bounds.findIntersection(details))hits[i].bounds=*intersection;else hits[i].bounds.size={0,0};
        }
        if(!pending.empty()) {
            hits.clear();
            sf::RectangleShape overlay(bounds.size);overlay.setPosition(bounds.position);overlay.setFillColor({15,21,28,245});target.draw(overlay);
            const bool switching=pending.starts_with("__switch:");
            if(switching) {
                const auto id=pending.substr(9);const auto* t=researchTechnology(id);
                float y=wrapped(target,font,"Перейти на «"+(t?t->name:id)+"»?",{40,300},bounds.size.x-90,19)+12;
                y=wrapped(target,font,"Все изученные улучшения и незавершённые проекты старой ветки будут сброшены. Исследование в выбранном месте будет заменено.",{40,y},bounds.size.x-90)+10;
                const double fee=research.exclusiveSwitchFee(id);const double funds=treasury?treasury():0;
                text(target,font,"Штраф: "+dollars(fee)+" (25% стоимости накопленного прогресса). Казна: "+dollars(funds,false),{40,y});y+=32;
                if(!switchError.empty()){text(target,font,switchError,{40,y});y+=28;}
                button(target,font,{{40,y},{230,40}},"Оплатить и перейти",[this,id]{
                    if(switchBranch && switchBranch(slot,id)){pending.clear();switchError.clear();}
                    else switchError="Недостаточно денег или не выполнены требования";
                });
                button(target,font,{{290,y},{180,40}},"Назад",[this]{pending.clear();switchError.clear();});
            } else {
                text(target,font,pending=="__cancel"?"Отменить исследование? Прогресс будет сброшен.":"Заменить исследование? Старый прогресс будет сброшен.",{40,300},19);
                text(target,font,"Потраченные средства не возвращаются.",{40,335});
                button(target,font,{{40,380},{180,40}},pending=="__cancel"?"Отменить":"Заменить",[this] {
                    if(pending=="__cancel") {
                        if(cancelResearch) cancelResearch(slot);
                        else state->cancel(slot);
                    } else if(startResearch) startResearch(slot,pending,true);
                    else state->start(slot,pending,true);
                    pending.clear();
                });
                button(target,font,{{240,380},{180,40}},"Назад",[this]{pending.clear();});
            }
        }
        drawSlotTooltip(target,font);
    }
};
}
