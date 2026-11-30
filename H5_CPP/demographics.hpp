#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace hoi5 {
struct Demographics {
    // Civilian residents: male/female children, working-age, elderly.
    std::array<double,6> cohorts{};
    template<class Archive> void saveFields(Archive& archive) { archive(cohorts); }
    static Demographics fromPopulation(double population) {
        Demographics result;
        constexpr std::array shares{.23*.52,.23*.48,.61*.54,.61*.46,.16*.45,.16*.55};
        for(int i=0;i<6;++i) result.cohorts[i]=std::max(0.,population)*shares[i];
        return result;
    }
    double total() const { double sum=0;for(double n:cohorts) sum+=n;return sum; }
    double children() const { return cohorts[0]+cohorts[1]; }
    double working() const { return cohorts[2]+cohorts[3]; }
    double elderly() const { return cohorts[4]+cohorts[5]; }
    double men() const { return cohorts[0]+cohorts[2]+cohorts[4]; }
    double women() const { return cohorts[1]+cohorts[3]+cohorts[5]; }
    double recruitable() const { return cohorts[2]; }
    void reconcile(double population) {
        population=std::max(0.,population);
        const double previous=total();
        if(previous<=0) { *this=fromPopulation(population);return; }
        if(std::abs(previous-population)>.000001)
            for(double& n:cohorts) n*=population/previous;
    }
    double enlist(double requested) {
        const double taken=std::min(cohorts[2],std::max(0.,requested));
        cohorts[2]-=taken;return taken;
    }
    void demobilize(double people) { cohorts[2]+=std::max(0.,people); }
    void advance(double capacity,double months,double welfare) {
        // Game-paced births target 2–3x growth per prosperous decade when housing
        // and resources keep expanding. Age transitions retain distinct cohorts.
        while(months>0) {
            const double step=std::min(1.,months);
            const double population=total();
            const double housing=capacity>0 ? std::clamp((1.20*capacity-population)/(.30*capacity),0.,1.) : 0.;
            const double births=cohorts[3]*.05*std::max(0.,welfare)*housing*step;
            const auto previous=cohorts;
            for(int sex=0;sex<2;++sex) {
                const double mature=previous[sex]*step/216.;
                const double age=previous[2+sex]*step/564.;
                const double hardship=std::max(0.,-welfare)*.001;
                cohorts[sex]=std::max(0.,previous[sex]+births*(sex==0?.52:.48)-mature-previous[sex]*(.0001+hardship)*step);
                cohorts[2+sex]=std::max(0.,previous[2+sex]+mature-age-previous[2+sex]*(.00015+hardship)*step);
                cohorts[4+sex]=std::max(0.,previous[4+sex]+age-previous[4+sex]*(.006+hardship)*step);
            }
            months-=step;
        }
    }
};
}
