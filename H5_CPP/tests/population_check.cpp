#include "../production.hpp"
#include "../population.hpp"
#include "../treasury.hpp"
#include <iostream>
#include <stdexcept>

struct Tile {
    int owner{};
    bool water{};
    hoi5::Terrain natural{};
    double population=2000000.,supply=1.;
    std::array<hoi5::BuildingCoverage,hoi5::buildingCount> buildings{};
};

int main() {
    const auto check=[](bool condition,const char* message) {
        if(!condition) throw std::runtime_error(message);
    };
    std::vector<Tile> tiles(1);
    tiles[0].buildings[hoi5::city].area=1.;
    const std::vector<int> territory{0};
    hoi5::Production production;
    production[hoi5::upkeep].inputs={{"food",100},{"consumer_goods",100}};
    // Nominal output is unavailable, but imports actually fed the population.
    const double initial=tiles[0].population;
    const double multiplier=hoi5::populationGrowthMultiplier(1.,1.,1.);
    const double forecast=hoi5::populationMonthlyForecast(tiles,territory,multiplier);
    const double after=hoi5::runPopulationMonth(tiles,territory,production,{},1.,1.,1.);
    check(after>initial,"delivered imports must support growth");
    check(std::abs(after-initial-forecast)<1e-8,"forecast must match actual deliveries");
    check(!hoi5::populationNeedsHousing(tiles[0]),"20 percent occupied city must not expand");
    std::vector<hoi5::Demographics> cohorts{hoi5::Demographics::fromPopulation(initial)};
    tiles[0].population=initial;
    for(int month=0;month<120;++month)
        hoi5::runPopulationMonth(tiles,territory,production,{},1.,1.,1.,&cohorts);
    const double occupancy=tiles[0].population/hoi5::populationCapacity(tiles[0]);
    const double growth=tiles[0].population/initial;
    check(growth>=2. && growth<=3.,"prosperous decade must grow 2 to 3 times with housing available");
    check(cohorts[0].children()>initial*.23 && cohorts[0].working()>initial*.61,"births and aging must change cohorts");
    tiles[0].population=.86*hoi5::populationCapacity(tiles[0]);
    check(hoi5::populationNeedsHousing(tiles[0]),"crowded city must still expand");
    const double fed=tiles[0].population;
    production[hoi5::raw].outputs={{"food",1000},{"consumer_goods",1000}};
    hoi5::runPopulationMonth(tiles,territory,production,{},1.,0.,0.);
    check(tiles[0].population<fed,"unavailable nominal output must not hide starvation");
    check(hoi5::tilePopulationGrowthDelta(0.,1e6,1.,1.)==0.,"empty land must not create people");
    check(hoi5::tilePopulationGrowthDelta(2e6,1e6,1.,1.)==0.,"overcapacity must not grow");
    // A shortage of housing may redistribute residents, but never delete a
    // cohort or replace its age/sex composition with the default proportions.
    for (bool partialSpace : {false,true}) {
        std::vector<Tile> crowded(3);
        std::vector<hoi5::Demographics> residents(3);
        residents[0].cohorts={10000.,20000.,30000.,40000.,50000.,60000.};
        residents[1].cohorts={60000.,50000.,40000.,30000.,20000.,10000.};
        residents[2].cohorts={1000.,2000.,3000.,4000.,5000.,6000.};
        if (!partialSpace) residents[2].cohorts[4]+=100000.;
        hoi5::Demographics totals;
        for (int tile=0;tile<3;++tile) {
            crowded[tile].population=residents[tile].total();
            for (int cohort=0;cohort<6;++cohort) totals.cohorts[cohort]+=residents[tile].cohorts[cohort];
        }
        const double beforeRecipient=crowded[2].population;
        const double afterTotal=hoi5::enforcePopulation(crowded,{0,1,2},&residents);
        check(std::abs(afterTotal-totals.total())<1e-7,"insufficient housing must conserve total residents");
        for (int cohort=0;cohort<6;++cohort) {
            double actual=0.;for(const auto& resident:residents) actual+=resident.cohorts[cohort];
            check(std::abs(actual-totals.cohorts[cohort])<1e-7,"migration must conserve every age/sex cohort");
        }
        for (int tile=0;tile<3;++tile)
            check(std::abs(crowded[tile].population-residents[tile].total())<1e-7,"tile and cohort totals must stay synchronized");
        if (partialSpace) check(crowded[2].population>beforeRecipient && crowded[0].population>66000.,
            "migration fills available housing and leaves remaining residents at home");
    }
    std::vector<Tile> forecastTiles(1);
    forecastTiles[0].buildings[hoi5::city].area=1.;
    forecastTiles[0].population=1000000.;
    std::vector<hoi5::Demographics> fewerMothers(1),moreMothers(1);
    fewerMothers[0].cohorts[2]=900000.;fewerMothers[0].cohorts[3]=100000.;
    moreMothers[0].cohorts[2]=100000.;moreMothers[0].cohorts[3]=900000.;
    const double fewerBirths=hoi5::populationMonthlyForecast(forecastTiles,territory,multiplier,&fewerMothers);
    const double moreBirths=hoi5::populationMonthlyForecast(forecastTiles,territory,multiplier,&moreMothers);
    check(std::abs(moreBirths-fewerBirths-800000.*.05*multiplier)<1e-7,
        "forecast births must use actual working-age women rather than fixed population shares");
    const double actualMothers=hoi5::runPopulationMonth(forecastTiles,territory,production,{},1.,1.,1.,&moreMothers);
    check(std::abs(actualMothers-1000000.-moreBirths)<1e-7,"cohort-aware birth forecast must match actual monthly change");
    auto people=hoi5::Demographics::fromPopulation(20000000.);
    const auto before=people;
    check(people.enlist(100000.)==100000.,"working-age men can enlist");
    check(std::abs(before.total()-people.total()-100000.)<1e-6,"enlistment removes civilians exactly once");
    check(people.children()==before.children() && people.elderly()==before.elderly() && people.cohorts[3]==before.cohorts[3],"draft must preserve children elderly and civilian women");
    people.demobilize(90000.);
    check(std::abs(before.total()-people.total()-10000.)<1e-6,"only demobilized survivors return");
    hoi5::Demographics children;children.cohorts[0]=100000.;children.advance(1e6,1.,1.);
    check(children.cohorts[2]>0 && children.cohorts[0]<100000.,"boys age into actual working-age men");
    check(children.enlist(1e9)<=100000./216.+1e-6,"children cannot be conscripted");
    auto elderly=hoi5::Demographics{};elderly.cohorts[4]=100000.;elderly.advance(1e6,1.,1.);
    check(elderly.total()<100000. && elderly.recruitable()==0.,"elderly mortality and draft exclusion");
    std::vector<Tile> economicTiles(1);
    std::vector<hoi5::Demographics> taxpayers{hoi5::Demographics::fromPopulation(economicTiles[0].population)};
    const auto legacy=hoi5::monthlyTreasury(economicTiles,0,economicTiles[0].population);
    const auto initialTaxes=hoi5::monthlyTreasury(economicTiles,0,economicTiles[0].population,&territory,&taxpayers);
    check(std::abs(legacy.population-initialTaxes.population)<1e-8 &&
        std::abs(legacy.pensions-initialTaxes.pensions)<1e-8 &&
        std::abs(legacy.children-initialTaxes.children)<1e-8,"initial cohorts preserve treasury baseline");
    taxpayers[0].enlist(100000.);
    economicTiles[0].population=taxpayers[0].total();
    const auto draftedTaxes=hoi5::monthlyTreasury(economicTiles,0,economicTiles[0].population,&territory,&taxpayers);
    const double lostIncome=100000./.61/1e6*hoi5::populationIncomeRateForTile(economicTiles[0]);
    check(std::abs(initialTaxes.population-draftedTaxes.population-lostIncome)<1e-8,
        "drafted workers stop paying civilian income tax");
    check(initialTaxes.children==draftedTaxes.children && initialTaxes.pensions==draftedTaxes.pensions,
        "drafting workers must not remove children or pension expenses");
    taxpayers[0].cohorts[2]-=50000.;taxpayers[0].cohorts[4]+=50000.;
    const auto olderTaxes=hoi5::monthlyTreasury(economicTiles,0,economicTiles[0].population,nullptr,&taxpayers);
    check(std::abs(olderTaxes.pensions-draftedTaxes.pensions-.05*230000.)<1e-8 &&
        olderTaxes.population<draftedTaxes.population && olderTaxes.children==draftedTaxes.children,
        "aging workers increases actual pensions and reduces taxable workforce");
    std::cout<<"Population: 10-year growth "<<growth<<"x, occupancy "<<occupancy<<", cohorts and recruitment checks passed\n";
}
