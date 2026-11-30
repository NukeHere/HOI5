#pragma once
#include "research_panel.hpp"
#include "vehicle_models.hpp"

namespace hoi5 {
struct VehiclePanel : ResearchPanel {
    bool open=false, editing=false, nameFocus=false;
    VehicleDesign draft;
    sf::String modelName;
    int parent=0;
    float scroll=0,maximumScroll=0;
    std::string message;
    std::function<int(std::string,const VehicleDesign&,int)> create;
    std::function<void()> changed;
    VehicleCountry* country=nullptr;
    void newModel(VehicleKind kind=VehicleKind::tank) {
        open=editing=true;draft={};draft.kind=kind;parent=0;const std::string name="Новая модель";modelName=sf::String::fromUtf8(name.begin(),name.end());
        message.clear();nameFocus=false;scroll=0;
    }
    bool event(const sf::Event& e) {
        if(!open)return false;
        if(const auto* t=e.getIf<sf::Event::TextEntered>();t && editing && nameFocus) {
            if(t->unicode==8 && !modelName.isEmpty())modelName.erase(modelName.getSize()-1,1);
            else if(t->unicode>=32 && t->unicode!=127 && modelName.getSize()<40)modelName+=sf::String(t->unicode);
            return true;
        }
        if(const auto* k=e.getIf<sf::Event::KeyPressed>();k && k->code==sf::Keyboard::Key::Escape) {
            if(editing){editing=false;nameFocus=false;}else open=false;return true;
        }
        if(const auto* w=e.getIf<sf::Event::MouseWheelScrolled>();w && bounds.contains(sf::Vector2f(w->position))) {
            scroll=std::clamp(scroll-w->delta*60,0.f,maximumScroll);return true;
        }
        if(e.is<sf::Event::MouseMoved>() || e.is<sf::Event::MouseButtonPressed>() || e.is<sf::Event::MouseButtonReleased>())
            {ResearchPanel::event(e);return true;}
        return false;
    }
    static std::string utf8(const sf::String& value) {const auto bytes=value.toUtf8();return {bytes.begin(),bytes.end()};}
    void edit(const VehicleRecipe& recipe) {
        editing=true;parent=recipe.id;draft=recipe.design;
        const auto name=recipe.name+" М";modelName=sf::String::fromUtf8(name.begin(),name.end());message.clear();scroll=0;
    }
    void draw(sf::RenderWindow& target,const sf::Font& font,VehicleModelRegistry& registry,VehicleCountry& state,
              const ResearchState& research,double totalPower,double money) {
        country=&state;hits.clear();const auto size=target.getSize();
        bounds={{8,88},{float(size.x)-16,float(size.y)-100}};
        sf::RectangleShape bg(bounds.size);bg.setPosition(bounds.position);bg.setFillColor({19,27,36,254});target.draw(bg);
        text(target,font,editing?"Конструктор боевой машины":"Рецепты боевых машин",{24,101},23);
        button(target,font,{{float(size.x)-144,98},{120,32}},"К производству",[this]{open=false;nameFocus=false;});
        if(!editing) {
            button(target,font,{{24,145},{200,36}},"+ Создать модель",[this]{newModel();});
            double assigned=0;for(const auto& line:state.lines)assigned+=line.power;
            text(target,font,"Модели: "+formatAmount(assigned)+" / "+formatAmount(totalPower)+" ПМ; казна "+formatAmount(money),{240,153});
            const sf::FloatRect area{{24,199},{bounds.size.x-32,bounds.size.y-130}};
            maximumScroll=std::max(0.f,float(state.owned.size())*138-area.size.y);scroll=std::clamp(scroll,0.f,maximumScroll);
            const auto old=ProductionPanel::clip(target,area);
            int row=0;for(int id:state.owned) {
                const auto* recipe=registry.find(id);if(!recipe)continue;
                const float y=area.position.y+row++*138-scroll;if(y+130<area.position.y || y>area.position.y+area.size.y)continue;
                productionGlyph(target,{32,y+12},42,vehicleFamily(recipe->design.kind));
                text(target,font,recipe->name+" · "+vehicleKindName(recipe->design.kind),{86,y+8},19);
                text(target,font,"Цена "+formatAmount(recipe->money)+"; трудоёмкость "+formatAmount(recipe->work)+" ПМ·мес.; склад "+formatAmount(state.stock.models[id]),{86,y+36},14);
                auto line=std::ranges::find(state.lines,id,&VehicleLine::model);
                button(target,font,{{86,y+66},{155,32}},"Редактировать",[this,recipe]{edit(*recipe);});
                if(line==state.lines.end())button(target,font,{{250,y+66},{180,32}},"Добавить рецепт",[this,id]{country->lines.push_back({id,0});if(changed)changed();});
                else {
                    const auto index=std::size_t(line-state.lines.begin());
                    text(target,font,formatAmount(line->power)+" ПМ; выпуск "+formatAmount(line->actual)+" за тик",{250,y+68});
                    button(target,font,{{550,y+64},{40,32}},"−",[this,index]{country->lines[index].power=std::max(0.,country->lines[index].power-10);if(changed)changed();});
                    button(target,font,{{600,y+64},{40,32}},"+",[this,index]{country->lines[index].power+=10;if(changed)changed();});
                    button(target,font,{{650,y+64},{100,32}},"Убрать",[this,index]{country->lines.erase(country->lines.begin()+index);if(changed)changed();});
                    if(!line->limit.empty())text(target,font,line->limit,{250,y+102},13);
                }
            }
            target.setView(old);
            for(auto& h:hits)if(auto clipped=h.bounds.findIntersection(area))h.bounds=*clipped;else if(h.bounds.position.y>=area.position.y)h.bounds.size={0,0};
            return;
        }
        maximumScroll=250;scroll=std::clamp(scroll,0.f,maximumScroll);
        const sf::FloatRect area{{24,145},{bounds.size.x-32,bounds.size.y-105}};
        const auto old=ProductionPanel::clip(target,area);float y=153-scroll;
        button(target,font,{{32,y},{420,36}},"Название: "+utf8(modelName)+(nameFocus?" |":""),[this]{nameFocus=true;});
        y+=48;
        const auto choose=[&](const std::string& label,int value,int minimum,int maximum,std::function<void(int)> setter) {
            text(target,font,label,{32,y+6},16);text(target,font,std::to_string(value),{330,y+6},17);
            button(target,font,{{374,y},{36,32}},"−",[=]{setter(std::max(minimum,value-1));});
            button(target,font,{{418,y},{36,32}},"+",[=]{setter(std::min(maximum,value+1));});y+=43;
        };
        text(target,font,"Тип: "+vehicleKindName(draft.kind),{32,y+6},17);
        button(target,font,{{330,y},{124,32}},"Сменить тип",[this]{draft.kind=VehicleKind((int(draft.kind)+1)%4);});y+=43;
        choose("Шасси I–III",draft.chassis,1,3,[this](int v){draft.chassis=v;});
        choose("Броня: базовая / усиленная / композит",draft.armor,1,3,[this](int v){draft.armor=v;});
        choose("Защита крыши: нет / I / II",draft.roof,0,2,[this](int v){draft.roof=v;});
        choose("Двигатель I–III",draft.engine,1,3,[this](int v){draft.engine=v;});
        choose("Орудие: I / II / ПТ / усиленное ПТ",draft.gun,1,4,[this](int v){draft.gun=v;});
        choose("Установка ПТУР: нет / I / II",draft.atgm,0,2,[this](int v){draft.atgm=v;});
        button(target,font,{{32,y},{422,32}},draft.reactive?"Динамическая защита: да":"Динамическая защита: нет",[this]{draft.reactive=!draft.reactive;});y+=42;
        button(target,font,{{32,y},{422,32}},draft.topAttack?"Атака сверху: да":"Атака сверху: нет",[this]{draft.topAttack=!draft.topAttack;});y+=48;
        const auto error=vehicleDesignError(draft,research);
        float sy=206-scroll;const float x=std::max(485.f,bounds.size.x*.52f);
        productionGlyph(target,{x,153-scroll},48,vehicleFamily(draft.kind));
        // Preview uses unlocked technologies only for calculation; the actual save validates the country's research.
        ResearchState preview;for(const auto& t:researchCatalog())preview.completed.insert(t.id);
        if(vehicleDesignError(draft,preview).empty()) {
            const auto model=makeVehicleRecipe(1,0,"preview",draft,preview);
            for(const auto& value:std::vector<std::string>{
                "Цена: "+formatAmount(model.money),"Трудоёмкость: "+formatAmount(model.work)+" ПМ·месяцев",
                "Лобовая броня: "+formatAmount(model.stats.frontArmor),"Броня крыши: "+formatAmount(model.stats.topArmor),
                "Лобовая атака: "+formatAmount(model.stats.frontAttack),"Атака сверху: "+formatAmount(model.stats.topAttack),
                "Пробитие: "+formatAmount(model.stats.frontPiercing),"Скорость: "+formatAmount(model.stats.speed),
                "Расход топлива: "+formatAmount(model.stats.fuel)}) {text(target,font,value,{x,sy},16);sy+=27;}
            text(target,font,"Ресурсы на одну машину:",{x,sy},16);sy+=30;
            const std::map<std::string,std::string> labels{{"steel","Сталь"},{"machinery","Машины"},{"electronics","Электроника"},{"chemicals","Химикаты"}};
            for(auto [key,amount]:model.resources){text(target,font,(labels.contains(key)?labels.at(key):key)+": "+formatAmount(amount),{x,sy},15);sy+=25;}
        }
        if(!error.empty()){text(target,font,error,{32,y},14);y+=32;}
        if(!message.empty()){text(target,font,message,{32,y},14);y+=32;}
        button(target,font,{{32,y},{260,36}},parent?"Сохранить новую версию":"Сохранить рецепт",[this]{
            try {if(create)create(utf8(modelName),draft,parent);editing=false;nameFocus=false;scroll=0;if(changed)changed();}
            catch(const std::exception& e){message=e.what();}
        });
        button(target,font,{{310,y},{144,36}},"Отмена",[this]{editing=false;nameFocus=false;scroll=0;});
        target.setView(old);
        for(auto& h:hits)if(h.bounds.position.y>=145) {if(auto clipped=h.bounds.findIntersection(area))h.bounds=*clipped;else h.bounds.size={0,0};}
    }
};
}
