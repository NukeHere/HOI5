#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

namespace hoi5 {
enum class ResearchGroup { industry, military, science };
struct ResearchTechnology {
    std::string id, name, branch, description;
    ResearchGroup group{};
    std::vector<std::string> prerequisites;
    double days{}, dailyCost{};
    int tier{};
    std::string exclusiveGroup{};
};
inline const std::vector<ResearchTechnology>& researchCatalog() {
    static const auto catalog=[] {
        std::vector<ResearchTechnology> result;
        const auto branch=[&](std::string id,std::string name,ResearchGroup group,int levels,
                              std::string description) {
            for(int level=1;level<=levels;++level) {
                ResearchTechnology t{id+std::to_string(level),name+" "+std::to_string(level),id,
                    description,group,{},60.+level*40.,5000.*level,level,{}};
                if(id=="concentration" || id=="dispersion")t.exclusiveGroup="industrial_layout";
                if(id=="nuclear"){t.days=180.+120.*level;t.dailyCost=20000.*level;}
                if(level>1)t.prerequisites.push_back(id+std::to_string(level-1));
                result.push_back(std::move(t));
            }
        };
        branch("electronics","Электроника",ResearchGroup::science,3,"Основа автоматизации, наведения и радиолокации.");
        branch("materials","Материалы",ResearchGroup::science,3,"Сплавы и композиты для техники и промышленности.");
        branch("chemistry","Химия",ResearchGroup::science,3,"Удобрения, переработка и боеприпасы.");
        branch("engines","Двигатели",ResearchGroup::science,3,"Открывает новые двигатели боевых машин.");
        branch("organization","Организация производства",ResearchGroup::industry,2,"Увеличивает производственную мощность.");
        branch("layout","Размещение производства",ResearchGroup::industry,1,"Открывает выбор концентрации или рассредоточения промышленности.");
        branch("concentration","Концентрация промышленности",ResearchGroup::industry,2,"Рост производительности крупных промышленных центров ценой уязвимости заводов.");
        branch("dispersion","Рассредоточение промышленности",ResearchGroup::industry,2,"Снижение уязвимости промышленности. Исключает концентрацию производства.");
        branch("automation","Автоматизация",ResearchGroup::industry,2,"Автоматизация производственных линий.");
        branch("precision","Точное производство",ResearchGroup::industry,2,"Сокращает расход материалов.");
        branch("agronomy","Агрономия",ResearchGroup::industry,2,"Повышает базовый урожай.");
        branch("fertilizers","Агрохимия",ResearchGroup::industry,2,"Улучшает использование удобрений.");
        branch("mining","Добыча",ResearchGroup::industry,3,"Повышает эффективность добывающих предприятий.");
        branch("construction","Строительство",ResearchGroup::industry,3,"Улучшает организацию строительных работ.");
        branch("logistics","Логистика",ResearchGroup::industry,3,"Развитие хранения и распределения.");
        branch("chassis","Шасси бронетехники",ResearchGroup::military,3,"Открывает новые поколения шасси.");
        branch("armor","Броня",ResearchGroup::military,3,"Усиленная и композитная броня.");
        branch("roof","Защита крыши",ResearchGroup::military,2,"Защита верхней проекции.");
        branch("reactive","Динамическая защита",ResearchGroup::military,1,"Дополнительный защитный модуль.");
        branch("gun","Орудия боевых машин",ResearchGroup::military,4,"Базовое, улучшенное, противотанковое и улучшенное противотанковое орудие.");
        branch("guidance","Системы наведения",ResearchGroup::military,2,"Открывает управляемое вооружение.");
        branch("atgm","Установки ПТУР",ResearchGroup::military,2,"Дополнительное противотанковое вооружение.");
        branch("topattack","Атака сверху",ResearchGroup::military,1,"Открывает атаку верхней проекции для ПТУР.");
        branch("radar","Радиолокация",ResearchGroup::military,3,"Обнаружение и сопровождение воздушных целей.");
        branch("airdefense","ПВО",ResearchGroup::military,3,"Развитие противовоздушной обороны.");
        branch("refining","Нефтепереработка",ResearchGroup::industry,2,"Больше топлива и химикатов из нефти.");
        branch("metallurgy","Металлургия",ResearchGroup::industry,2,"Снижение расхода сырья для стали.");
        branch("mechanization","Механизация хозяйства",ResearchGroup::industry,2,"Повышение выпуска сельского хозяйства.");
        branch("farming","Точное земледелие",ResearchGroup::industry,1,"Дополнительный урожай и экономия удобрений.");
        branch("forts","Укрепления",ResearchGroup::industry,2,"Улучшение защиты укреплённых позиций.");
        branch("airframe","Материалы планера",ResearchGroup::military,3,"Взлётная масса, дальность и манёвренность самолётов.");
        branch("jetengines","Реактивные двигатели",ResearchGroup::military,3,"Тяга и надёжность авиационной платформы.");
        branch("twinjets","Двухдвигательная компоновка",ResearchGroup::military,1,"Дополнительный двигатель увеличивает тягу, массу и стоимость.");
        branch("airborneew","Бортовая РЭБ",ResearchGroup::military,3,"Снижает риск поражения самолёта.");
        branch("airborneradar","Бортовой радар",ResearchGroup::military,2,"Улучшает обнаружение целей.");
        branch("avionics","Бортовая электроника",ResearchGroup::military,2,"Позволяет применять более сложные системы вооружения.");
        branch("airhardpoints","Узлы подвески",ResearchGroup::military,2,"Увеличивает число ракет на самолёте.");
        branch("airweapons","Интеграция авиационного вооружения",ResearchGroup::military,4,"Ракетное, бомбовое и смешанное вооружение.");
        branch("aviation","Авиация",ResearchGroup::military,3,"Открывает производство новых классов самолётов.");
        branch("helicopters","Ударные вертолёты",ResearchGroup::military,2,"Открывает и удешевляет производство вертолётов.");
        branch("bombs","Авиационные бомбы",ResearchGroup::military,3,"Управляемые, планирующие и специализированные бомбы.");
        branch("ew","Радиоэлектронная борьба",ResearchGroup::military,2,"Снижение вероятности поражения своей авиации.");
        branch("stealth","Снижение заметности",ResearchGroup::military,1,"Дополнительная защита самолётов от перехвата.");
        branch("missiles","Управляемые ракеты",ResearchGroup::military,1,"Открывает управляемые авиационные ракеты.");
        branch("cruise","Крылатые ракеты",ResearchGroup::military,1,"Открывает производство крылатых ракет.");
        branch("ballistic","Баллистические ракеты",ResearchGroup::military,2,"Тактические и стратегические ракеты.");
        branch("strategicair","Стратегические бомбардировщики",ResearchGroup::military,1,"Открывает производство стратегических бомбардировщиков.");
        branch("rocketengines","Ракетные двигатели",ResearchGroup::science,2,"Основа управляемых и баллистических ракет.");
        branch("nuclear","Ядерная программа",ResearchGroup::science,4,"Исследования → экспериментальный реактор → программа → боеприпас.");
        branch("science","Организация исследований",ResearchGroup::science,3,"Каждый уровень ускоряет исследования на 5%.");
        const auto dependency=[&](std::string id,std::string prerequisite) {
            for(auto& t:result)if(t.id==id)t.prerequisites.push_back(prerequisite);
        };
        dependency("automation1","organization2");dependency("automation1","electronics2");
        dependency("layout1","organization2");
        dependency("concentration1","layout1");dependency("dispersion1","layout1");
        dependency("automation2","electronics3");dependency("precision1","materials1");
        dependency("precision2","automation1");dependency("fertilizers1","chemistry1");
        dependency("fertilizers2","chemistry2");dependency("chassis2","engines2");
        dependency("chassis2","materials2");dependency("chassis3","engines3");
        dependency("chassis3","materials3");dependency("armor2","materials2");
        dependency("armor3","materials3");dependency("roof1","materials2");
        dependency("reactive1","chemistry2");dependency("gun2","materials2");
        dependency("gun3","chemistry3");dependency("guidance1","electronics2");
        dependency("guidance2","electronics3");dependency("atgm1","guidance1");
        dependency("topattack1","atgm2");dependency("topattack1","guidance2");
        dependency("radar1","electronics1");dependency("airdefense1","radar1");
        dependency("radar2","electronics2");dependency("radar3","electronics3");
        dependency("roof2","materials3");dependency("gun4","materials3");
        dependency("airdefense2","radar2");dependency("airdefense3","guidance2");
        dependency("refining1","chemistry2");dependency("metallurgy1","materials2");
        dependency("mechanization1","engines1");dependency("mechanization2","engines2");
        dependency("farming1","mechanization2");dependency("farming1","fertilizers2");dependency("farming1","electronics2");
        dependency("forts1","construction2");dependency("forts2","materials3");
        dependency("airframe2","materials2");dependency("airframe3","materials3");
        dependency("jetengines2","engines2");dependency("jetengines3","engines3");
        dependency("twinjets1","jetengines2");
        dependency("airborneew2","ew1");dependency("airborneew3","ew2");
        dependency("airborneradar1","radar1");dependency("airborneradar2","radar2");
        dependency("avionics2","electronics2");
        dependency("airhardpoints1","airframe2");dependency("airhardpoints2","airframe3");
        dependency("airweapons2","missiles1");dependency("airweapons3","bombs2");dependency("airweapons4","avionics2");
        dependency("aviation2","engines2");dependency("aviation3","engines3");
        dependency("helicopters1","engines1");dependency("helicopters2","engines2");
        dependency("bombs1","chemistry1");dependency("bombs2","guidance1");dependency("bombs3","guidance2");
        dependency("ew1","electronics2");dependency("ew2","electronics3");dependency("stealth1","ew2");dependency("stealth1","materials3");
        dependency("missiles1","guidance1");dependency("missiles1","rocketengines1");
        dependency("cruise1","missiles1");dependency("cruise1","engines2");
        dependency("ballistic1","missiles1");dependency("ballistic1","rocketengines2");dependency("ballistic2","guidance2");
        dependency("strategicair1","aviation2");dependency("strategicair1","engines2");
        dependency("rocketengines1","chemistry2");dependency("rocketengines2","materials2");
        dependency("nuclear2","materials2");dependency("nuclear2","chemistry2");
        dependency("nuclear3","electronics2");dependency("nuclear4","chemistry3");
        dependency("science2","electronics2");dependency("science3","electronics3");
        return result;
    }();
    return catalog;
}
inline const ResearchTechnology* researchTechnology(const std::string& id) {
    static const auto index=[] {
        std::unordered_map<std::string_view,const ResearchTechnology*> result;
        for(const auto& technology:researchCatalog())result.emplace(technology.id,&technology);
        return result;
    }();
    const auto found=index.find(id);
    return found==index.end()?nullptr:found->second;
}
struct ResearchSlot { std::string technology; double hours{}; bool fundingPaused{}; };
struct ResearchState {
    std::set<std::string> completed;
    std::array<ResearchSlot,4> slots;
    int industryPolicy=0;
    std::map<std::string,std::string> exclusiveSelections;
    template<class Archive> void saveFields(Archive& a) {
        a(completed,slots);if(a.vehicleFormat)a(industryPolicy);
        if(a.vehicleFormat && a.exclusiveResearchFormat)a(exclusiveSelections);
    }
    int level(const std::string& branch) const {
        for(int tier=4;tier>0;--tier)if(completed.contains(branch+std::to_string(tier)))return tier;
        return 0;
    }
    std::string exclusiveSelection(const std::string& group) const {
        if(const auto found=exclusiveSelections.find(group);found!=exclusiveSelections.end())return found->second;
        for(const auto& t:researchCatalog())if(t.exclusiveGroup==group &&
            (completed.contains(t.id) || std::ranges::any_of(slots,[&](const auto& s){return s.technology==t.id;})))return t.branch;
        return {};
    }
    bool allTechnologiesCompleted() const {
        const auto& catalog=researchCatalog();
        return completed.size()==catalog.size() &&
            std::ranges::all_of(catalog,[&](const auto& technology){return completed.contains(technology.id);});
    }
    void completeTechnologyCatalog() {
        for(const auto& technology:researchCatalog())completed.insert(technology.id);
        slots={};
        exclusiveSelections.clear();
        industryPolicy=0;
    }
    bool exclusiveConflict(const std::string& id) const {
        const auto* t=researchTechnology(id);if(!t || t->exclusiveGroup.empty() || allTechnologiesCompleted())return false;
        const auto choice=exclusiveSelection(t->exclusiveGroup);return !choice.empty() && choice!=t->branch;
    }
    bool prerequisitesMet(const std::string& id) const {
        const auto* t=researchTechnology(id);
        return t && !completed.contains(id) &&
            std::ranges::all_of(t->prerequisites,[&](const auto& p){return completed.contains(p);}) &&
            std::ranges::none_of(slots,[&](const auto& s){return s.technology==id;});
    }
    bool available(const std::string& id) const {return prerequisitesMet(id) && !exclusiveConflict(id);}
    double exclusiveSwitchFee(const std::string& id) const {
        const auto* target=researchTechnology(id);if(!target || !exclusiveConflict(id))return 0.;
        const auto choice=exclusiveSelection(target->exclusiveGroup);double investment=0;
        for(const auto& t:researchCatalog())if(t.exclusiveGroup==target->exclusiveGroup && t.branch==choice) {
            if(completed.contains(t.id))investment+=t.days*t.dailyCost;
            for(const auto& s:slots)if(s.technology==t.id)investment+=std::clamp(s.hours/24.,0.,t.days)*t.dailyCost;
        }
        return std::ceil(investment*.25);
    }
    bool start(int index,const std::string& id,bool replace=false) {
        if(index<0 || index>=int(slots.size()) || !available(id) ||
           (!replace && !slots[index].technology.empty()))return false;
        const auto* t=researchTechnology(id);
        if(!t->exclusiveGroup.empty()) {
            exclusiveSelections[t->exclusiveGroup]=t->branch;
            if(t->branch=="concentration")industryPolicy=1;
            if(t->branch=="dispersion")industryPolicy=2;
        }
        slots[index]={id,0,false};return true;
    }
    bool switchExclusiveBranch(int index,const std::string& id,double& money,bool replace=false) {
        const auto* target=researchTechnology(id);
        if(index<0 || index>=int(slots.size()) || !target || !exclusiveConflict(id) || !prerequisitesMet(id) ||
            (!replace && !slots[index].technology.empty()) || !std::isfinite(money))return false;
        const double fee=exclusiveSwitchFee(id);if(money<fee)return false;
        auto candidate=*this;
        for(const auto& t:researchCatalog())if(t.exclusiveGroup==target->exclusiveGroup && t.branch!=target->branch) {
            candidate.completed.erase(t.id);for(auto& s:candidate.slots)if(s.technology==t.id)s={};
        }
        candidate.exclusiveSelections[target->exclusiveGroup]=target->branch;
        if(!candidate.start(index,id,true))return false;
        money-=fee;*this=std::move(candidate);return true;
    }
    bool cancel(int index) {
        if(index<0 || index>=int(slots.size()))return false;
        slots[index]={};return true;
    }
    double remainingTime(const ResearchTechnology& technology,double progressHours=0.) const {
        return std::max(0.,technology.days*24.-progressHours)/(1.+.05*level("science"));
    }
    double plannedExpense(double hours) const {
        double total=0.;
        for(const auto& slot:slots)if(const auto* technology=researchTechnology(slot.technology))
            total+=technology->dailyCost*std::min(hours,remainingTime(*technology,slot.hours))/24.;
        return total;
    }
    void advance(double hours,double& money) {
        if(!std::isfinite(hours) || hours<=0 || !std::isfinite(money))return;
        for(auto& slot:slots) {
            const auto* t=researchTechnology(slot.technology);if(!t)continue;
            if(money<=0){slot.fundingPaused=true;continue;}
            const double speed=1.+.05*level("science");
            const double step=std::min(hours,remainingTime(*t,slot.hours));
            const double affordable=std::min(step,std::max(0.,money)*24/t->dailyCost);
            money=std::max(0.,money-affordable*t->dailyCost/24);
            slot.hours+=affordable*speed;slot.fundingPaused=affordable+1e-8<step;
            if(slot.hours+1e-8>=t->days*24){completed.insert(t->id);slot={};}
        }
    }
};
inline std::string researchEffectText(const ResearchTechnology& t) {
    const auto percent=[&](int per){return std::to_string(per*t.tier)+"%";};
    if(t.branch=="organization")return "Итог ветки: +"+percent(5)+" к мощности промышленности.";
    if(t.branch=="layout")return "Открывает две взаимоисключающие ветки: концентрацию и рассредоточение. Начало одной блокирует другую.";
    if(t.branch=="concentration")return "Итог ветки: +"+percent(4)+" промышленной мощности, +"+percent(10)+" урона заводам. Исключает рассредоточение.";
    if(t.branch=="dispersion")return t.tier==1?"Заводы получают на 12,5% меньше урона. Исключает концентрацию.":"Заводы получают на 25% меньше урона. Исключает концентрацию.";
    if(t.branch=="automation")return "Итог ветки: +"+percent(8)+" к мощности промышленности.";
    if(t.branch=="precision")return "Итог ветки: −"+percent(3)+" сырья на промышленных линиях и в рецептах моделей.";
    if(t.branch=="agronomy" || t.branch=="mechanization")return "Итог ветки: +"+percent(5)+" базового урожая.";
    if(t.branch=="fertilizers")return "Больше дополнительного урожая от удобрений; расход удобрений −"+percent(5)+".";
    if(t.branch=="farming")return "+5% базового и дополнительного урожая; −5% расхода удобрений.";
    if(t.branch=="mining")return "Итог ветки: +"+percent(6)+" добычи сырья.";
    if(t.branch=="construction")return "Итог ветки: +"+percent(8)+" строительной мощности.";
    if(t.branch=="logistics")return "Вместимость складов +"+percent(8)+"; эффективность снабжения +"+percent(4)+".";
    if(t.branch=="refining")return "Выход топлива и химикатов при переработке нефти +"+percent(5)+".";
    if(t.branch=="metallurgy")return "Расход сырья при производстве стали −"+percent(4)+".";
    if(t.branch=="forts")return "Защитный бонус укреплений +"+percent(10)+".";
    if(t.branch=="science")return "Скорость исследований +"+percent(5)+" при прежних ежедневных расходах.";
    if(t.id=="materials2")return "Открывает производство композитных материалов для брони и динамической защиты.";
    if(t.id=="electronics2")return "Открывает производство продвинутой электроники для двигателей и ПТУР.";
    if(t.id=="electronics3")return "Открывает производство высокоскоростной электроники из продвинутой.";
    if(t.branch=="chassis")return "Разрешает шасси уровня "+std::to_string(t.tier)+" в конструкторе.";
    if(t.branch=="armor")return t.tier==3?"Открывает композитную броню.":t.tier==2?"Открывает усиленную броню.":"Базовая броня боевых машин.";
    if(t.branch=="gun")return t.tier==4?"Открывает улучшенное противотанковое орудие.":t.tier==3?"Открывает противотанковое орудие.":t.tier==2?"Открывает улучшенное орудие.":"Базовое орудие боевых машин.";
    if(t.branch=="roof")return "Открывает защиту крыши уровня "+std::to_string(t.tier)+".";
    if(t.branch=="engines")return "Открывает двигатель уровня "+std::to_string(t.tier)+" и дальнейшие технологии авиации.";
    if(t.branch=="atgm")return "Открывает установку ПТУР уровня "+std::to_string(t.tier)+".";
    if(t.branch=="reactive")return "Открывает модуль динамической защиты.";
    if(t.branch=="topattack")return "Открывает атаку сверху для машин с ПТУР.";
    if(t.branch=="radar")return "Улучшает обнаружение и сопровождение целей ПВО; открывает следующие уровни ПВО.";
    if(t.branch=="airdefense")return "Открывает соответствующие классы ПВО и увеличивает число каналов обстрела.";
    if(t.branch=="ew" || t.branch=="stealth")return "Уменьшает вероятность поражения своей авиации средствами ПВО.";
    if(t.branch=="aviation")return t.tier>=2?"Открывает многоцелевые истребители и истребители-бомбардировщики; III снижает их стоимость материалов.":"Базовая авиация: лёгкие истребители и штурмовики.";
    if(t.branch=="helicopters")return t.tier==1?"Открывает производство ударных вертолётов.":"−4% ресурсов на производство ударных вертолётов.";
    if(t.branch=="bombs")return t.tier==3?"Открывает планирующие и специализированные бомбы.":t.tier==2?"Открывает управляемые бомбы.":"Основа развития авиационных боеприпасов.";
    if(t.branch=="missiles")return "Открывает лёгкую управляемую авиационную ракету.";
    if(t.branch=="cruise")return "Открывает крылатые ракеты.";
    if(t.branch=="ballistic")return t.tier==2?"Открывает тяжёлые стратегические ракеты.":"Открывает малые баллистические ракеты и пусковые установки.";
    if(t.branch=="strategicair")return "Открывает производство стратегических бомбардировщиков.";
    if(t.branch=="nuclear")return t.tier==4?"Открывает производство ядерных боеприпасов; нужны уран, электроника, машины и химикаты.":"Этап долгосрочной ядерной программы. Открывает следующий этап.";
    return "Открывает зависимые технологии; самостоятельного бонуса к готовой технике нет.";
}
}
