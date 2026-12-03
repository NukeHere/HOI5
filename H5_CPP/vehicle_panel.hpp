#pragma once
#include "research_panel.hpp"
#include "vehicle_models.hpp"

namespace hoi5 {
struct VehiclePanel : ResearchPanel {
    bool open=false, editing=false, nameFocus=false;
    VehicleDesign draft;
    sf::String modelName;
    int parent=0, dropdown=-1;
    struct Module {
        const char* label;
        const char* icon;
        const char* branch;
        int VehicleDesign::*field;
        int first;
        std::vector<std::string> options;
    };
    const std::array<Module,9>& modules() const {
        static const std::array<Module,9> values{{
            {"Тип машины","tank","",nullptr,0,{"Танк","БМП","БМД","БТР"}},
            {"Шасси","vehicles","chassis",&VehicleDesign::chassis,1,{"Шасси I","Шасси II","Шасси III"}},
            {"Броня","steel","armor",&VehicleDesign::armor,1,{"Базовая","Усиленная","Композитная"}},
            {"Защита крыши","shield","roof",&VehicleDesign::roof,0,{"Без модуля","Защита I","Защита II"}},
            {"Двигатель","engine","engines",&VehicleDesign::engine,1,{"Двигатель I","Двигатель II","Двигатель III"}},
            {"Орудие","old_light_artillery","gun",&VehicleDesign::gun,1,{"Орудие I","Орудие II","Противотанковое","Усиленное ПТ"}},
            {"Установка ПТУР","missile","atgm",&VehicleDesign::atgm,0,{"Без установки","ПТУР I","ПТУР II"}},
            {"Динамическая защита","reactive","reactive",nullptr,0,{"Без модуля","Динамическая защита"}},
            {"Профиль атаки","top_attack","topattack",nullptr,0,{"Прямое наведение","Атака сверху"}}
        }};
        static const std::array<Module,9> aircraft{{
            {"Платформа","light_fighter","",nullptr,0,{"Лёгкий истребитель","Многоцелевой истребитель","Ударный самолёт","Ударный вертолёт"}},
            {"Материалы планера","light_fighter","airframe",&VehicleDesign::chassis,1,{"Металлический","Облегчённый","Композитный"}},
            {"Бортовая РЭБ","electronics","airborneew",&VehicleDesign::armor,1,{"Базовая","Цифровая","Комплексная"}},
            {"Радар","electronics","airborneradar",&VehicleDesign::roof,0,{"Базовый","Импульсный","Радар II"}},
            {"Двигатель","engine","jetengines",&VehicleDesign::engine,1,{"Двигатель I","Двигатель II","Двигатель III"}},
            {"Вооружение","missile","airweapons",&VehicleDesign::gun,1,{"Воздух–воздух","Управляемые ракеты","Бомбы","Смешанное"}},
            {"Ракетные подвески","missile","airhardpoints",&VehicleDesign::atgm,0,{"Базовые","Доп. подвески I","Доп. подвески II"}},
            {"Количество двигателей","engine","twinjets",nullptr,0,{"Один","Два"}},
            {"Бортовая электроника","electronics","avionics",nullptr,1,{"Базовая","Цифровая"}}
        }};
        static const auto rotorcraft=[] {
            auto values=aircraft;
            values[5].options={"Неуправляемые ракеты","Управляемые ракеты"};
            return values;
        }();
        if(draft.kind==VehicleKind::attackHelicopter)return rotorcraft;
        return isAircraftModel(draft.kind)?aircraft:values;
    }
    int moduleValue(int slot) const {
        if(auto field=modules()[slot].field)
            return draft.kind==VehicleKind::attackHelicopter && slot==5?std::min(draft.*field,2):draft.*field;
        if(slot==0)return isAircraftModel(draft.kind)?aircraftModelPlatform(draft.kind):int(draft.kind);
        return slot==7?int(draft.reactive):int(draft.topAttack)+(isAircraftModel(draft.kind)?1:0);
    }
    VehicleDesign withModule(int slot,int value) const {
        auto result=draft;
        if(isAircraftModel(draft.kind)) {
            if(auto field=modules()[slot].field)result.*field=value;
            else if(slot==0) {
                result.kind=aircraftModelKind(configuredAircraftTypes[value]);
                if(result.kind==VehicleKind::attackHelicopter)result.gun=std::min(result.gun,2);
            }
            else if(slot==7)result.reactive=value!=0;
            else result.topAttack=value==2;
            return result;
        }
        if(auto field=modules()[slot].field)result.*field=value;
        else if(slot==0)result.kind=VehicleKind(value);
        else if(slot==7)result.reactive=value!=0;
        else result.topAttack=value!=0;
        if(slot==0 && result.kind==VehicleKind::airborne) {
            result.armor=1;
            result.roof=std::min(result.roof,1);
            result.gun=std::min(result.gun,2);
        }
        if(slot==0 && result.kind==VehicleKind::apc)result.gun=1;
        if(slot==1) {
            result.armor=std::min(result.armor,result.chassis);
            if(result.chassis<3)result.gun=std::min(result.gun,result.chassis);
        }
        if(!result.atgm)result.topAttack=false;
        return result;
    }
    static std::string materialName(std::string_view key) {
        if(key=="steel")return "Сталь";
        if(key=="machinery")return "Машины";
        if(key=="electronics")return "Электроника";
        if(key=="chemicals")return "Химикаты";
        if(key=="composite_materials")return "Композиты";
        if(key=="advanced_electronics")return "Продв. электроника";
        if(key=="high_speed_electronics")return "Высокоскор. электроника";
        return std::string(key);
    }
    static void tile(sf::RenderTarget& target,sf::FloatRect card,sf::Color fill) {
        sf::RectangleShape shape(card.size);
        shape.setPosition(card.position);
        shape.setFillColor(fill);
        target.draw(shape);
    }
    static void vehiclePortrait(sf::RenderTarget& target,sf::FloatRect card,const VehicleDesign& design) {
        tile(target,card,{24,41,54});
        for(float x=16;x<card.size.x;x+=20)
            tile(target,{card.position+sf::Vector2f{x,0},{1,card.size.y}},{32,52,66});
        for(float y=16;y<card.size.y;y+=20)
            tile(target,{card.position+sf::Vector2f{0,y},{card.size.x,1}},{32,52,66});
        const float u=std::min(card.size.x/242.f,card.size.y/128.f);
        const auto origin=card.position+(card.size-sf::Vector2f{222*u,107*u})/2.f;
        const auto part=[&](float x,float y,float w,float h,sf::Color color) {
            tile(target,{origin+sf::Vector2f{x,y}*u,sf::Vector2f{w,h}*u},color);
        };
        if(design.kind==VehicleKind::attackHelicopter) {
            const auto polygon=[&](std::initializer_list<sf::Vector2f> corners,sf::Color color) {
                sf::ConvexShape face(corners.size());
                std::size_t index=0;
                for(auto corner:corners)face.setPoint(index++,corner*u);
                face.setPosition(origin);
                face.setFillColor(color);
                target.draw(face);
            };
            const sf::Color light{163,185,158}, hull{107,144,131}, shadow{52,78,79};
            const sf::Color glass{60,106,131}, glassLight{140,193,201}, dark{30,48,57}, trim{217,191,117};
            polygon({{19,45},{62,58},{117,55},{110,70},{60,65},{22,52}},shadow);
            polygon({{20,42},{66,55},{111,53},{102,61},{62,61},{19,49}},hull);
            polygon({{13,22},{25,23},{37,52},{25,58},{17,48}},hull);
            polygon({{13,22},{25,23},{30,33},{17,32}},light);
            polygon({{39,53},{61,46},{77,50},{69,56}},light);
            part(19,40,11,3,trim);
            part(11,28,2,24,light);part(2,38,22,2,light);
            part(9,36,6,6,dark);
            polygon({{74,49},{95,37},{141,38},{157,51},{178,66},{171,75},{109,80},{82,71}},hull);
            polygon({{82,66},{114,72},{181,63},{187,67},{181,76},{112,83},{87,77}},shadow);
            polygon({{92,47},{104,34},{139,35},{151,46},{142,54},{100,54}},light);
            polygon({{95,39},{108,32},{141,33},{151,44},{143,48},{104,47}},shadow);
            if(design.reactive) {
                polygon({{93,43},{104,38},{133,39},{139,46},{129,51},{96,50}},hull);
                part(98,43,9,3,dark);
            }
            polygon({{141,44},{157,45},{173,57},{161,63},{146,59}},dark);
            polygon({{144,46},{156,47},{167,56},{159,59},{148,57}},glass);
            polygon({{161,60},{172,55},{186,63},{180,69},{165,69}},glass);
            polygon({{147,48},{154,48},{159,52},{151,52}},glassLight);
            part(183,64,5,3,trim);
            part(120,58,14,2,light);part(98,57,9,2,shadow);
            if(design.roof) {
                part(119,17,5,8,shadow);
                polygon({{111,17},{114,13},{129,13},{133,17},{129,21},{114,21}},hull);
                part(115,14,13,2,light);
            }
            part(119,24,4,14,shadow);
            polygon({{16,27},{117,24},{216,25},{219,28},{123,28},{20,31}},light);
            polygon({{118,24},{42,17},{39,20},{120,27},{190,34},{195,32}},hull);
            part(115,23,11,6,dark);
            polygon({{111,77},{117,79},{111,89},{104,89}},shadow);
            polygon({{160,77},{166,77},{165,89},{158,89}},shadow);
            polygon({{88,87},{171,87},{181,83},{182,87},{174,92},{88,92}},light);
            polygon({{97,63},{126,63},{146,72},{133,76},{108,70}},light);
            for(int mount=0;mount<=design.atgm;++mount) {
                const float y=72+mount*4.f;
                part(119,y,27,3,shadow);part(140,y,6,3,trim);
            }
            if(design.armor>1)part(78,56,4,8,trim);
            return;
        }
        if(isAircraftModel(design.kind)) {
            const auto shape=[&](std::initializer_list<sf::Vector2f> corners,sf::Color color,bool mirror=false) {
                sf::ConvexShape panel(corners.size());
                std::size_t n=0;
                for(auto point:corners) {
                    if(mirror)point.y=108.f-point.y;
                    panel.setPoint(n++,point*u);
                }
                panel.setPosition(origin);panel.setFillColor(color);target.draw(panel);
            };
            const sf::Color skin{112,151,140}, leading{149,179,156}, underside{55,83,91};
            const sf::Color window{65,107,137}, edge{148,197,208}, exhaust{35,51,60};
            const auto kind=design.kind;
            for(bool mirror:{false,true}) {
                if(kind==VehicleKind::lightFighter) {
                    shape({{142,48},{78,11},{60,12},{58,47}},skin,mirror);
                    shape({{142,48},{78,11},{63,12},{97,32}},leading,mirror);
                    shape({{57,48},{30,32},{18,32},{23,49}},underside,mirror);
                } else if(kind==VehicleKind::multirole) {
                    shape({{151,44},{102,12},{75,9},{65,23},{81,48}},skin,mirror);
                    shape({{151,44},{102,12},{75,9},{107,29}},leading,mirror);
                    shape({{62,43},{41,21},{21,20},{22,32},{37,47}},underside,mirror);
                    shape({{83,39},{54,34},{24,37},{18,43},{26,50},{80,47}},skin,mirror);
                    shape({{41,35},{34,25},{19,22},{21,38}},leading,mirror);
                } else {
                    shape({{55,44},{43,30},{21,29},{17,33},{17,42},{31,49}},underside,mirror);
                    shape({{126,43},{117,12},{113,8},{97,8},{91,14},{78,43},{96,51}},skin,mirror);
                    shape({{126,43},{117,12},{113,8},{107,8},{112,15},{120,43}},leading,mirror);
                    shape({{89,42},{94,30},{104,14},{99,14},{92,29},{85,42}},underside,mirror);
                    for(int mount=0;mount<=design.atgm;++mount) {
                        const float station=17.f+7.f*mount;
                        shape({{112,station},{107,station-2},{92,station-2},{89,station},
                            {92,station+2},{107,station+2}},exhaust,mirror);
                    }
                    if(design.reactive) {
                        shape({{84,36},{76,31},{54,31},{45,35},{45,43},{54,46},{77,45},{84,41}},skin,mirror);
                        shape({{80,36},{76,33},{55,33},{51,36}},leading,mirror);
                        shape({{55,35},{46,35},{46,43},{55,43}},exhaust,mirror);
                    }
                }
            }
            if(kind==VehicleKind::lightFighter) {
                shape({{217,54},{173,43},{119,42},{60,45},{18,49},{18,59},{60,63},{119,66},{173,65}},skin);
                shape({{193,54},{168,47},{150,48},{141,54},{150,60},{168,61}},window);
                shape({{171,48},{155,49},{149,52},{169,51}},edge);
                part(16,50,12,8,exhaust);
                if(design.reactive){part(19,45,19,4,underside);part(19,59,19,4,underside);}
            } else if(kind==VehicleKind::multirole) {
                shape({{219,54},{182,40},{132,39},{92,44},{28,44},{18,52},{25,64},{92,64},{132,69},{182,68}},skin);
                shape({{190,54},{174,45},{151,46},{140,52},{140,57},{153,63},{175,62}},window);
                part(24,44,21,5,exhaust);part(24,59,21,5,exhaust);
                if(!design.reactive)part(25,51,18,6,underside);
            } else {
                shape({{206,54},{203,48},{194,43},{179,41},{137,40},{102,41},{27,48},
                    {21,51},{21,57},{27,60},{102,67},{137,68},{179,67},{194,65},{203,60}},skin);
                shape({{202,54},{198,49},{185,45},{172,44},{152,44},{144,48},{171,49},{191,50}},leading);
                shape({{177,54},{169,47},{151,46},{140,50},{140,58},{151,62},{169,61}},window);
                shape({{173,51},{167,48},{156,48},{149,51}},edge);
                part(150,47,2,14,underside);
                if(!design.reactive)part(21,51,13,6,exhaust);
            }
            return;
        }
        const bool tank=design.kind==VehicleKind::tank, wheels=design.kind==VehicleKind::apc;
        const bool airborne=design.kind==VehicleKind::airborne;
        const sf::Color hull{99,133,126}, light{137,169,152}, dark{49,73,77}, track{32,48,55};
        if(!wheels)part(14,69,airborne?145:166,35,track);
        for(int i=0;i<(wheels?4:airborne?5:6);++i) {
            sf::CircleShape wheel((wheels?15.f:12.f)*u);
            wheel.setFillColor(track);
            wheel.setOutlineThickness(u);
            wheel.setOutlineColor(light);
            wheel.setPosition(origin+sf::Vector2f{float(19+i*(wheels?43:27)),76}*u);
            target.draw(wheel);
        }
        sf::ConvexShape body(6);
        for(const auto& [i,point]:std::array<std::pair<std::size_t,sf::Vector2f>,6>{{
                {0,{9,61}},{1,{27,47}},{2,{147,47}},{3,{185,59}},{4,{171,79}},{5,{18,79}}
            }})body.setPoint(i,point*u);
        if(airborne) {
            body.setScale({.87f,.88f});
            body.setPosition(origin+sf::Vector2f{12,9}*u);
        } else body.setPosition(origin);
        body.setFillColor(hull);target.draw(body);
        if(wheels)part(37,44,55,18,light);
        part(30,52,110,4,light);
        part(42,59,48,3,dark);
        part(tank?74:94,tank?28:34,tank?61:37,tank?22:14,light);
        part(tank?124:123,tank?34:37,tank?float(72+design.gun*5):47,tank?6:4,light);
        if(design.atgm)part(116,22,28,5,{205,185,124});
        if(design.roof)part(74,23,37,4,{205,185,124});
        if(design.reactive)for(int i=0;i<5;++i)part(74+i*17,65,13,7,{205,185,124});
    }
    static std::string number(double value) {
        if(std::abs(value)>=1000.)return (value<0?"−":"")+formatAmount(std::abs(value));
        std::ostringstream out;
        out << std::fixed << std::setprecision(3) << value;
        auto result=out.str();
        while(result.back()=='0')result.pop_back();
        if(result.back()=='.')result.pop_back();
        return result;
    }
    static std::string change(double n) {
        return (n>0?"+":"")+number(n);
    }
    static std::vector<std::string> moduleImpact(const VehicleRecipe& base,const VehicleRecipe& next) {
        std::vector<std::string> rows;
        const auto add=[&](const std::string& name,double n) {
            if(std::abs(n)>1e-8)rows.push_back(name+"  "+change(n));
        };
        if(isAircraftModel(next.design.kind)) {
            const auto before=aircraftModelPerformance(base.design),after=aircraftModelPerformance(next.design);
            add("Тяга",after.thrust-before.thrust);
            add("Дальность, гексы",after.range-before.range);
            add("Обнаружение",after.detection-before.detection);
            add("Манёвренность",after.maneuver-before.maneuver);
            add("Пустая масса, т",after.emptyMass-before.emptyMass);
            add("Макс. взлётная масса, т",after.takeoffLimit-before.takeoffLimit);
            add("Масса вооружения, т",after.payload-before.payload);
            add("Ракеты",after.missiles-before.missiles);
            add("РЭБ",after.ew-before.ew);
        } else {
        add("Броня лба",next.stats.frontArmor-base.stats.frontArmor);
        add("Броня крыши",next.stats.topArmor-base.stats.topArmor);
        add("Атака по пехоте",next.stats.softAttack-base.stats.softAttack);
        add("Атака в лоб",next.stats.frontAttack-base.stats.frontAttack);
        add("Атака сверху",next.stats.topAttack-base.stats.topAttack);
        add("Пробитие лба",next.stats.frontPiercing-base.stats.frontPiercing);
        add("Пробитие крыши",next.stats.topPiercing-base.stats.topPiercing);
        add("Скорость",next.stats.speed-base.stats.speed);
        add("Расход топлива",next.stats.fuel-base.stats.fuel);
        }
        add("Надёжность, п.п.",100*(next.stats.reliability-base.stats.reliability));
        add("Трудоёмкость, ПМ·мес.",next.work-base.work);
        add("Деньги",next.money-base.money);
        for(const auto& [key,amount]:next.resources) {
            auto previous=base.resources.find(key);
            add(materialName(key),amount-(previous==base.resources.end()?0.:previous->second));
        }
        for(const auto& [key,amount]:base.resources)if(!next.resources.contains(key))add(materialName(key),-amount);
        return rows;
    }
    float scroll=0,maximumScroll=0;
    std::string message;
    std::function<int(std::string,const VehicleDesign&,int)> create;
    std::function<void()> changed;
    std::function<double(std::string_view)> materialPrice;
    VehicleCountry* country=nullptr;
    void newModel(VehicleKind kind=VehicleKind::tank) {
        open=editing=true;draft={};draft.kind=kind;parent=0;const std::string name="Новая модель";modelName=sf::String::fromUtf8(name.begin(),name.end());
        message.clear();nameFocus=false;scroll=0;dropdown=-1;
    }
    bool event(const sf::Event& e) {
        if(!open)return false;
        if(const auto* t=e.getIf<sf::Event::TextEntered>();t && editing && nameFocus) {
            if(t->unicode==8 && !modelName.isEmpty())modelName.erase(modelName.getSize()-1,1);
            else if(t->unicode>=32 && t->unicode!=127 && modelName.getSize()<40)modelName+=sf::String(t->unicode);
            return true;
        }
        if(const auto* k=e.getIf<sf::Event::KeyPressed>();k && k->code==sf::Keyboard::Key::Escape) {
            if(dropdown>=0)dropdown=-1;else {open=false;editing=false;nameFocus=false;}return true;
        }
        if(const auto* w=e.getIf<sf::Event::MouseWheelScrolled>();w && bounds.contains(sf::Vector2f(w->position))) {
            dropdown=-1;scroll=std::clamp(scroll-w->delta*60,0.f,maximumScroll);return true;
        }
        if(e.is<sf::Event::MouseMoved>() || e.is<sf::Event::MouseButtonPressed>() || e.is<sf::Event::MouseButtonReleased>())
            {ResearchPanel::event(e);return true;}
        return false;
    }
    static std::string utf8(const sf::String& value) {const auto bytes=value.toUtf8();return {bytes.begin(),bytes.end()};}
    void edit(const VehicleRecipe& recipe) {
        editing=true;parent=recipe.id;draft=recipe.design;dropdown=-1;
        const auto name=recipe.name+" М";modelName=sf::String::fromUtf8(name.begin(),name.end());message.clear();scroll=0;
    }
    void draw(sf::RenderWindow& target,const sf::Font& font,VehicleModelRegistry& registry,VehicleCountry& state,
              const ResearchState& research,double totalPower,double money) {
        country=&state;hits.clear();const auto size=target.getSize();
        bounds={{8,88},{float(size.x)-16,float(size.y)-100}};
        sf::RectangleShape bg(bounds.size);bg.setPosition(bounds.position);bg.setFillColor({19,27,36,254});target.draw(bg);
        text(target,font,editing?(isAircraftModel(draft.kind)?"Конструктор авиации":"Конструктор боевой машины"):"Рецепты боевых машин",{24,101},23);
        button(target,font,{{float(size.x)-144,98},{120,32}},"К производству",[this]{open=false;nameFocus=false;dropdown=-1;});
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
                    fitted(target,font,number(line->power)+" ПМ · до "+number(line->power/recipe->work)+" ед./мес.",
                        {250,y+68},292,15);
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
        const sf::FloatRect area{{24,145},{bounds.size.x-32,bounds.size.y-105}};
        const float left=area.position.x+8, width=area.size.x-16;
        const bool twoColumns=width>=700;
        const float controlWidth=twoColumns?std::min(400.f,width*.45f):width;
        const float detailWidth=twoColumns?width-controlWidth-16:width;
        maximumScroll=std::max(0.f,(twoColumns?770.f:1380.f)-area.size.y);
        scroll=std::clamp(scroll,0.f,maximumScroll);
        const auto old=ProductionPanel::clip(target,area);
        float y=153-scroll;
        const std::size_t firstHit=hits.size();
        button(target,font,{{left,y},{controlWidth,34}},"",[this]{nameFocus=true;dropdown=-1;});
        fitted(target,font,utf8(modelName)+(nameFocus?" |":""),{left+9,y+7},controlWidth-18,16);
        y+=45;
        sf::FloatRect anchor;
        for(int slot=0;slot<int(modules().size());++slot) {
            const auto& module=modules()[slot];
            const sf::FloatRect field{{left,y},{controlWidth,47}};
            const auto shade=dropdown==slot?sf::Color{58,93,109}:sf::Color{36,58,74};
            button(target,font,field,"",[this,slot]{nameFocus=false;dropdown=dropdown==slot?-1:slot;},shade);
            productionGlyph(target,{left+8,y+7},31,module.icon,{157,199,192});
            fitted(target,font,module.label,{left+48,y+4},controlWidth-78,12);
            fitted(target,font,module.options[moduleValue(slot)-module.first],{left+48,y+20},controlWidth-77,16);
            sf::ConvexShape arrow(3);
            arrow.setPoint(0,{0,0});arrow.setPoint(1,{10,0});arrow.setPoint(2,{5,6});
            arrow.setPosition({left+controlWidth-22,y+20});
            arrow.setFillColor({157,199,192});
            target.draw(arrow);
            if(dropdown==slot)anchor=field;
            y+=52;
        }
        const auto error=vehicleDesignError(draft,research);
        if(!error.empty())y=wrapped(target,font,error,{left,y},controlWidth);
        if(!message.empty())y=wrapped(target,font,message,{left,y},controlWidth);
        const float saveWidth=std::min(controlWidth*.71f,255.f);
        if(error.empty())button(target,font,{{left,y},{saveWidth,36}},parent?"Сохранить версию":"Сохранить чертёж",[this]{
            try {
                if(create)create(utf8(modelName),draft,parent);
                open=false;editing=false;nameFocus=false;dropdown=-1;scroll=0;
                if(changed)changed();
            } catch(const std::exception& e){message=e.what();}
        },{49,89,82});
        else tile(target,{{left,y},{saveWidth,36}},{49,55,63});
        button(target,font,{{left+saveWidth+8,y},{controlWidth-saveWidth-8,36}},"Отмена",[this]{
            open=false;editing=false;nameFocus=false;dropdown=-1;scroll=0;
        });
        const float x=twoColumns?left+controlWidth+16:left;
        float sy=twoColumns?153-scroll:y+52;
        vehiclePortrait(target,{{x,sy},{detailWidth,156}},draft);
        fitted(target,font,vehicleKindName(draft.kind),{x+12,sy+8},detailWidth-24,16);
        sy+=168;
        static const ResearchState catalog=[] {
            ResearchState all;
            for(const auto& technology:researchCatalog())all.completed.insert(technology.id);
            return all;
        }();
        const auto model=makeVehicleRecipe(1,0,"preview",draft,catalog);
        const auto summary=[&](const std::string& label,double value) {
            fitted(target,font,label+"  "+number(value),{x+8,sy},detailWidth-16,15);
            sy+=22;
        };
        summary("Деньги на машину",model.money);
        summary("Трудоёмкость, ПМ·мес./ед.",model.work);
        summary("Выпуск при 100 ПМ, ед./мес.",100/model.work);
        if(totalPower>0)summary("При всей мощности страны, ед./мес.",totalPower/model.work);
        const double precision=1.-.03*research.level("precision");
        if(materialPrice) {
            double cost=model.money;
            for(const auto& [key,amount]:model.resources)cost+=amount*precision*materialPrice(key);
            summary("Деньги и материалы по рынку",cost);
        }
        sy+=8;
        if(isAircraftModel(draft.kind)) {
            const auto air=aircraftModelPerformance(draft);
            summary("Тяга",air.thrust);
            summary("Дальность, гексы",air.range);
            summary("Обнаружение",air.detection);
            summary("Манёвренность",air.maneuver);
            summary("Пустая масса, т",air.emptyMass);
            summary("Макс. взлётная масса, т",air.takeoffLimit);
            summary("Масса вооружения, т",air.payload);
            summary("Ракеты",air.missiles);
            summary("РЭБ",air.ew);
        } else {
        summary("Броня лба",model.stats.frontArmor);
        summary("Броня крыши",model.stats.topArmor);
        summary("Атака по пехоте",model.stats.softAttack);
        summary("Атака в лоб",model.stats.frontAttack);
        summary("Атака сверху",model.stats.topAttack);
        summary("Пробитие лба",model.stats.frontPiercing);
        summary("Скорость",model.stats.speed);
        summary("Расход топлива",model.stats.fuel);
        }
        summary("Надёжность, %",model.stats.reliability*100.);
        const bool splitDetails=detailWidth>=490;
        const float materialX=splitDetails?x+detailWidth*.56f:x;
        const float materialWidth=splitDetails?detailWidth*.44f:detailWidth;
        const float portraitTop=twoColumns?153-scroll:y+52;
        float materialY=splitDetails?portraitTop+172:sy+8;
        text(target,font,"Материалы на машину",{materialX+8,materialY},16);
        materialY+=29;
        for(const auto& [key,amount]:model.resources) {
            fitted(target,font,materialName(key)+"  "+number(amount*precision),{materialX+8,materialY},materialWidth-16,15);
            materialY+=22;
        }
        if(dropdown>=0 && area.findIntersection(anchor)) {
            const int slot=dropdown;
            const auto& module=modules()[slot];
            int optionCount=0;
            const auto available=[&](int i) {
                return i==0 || !*module.branch || research.completed.contains(module.branch+std::to_string(module.first+i));
            };
            for(int i=0;i<int(module.options.size());++i)if(available(i))++optionCount;
            const float popupHeight=optionCount*34.f+8;
            float rowY=anchor.position.y+anchor.size.y;
            if(rowY+popupHeight>area.position.y+area.size.y)rowY=std::max(area.position.y,anchor.position.y-popupHeight);
            const sf::FloatRect popup{{left,rowY},{controlWidth,popupHeight}};
            hits.push_back({area,[this]{dropdown=-1;}});
            tile(target,popup,{15,29,39});
            rowY+=4;
            std::vector<std::string> tip;
            std::string tipName;
            for(int i=0;i<int(module.options.size());++i) {
                if(!available(i))continue;
                const auto next=withModule(slot,module.first+i);
                const auto why=vehicleDesignError(next,research);
                const sf::FloatRect option{{left+4,rowY},{controlWidth-8,32}};
                const bool hover=option.contains(pointer);
                tile(target,option,hover?sf::Color{66,96,109}:sf::Color{34,54,69});
                productionGlyph(target,{left+8,rowY+4},23,module.icon,why.empty()?sf::Color{157,199,192}:sf::Color{132,139,145});
                fitted(target,font,module.options[i],{left+38,rowY+5},controlWidth-48,15);
                hits.push_back({option,[this,next,why]{
                    if(why.empty()){draft=next;dropdown=-1;}
                }});
                if(hover) {
                    tipName=module.options[i];
                    if(!why.empty())tip.push_back(why);
                    else {
                        auto current=model;
                        auto candidate=makeVehicleRecipe(1,0,"preview",next,research);
                        for(auto& [key,amount]:current.resources)amount*=precision;
                        for(auto& [key,amount]:candidate.resources)amount*=precision;
                        tip=moduleImpact(current,candidate);
                        if(tip.empty())tip.push_back("Характеристики и затраты совпадают");
                    }
                }
                rowY+=34;
            }
            if(!tip.empty()) {
                const float tipWidth=std::min(300.f,area.size.x-16);
                const float tipHeight=35.f+22.f*tip.size();
                const float tx=twoColumns?x:std::max(left,left+controlWidth-tipWidth);
                const float ty=twoColumns?std::clamp(pointer.y,area.position.y,std::max(area.position.y,area.position.y+area.size.y-tipHeight)):
                    std::clamp(popup.position.y+popup.size.y+4,area.position.y,std::max(area.position.y,area.position.y+area.size.y-tipHeight));
                tile(target,{{tx,ty},{tipWidth,tipHeight}},{13,24,34});
                fitted(target,font,tipName,{tx+9,ty+7},tipWidth-18,16);
                for(std::size_t i=0;i<tip.size();++i)
                    fitted(target,font,tip[i],{tx+9,ty+30+22.f*i},tipWidth-18,14);
            }
        }
        target.setView(old);
        for(std::size_t i=firstHit;i<hits.size();++i) {
            if(auto clipped=hits[i].bounds.findIntersection(area))hits[i].bounds=*clipped;
            else hits[i].bounds.size={0,0};
        }
    }
};
}
