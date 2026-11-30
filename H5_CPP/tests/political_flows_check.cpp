#include "../production.hpp"
#include "../diplomacy.hpp"
#include "../simulation_clock.hpp"
#include <cmath>
#include <iostream>

int main() {
    // Ordinary unmet preferences must not radicalize a healthy country over decades.
    // Exercise the real daily support, legitimacy and faction feedback together.
    hoi5::Diplomacy politics;
    politics.countries.resize(1);
    std::vector<hoi5::StartingProfile> profiles(1);
    profiles[0].population = 20000000;
    profiles[0].budget = 20000000;
    auto& state = politics.countries[0];
    state.warSupport = .49;
    state.externalAccess = false;
    for (int day = 1; day <= 365*30; ++day) politics.advance(day,profiles);
    if (std::ranges::any_of(state.factionRadicalization,[](double r) { return r > .01; })) return 1;
    // Existing extremism also recedes after hardship ends, even without a program
    // satisfying every faction's individual preference.
    state.factionRadicalization.fill(1.);
    for (int day = 365*30+1; day <= 365*50; ++day) politics.advance(day,profiles);
    if (std::ranges::any_of(state.factionRadicalization,[](double r) { return r > .01; })) return 1;
    // Sustained deprivation still creates a genuine political crisis.
    state.food = state.goods = 0;
    for (int day = 365*50+1; day <= 365*53; ++day) politics.advance(day,profiles);
    if (state.factionRadicalization[1] < .75 || !state.civilWarRisk(1)) return 1;
    hoi5::Diplomacy mild;
    mild.countries.resize(1);
    auto& moderate = mild.countries[0];
    moderate.food = .9; moderate.goods = 1.;
    moderate.foodPrice = moderate.goodsPrice = 3.;
    for (int day=1;day<=365*20;++day) mild.advance(day,profiles);
    if (*std::ranges::max_element(moderate.factionRadicalization) >= .35 ||
        moderate.factionRadicalization[1] <= .1) return 1;
    if (std::ranges::any_of(moderate.factionRadicalization,[](double r) { return r > .35; })) return 1;
    if (moderate.factionRadicalization[1] < .1) return 1; // Discontent still has a political cost.
    hoi5::Production production{};
    production[hoi5::raw].outputs["food"] = 150;
    production[hoi5::upkeep].inputs = {{"food",300},{"consumer_goods",300},{"coal",900}};
    hoi5::Stockpile stocks{{"consumer_goods",2.5}};
    double food = 0, goods = 0;
    const auto ratios = hoi5::runProduction(production,stocks,6,
        [&](auto key,double amount) { stocks[key] += amount; },
        [&](auto key,double used,double needed) {
            if (key == "food") food = used/needed;
            if (key == "consumer_goods") goods = used/needed;
        });
    // An unrelated missing upkeep input must not invent 50% food or erase delivered goods.
    if (ratios[hoi5::upkeep] != 0 || std::abs(food-.5) > 1e-12 || goods != 1 ||
        hoi5::value(stocks,"food") != 0 || hoi5::value(stocks,"consumer_goods") != 0) return 1;
    hoi5::CountryPolitics relief;
    relief.crisisDays = 720; relief.unrest = 1;
    relief.factionPatience.fill(0); relief.factionRadicalization.fill(1);
    for (int day = 0; day < 6; ++day) relief.advanceCrisis(false);
    if (!relief.civilWarRisk(1)) return 1;
    relief.advanceCrisis(false);
    if (relief.civilWarRisk(1)) return 1;
    relief.food = relief.goods = 0;
    relief.advanceCrisis(false);
    if (relief.reliefDays != 0 || !relief.civilWarRisk(1)) return 1;
    hoi5::SimulationClock clock;
    clock.setSpeed(5); clock.setPaused(false);
    int steps = 0;
    clock.update(.5,[&](int) { ++steps; clock.setPaused(true); });
    if (steps != 1 || !clock.paused || clock.elapsedHours != 6) return 1;
    std::cout << "Actual per-resource consumption and immediate modal pause passed\n";
}
