#include "../research_models.hpp"
#include "../production.hpp"
#include "../market_data.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <functional>

int main(int argc,char** argv) try {
    if(argc!=2)throw std::runtime_error("Expected report path");
    std::ofstream out(argv[1]);if(!out)throw std::runtime_error("Cannot write research report");
    const std::set<std::string> baseline{"electronics1","materials1","chemistry1","engines1","chassis1","armor1","gun1","aviation1","bombs1"};
    const auto closure=[&](const std::string& id) {
        std::set<std::string> missing;
        std::function<void(const std::string&)> visit=[&](const auto& next) {
            if(baseline.contains(next) || !missing.insert(next).second)return;
            if(const auto* t=hoi5::researchTechnology(next))for(const auto& parent:t->prerequisites)visit(parent);
        };visit(id);double total=0;for(const auto& next:missing)if(const auto* t=hoi5::researchTechnology(next))total+=t->days*t->dailyCost;
        return total;
    };
    out<<"# Предварительный баланс исследований\n\n";
    out<<"Таблица сформирована из действующего каталога и производственных коэффициентов. Стоимость цепочки считается от стартовых технологий, каждый общий предок учитывается один раз. В ней нет штрафов смены ветки. Сроки номинальные, без ускорения науки; четыре параллельных места ограничивают календарный темп. Это оценка, а не утверждение о завершённом балансе.\n\n";
    const std::array<std::string,3> groups{"Промышленность","Военные технологии","Наука"};out<<std::fixed<<std::setprecision(0);
    for(int group=0;group<3;++group) {
        out<<"## "<<groups[group]<<"\n\n| Технология | Дней | Денег/день | Само исследование | Вся цепочка от старта | Эффект |\n|---|---:|---:|---:|---:|---|\n";
        for(const auto& t:hoi5::researchCatalog())if(int(t.group)==group)
            out<<"| "<<t.name<<(baseline.contains(t.id)?" (есть на старте)":"")<<" | "<<t.days<<" | "<<t.dailyCost<<" | "<<t.days*t.dailyCost<<" | "<<closure(t.id)<<" | "<<hoi5::researchEffectText(t)<<" |\n";
        out<<'\n';
    }
    const auto* steel=hoi5::productionRecipe("steel");const auto* oil=hoi5::productionRecipe("oil_refining");
    const double oreSaved=hoi5::value(steel->inputs,"iron_ore")*steel->rate*.03;
    const double coalSaved=hoi5::value(steel->inputs,"coal")*steel->rate*.03;
    const double steelValue=oreSaved*hoi5::value(hoi5::TRADE_BASE_PRICES,"iron_ore")+coalSaved*hoi5::value(hoi5::TRADE_BASE_PRICES,"coal");
    const double fuel=hoi5::value(oil->outputs,"refined_fuel")*oil->rate*.05,chemicals=hoi5::value(oil->outputs,"chemicals")*oil->rate*.05;
    const double refineryValue=fuel*hoi5::value(hoi5::TRADE_BASE_PRICES,"refined_fuel")+chemicals*hoi5::value(hoi5::TRADE_BASE_PRICES,"chemicals");
    out<<"## Сопоставление с реальными ресурсами\n\nПримеры — при загрузке линии на 100 ПМ, наличии сырья, места на складах и спроса. Базовые цены — ориентир стоимости ресурсов, а не гарантированная выручка.\n\n";
    out<<std::setprecision(2);
    out<<"| Исследование | Изменение за месяц | Оценка стоимости эффекта | Окупаемость самого исследования после завершения |\n|---|---|---:|---:|\n";
    out<<"| Точное производство 1 | Экономия "<<oreSaved<<" руды и "<<coalSaved<<" угля, прежний выпуск стали | "<<steelValue<<" | "<<100000/steelValue<<" мес. |\n";
    out<<"| Нефтепереработка 1 | Дополнительно "<<fuel<<" топлива и "<<chemicals<<" химикатов из прежнего количества нефти | "<<refineryValue<<" | "<<100000/refineryValue<<" мес. |\n";
    out<<"| Организация производства 1 | +5 ПМ при 100 базовых ПМ; мощность нужно распределить. При полном снабжении растут и выпуск, и расход сырья | Зависит от рецептов и спроса | Нельзя считать как бесплатную прибыль +5% |\n";
    out<<"| Агрономия 1 | +5% базового урожая; при эффективной площади ферм 1 и природном коэффициенте 1 это +1500 еды | "<<1500*hoi5::value(hoi5::TRADE_BASE_PRICES,"food")<<" | "<<100000/(1500*hoi5::value(hoi5::TRADE_BASE_PRICES,"food"))<<" мес. |\n\n";
    out<<"## Выводы для настройки\n\n- Экономические бонусы работают через реальные потоки. Но их выгодность зависит от размера страны: на 10 ПМ экономия линии примерно в десять раз меньше, чем в примере. Универсальная фиксированная цена исследований выгоднее крупным экономикам.\n- Агрономия и механизация сейчас дают одинаковое повышение урожая. Они складываются, но мало различаются по смыслу: это кандидат на дальнейшее разделение, а не скрытый уникальный эффект.\n- У науки часто нет прямого множителя: электроника, материалы и химия служат предпосылками. Их смысл — доступ к комплектующим и рецептам.\n- Пример окупаемости НПЗ не включает общие научные предпосылки: полная стоимость находится в колонке цепочки. Неиспользуемые запасы и переполненные склады не дают денежной отдачи.\n- Военные исследования нельзя оценить по одной окупаемости. Нужны затраты на выпуск и перевооружение, доля новых машин, топливо, пробитие и противник. Броня и пробитие имеют пороговый эффект.\n- Концентрация даёт +4/+8% мощности, но +10/+20% урона заводам. Рассредоточение снижает урон на 12,5/25%. Выбор блокируется с начала исследования. Переход стоит 25% номинальной стоимости завершённых уровней и прогресса незавершённых проектов старой ветки; старые бонусы и прогресс удаляются.\n- Четыре потока, зависимости, ежедневные деньги и ограничения комплектующих общие для игрока и ИИ. Боты выбирают предпосылки стратегических целей, создают доступные модели, оплачивают выпуск и постепенно перевооружают дивизии.\n- Для окончательного баланса остаётся сравнить многолетние партии: богатые/бедные страны, мир/война, стоимость потерь и темп обновления армии. Таблица не заменяет эти измерения.\n";
    std::cout<<"Research balance report exported\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
