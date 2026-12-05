#pragma once
#include <SFML/Graphics.hpp>
#include <sstream>
#include <vector>
#include <string>
#include <algorithm>
namespace hoi5 {
struct ControlBinding {
    std::string id, name, help, context;
    sf::Keyboard::Scancode scan;
    int mods=0;
};
struct Controls {
    std::vector<ControlBinding> bindings;
    Controls() {
        using S=sf::Keyboard::Scancode;
        auto add=[&](std::string id,std::string name,S scan,int mods=0,std::string context="global",std::string help="") {
            bindings.push_back({id,name,help,context,scan,mods});
        };
        add("pause","Пауза",S::Space);
        add("menu","Отмена / меню",S::Escape,0,"global","Отменить действие, закрыть окно, снять выделение, затем открыть меню. Esc также всегда доступен.");
        add("left_alt","Камера влево — дополнительно",S::Left);add("right_alt","Камера вправо — дополнительно",S::Right);
        add("up_alt","Камера вверх — дополнительно",S::Up);add("down_alt","Камера вниз — дополнительно",S::Down);
        add("camera_fast","Ускорить камеру — удерживать",S::LShift);

        add("quicksave","Быстрое сохранение",S::S,1);add("quickload","Загрузить быстрое сохранение",S::L,1,"global","Открывает сохранение для подтверждения загрузки.");
        add("map","Выбор слоя карты",S::M);add("map_previous","Предыдущий слой карты",S::M,2);
        add("help","Справка",S::F1);add("warning","Следующее предупреждение",S::J);add("warning_previous","Предыдущее предупреждение",S::J,2);

        for(int i=0;i<5;++i)add("speed"+std::to_string(i+1),"Скорость "+std::to_string(i+1),S(int(S::Num1)+i));
        add("slower","Снизить скорость",S::Hyphen); add("faster","Повысить скорость",S::Equal);
        add("trade","Торговля",S::Q);add("resources","Ресурсы",S::E);add("research","Исследования",S::R);
        add("production","Производство",S::T);add("army","Армия",S::V);add("construction","Строительство",S::B);
        add("politics","Своя страна",S::Z);add("economy","Бюджет",S::P);add("diplomacy","Дипломатия",S::X);
        add("left","Камера влево",S::A);add("right","Камера вправо",S::D);add("up","Камера вверх",S::W);add("down","Камера вниз",S::S);
        add("capital","К столице",S::Home);add("focus","К выделению",S::Tab);
        add("front","Линия фронта",S::F,0,"army","Выберите армию, затем укажите свой гекс у границы. Армия займёт связанный фронт.");
        add("front_part","Участок фронта",S::F,2,"army","Проведите мышью вдоль границы, чтобы назначить только выбранный участок.");
        add("defend","Рубеж обороны",S::H,0,"army","Нарисуйте рубеж по своим гексам.");
        add("offensive","Линия наступления",S::N,0,"army","Нарисуйте цель на чужой территории. Для выполнения включите план армии.");
        add("execute","Выполнение плана",S::Enter,1,"army","Приостановить или продолжить выполнение плана, сохранив нарисованные линии.");
        add("stop","Остановить войска",S::Backspace,0,"army","Отменяет маршруты выбранных дивизий. Не отменяет обязательное отступление.");
        add("create_army","Создать армию",S::G,1,"army");
        for(int i=0;i<9;++i) {
            add("army"+std::to_string(i),"Выбрать армию "+std::to_string(i+1),S(int(S::Num1)+i),1,"global","Номер соответствует постоянному месту армии. Повторное нажатие перемещает камеру к армии.");
            add("army_add"+std::to_string(i),"Добавить армию "+std::to_string(i+1),S(int(S::Num1)+i),3);
        }
        add("air_area","Район авиакрыльев",S::F,0,"air","ЛКМ задаёт район; Shift + ЛКМ добавляет гексы, Shift + ПКМ убирает.");
        add("air_base","Перебазировать авиакрылья",S::G,0,"air","Подсвечиваются доступные базы. Нажмите на базу для перебазирования выбранных крыльев.");
        add("air_missions","Миссии авиакрыльев",S::H,0,"air");add("air_targets","Приоритеты целей",S::N,0,"air");
        add("air_risk","Допустимый риск",S::H,2,"air","Откройте выбор осторожного, нормального или агрессивного поведения.");
        add("air_stop","Отключить боевые миссии",S::Backspace,0,"air","Сохраняет базу, район и приоритеты целей.");
        add("air_all","Выбрать все показанные крылья",S::A,1,"air");
        const char* names[]={"CAS","Перехват","Патруль","Превосходство","Удар"};
        for(int i=0;i<5;++i)add("mission"+std::to_string(i),std::string("Миссия: ")+names[i],S(int(S::Num1)+i),2,"air","Если миссия включена у всех подходящих крыльев, отключить; иначе включить у всех подходящих.");
        add("debug","Диагностика",S::F3);add("developer","Выбор страны",S::F4);add("journal","Журнал ИИ",S::F5);
    }
    static int modifiers(const sf::Event::KeyPressed& k) {return int(k.control)+2*int(k.shift)+4*int(k.alt)+8*int(k.system);}
    bool hit(const std::string& id,const sf::Event::KeyPressed& k) const {
        for(const auto& b:bindings)if(b.id==id)return b.scan!=sf::Keyboard::Scancode::Unknown && b.scan==(k.scancode==sf::Keyboard::Scancode::Unknown?sf::Keyboard::delocalize(k.code):k.scancode) && b.mods==modifiers(k);return false;
    }
    bool held(const std::string& id) const {
        int mods=int(sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LControl)||sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RControl))+2*int(sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LShift)||sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RShift))+4*int(sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LAlt)||sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RAlt))+8*int(sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LSystem)||sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RSystem));
        for(const auto& b:bindings)if(b.id==id)return b.scan!=sf::Keyboard::Scancode::Unknown && (b.id=="camera_fast" && (b.scan==sf::Keyboard::Scancode::LShift||b.scan==sf::Keyboard::Scancode::RShift)?sf::Keyboard::isKeyPressed(b.scan):sf::Keyboard::isKeyPressed(b.scan) && ((mods&~2)==(b.mods&~2)) && (!(b.mods&2)||(mods&2)));return false;
    }
    std::string encode() const {std::string s;for(const auto& b:bindings)s+=b.id+":"+std::to_string(int(b.scan))+":"+std::to_string(b.mods)+";";return s;}
    void decode(const std::string& s) {
        std::istringstream input(s);std::string item;
        while(std::getline(input,item,';')) {auto a=item.find(':');auto z=item.rfind(':');if(a==z||a==std::string::npos)continue;
            try{int scan=std::stoi(item.substr(a+1,z-a-1)),mods=std::stoi(item.substr(z+1));
                if(scan< -1||scan>=int(sf::Keyboard::ScancodeCount)||mods<0||mods>15)continue;
                for(auto& b:bindings)if(b.id==item.substr(0,a)){b.scan=sf::Keyboard::Scancode(scan);b.mods=mods;}
            }catch(...){}
        }
    }
    static std::string caption(const ControlBinding& b) {
        if(b.scan==sf::Keyboard::Scancode::Unknown)return "Не назначено";
        auto key=sf::Keyboard::getDescription(b.scan).toUtf8();
        return std::string(b.mods&1?"Ctrl + ":"")+(b.mods&2?"Shift + ":"")+(b.mods&4?"Alt + ":"")+(b.mods&8?"Win + ":"")+std::string(key.begin(),key.end());
    }
};
// A separate draft keeps cancellation independent of all other settings.
struct ControlScreen {
    bool open=false;Controls draft;int capture=-1,scroll=0;std::string message;
    void begin(const Controls& active){draft=active;capture=-1;scroll=0;message.clear();open=true;}
    int rows(sf::Vector2u size)const{return std::max(1,(int(size.y)-260)/34);}
    int event(const sf::Event& e,sf::Vector2u size) {
        if(const auto* c=e.getIf<sf::Event::MouseButtonPressed>();c && c->button==sf::Mouse::Button::Left) {
            int left=int(size.x)/2-350;
            if(c->position.y>=int(size.y)-64 && c->position.y<int(size.y)-22 && c->position.x>=left && c->position.x<left+220) {
                capture=-1;open=false;return 0;
            }
        }
        if(const auto* k=e.getIf<sf::Event::KeyPressed>()) {
            if(k->code==sf::Keyboard::Key::Escape){if(capture>=0)capture=-1;else open=false;return 0;}
            if(capture>=0) {
                using S=sf::Keyboard::Scancode;
                if(k->scancode==S::Delete){draft.bindings[capture].scan=S::Unknown;draft.bindings[capture].mods=0;capture=-1;message.clear();return 0;}
                if(draft.bindings[capture].id=="camera_fast" && (k->scancode==S::LShift||k->scancode==S::RShift)){draft.bindings[capture].scan=k->scancode;draft.bindings[capture].mods=0;capture=-1;return 0;}
                if(k->scancode==S::LControl||k->scancode==S::RControl||k->scancode==S::LShift||k->scancode==S::RShift||k->scancode==S::LAlt||k->scancode==S::RAlt||k->scancode==S::LSystem||k->scancode==S::RSystem||k->scancode==S::Unknown)return 0;
                auto& b=draft.bindings[capture];const int mods=Controls::modifiers(*k);
                for(int i=0;i<int(draft.bindings.size());++i){const auto& other=draft.bindings[i];
                    if(i!=capture && other.scan==k->scancode && other.mods==mods && (b.context==other.context||b.context=="global"||other.context=="global")) {
                        message="Занято: "+other.name+". Выберите другую клавишу.";return 0;
                    }
                }
                b.scan=k->scancode;b.mods=mods;capture=-1;message.clear();
            }
        }
        if(const auto* w=e.getIf<sf::Event::MouseWheelScrolled>();w && capture<0)scroll=std::clamp(scroll-int(w->delta*3),0,std::max(0,int(draft.bindings.size())-rows(size)));
        if(const auto* c=e.getIf<sf::Event::MouseButtonPressed>();c && c->button==sf::Mouse::Button::Left && capture<0) {
            const int left=int(size.x)/2-350;
            if(c->position.y>=int(size.y)-64 && c->position.y<int(size.y)-22) {
                if(c->position.x>=left&&c->position.x<left+220){open=false;return 0;}
                if(c->position.x>=left+480&&c->position.x<left+700)return 1;
                if(c->position.x>=left+240&&c->position.x<left+460){draft=Controls{};message="Восстановлены стандартные сочетания. Нажмите Применить.";return 0;}
            }
            int row=(c->position.y-170)/34;
            if(c->position.y>=170 && row<rows(size) && c->position.x>=left+465&&c->position.x<left+700 && scroll+row<int(draft.bindings.size()))capture=scroll+row;
        }
        return 0;
    }
    template<class Label,class Box,class Button> void draw(sf::RenderWindow& window,const sf::Font&,Label label,Box box,Button button)const {
        const auto size=window.getSize();const float x=float(size.x)/2-350;
        label("Настройки управления",{x,24},28);
        box({x,70},{700,75});label("Параметры управления",{x+12,80},18);

        label("Действие",{x,148},16);label("Клавиша — нажмите для изменения",{x+400,148},15);
        const auto mouse=sf::Vector2f(sf::Mouse::getPosition(window));int hovered=-1;
        for(int row=0;row<rows(size)&&scroll+row<int(draft.bindings.size());++row){int i=scroll+row;const auto& b=draft.bindings[i];float y=170.f+34*row;
            box({x,y},{700,32});
            button({x+465,y},{235,32},capture<0);
            label(b.name,{x+8,y+7},15);label(capture==i?"Нажмите клавиши…":Controls::caption(b),{x+475,y+7},15);
            if(sf::FloatRect({x,y},{460,32}).contains(mouse)&&!b.help.empty())hovered=i;
        }
        label(message.empty()?(capture>=0?"Esc — отменить назначение, Delete — убрать сочетание":"Колесо — прокрутка. Esc — отмена. Мышь: выделение и приказы сохраняются."):message,{x,float(size.y)-94},14);
        button({x,float(size.y)-64},{220,42},true);label("Отмена",{x+12,float(size.y)-53},18);
        button({x+240,float(size.y)-64},{220,42},capture<0);label("По умолчанию",{x+252,float(size.y)-53},18);
        button({x+480,float(size.y)-64},{220,42},capture<0);label("Применить",{x+492,float(size.y)-53},18);
        if(hovered>=0){float y=std::clamp(mouse.y+18,75.f,float(size.y)-160);box({x,y},{700,110});
            std::istringstream words(draft.bindings[hovered].help);std::string word,line;int row=0;
            while(words>>word){if(line.size()+word.size()>88){label(line,{x+12,y+10+24*row++},15);line.clear();}line+=word+" ";}if(!line.empty())label(line,{x+12,y+10+24*row},15);
        }
    }
};
}
