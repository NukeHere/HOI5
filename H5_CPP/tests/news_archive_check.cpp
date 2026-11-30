#include "../news_panel.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>

int main() {
    auto check=[](bool ok) { if(!ok) throw std::runtime_error("news archive cache"); };
    hoi5::News news;
    for(int i=0;i<100000;++i)
        news.report(i/20,"archive","Headline","Body",hoi5::NewsPriority::regular,i%2);
    hoi5::NewsPanel panel;
    const auto frame=[&] { panel.update(news,0,{1024,768},16); };
    frame();
    check(panel.visibilityRefreshCount()==1);
    const auto begin=std::chrono::steady_clock::now();
    for(int i=0;i<10000;++i) {
        frame();
        check(!news.latestImportant(0,"battle_losses",4994));
        check(!news.latestImportant(0,"aircraft_losses",4994));
    }
    check(panel.visibilityRefreshCount()==1);
    check(panel.openItem(1) && panel.activeItem()->id==1);
    check(!panel.openItem(2)); // Other country's private entry.
    news.updateBody(1,"Updated");
    frame();
    check(panel.activeItem()->body=="Updated" && panel.visibilityRefreshCount()==1);
    const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    const auto scanBegin=std::chrono::steady_clock::now();
    std::size_t scanned=0;
    for(int i=0;i<1000;++i) scanned+=news.visible(0).size();
    const auto scanMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-scanBegin).count();
    check(scanned==50000000);
    news.report(5000,"war","New","",hoi5::NewsPriority::critical,0);
    frame();
    check(panel.visibilityRefreshCount()==2);
    hoi5::Diplomacy diplomacy;diplomacy.countries.resize(2);
    const std::array<std::string_view,2> names{"A","B"};
    panel.setDiplomacy(diplomacy,names,1);frame();
    check(panel.visibilityRefreshCount()==3 && panel.openItem(2) && !panel.openItem(1));
    // Copy, replacement and load invalidate pointers even if nextId is unchanged.
    const auto copy=news;
    news=copy;frame();check(panel.visibilityRefreshCount()==4);
    auto archive=[](auto&...) {};
    news.saveFields(archive);frame();check(panel.visibilityRefreshCount()==5);
    news={};frame();check(panel.visibilityRefreshCount()==6 && !panel.activeItem());
    check(copy.visible(0).size()==50001); // The full archive remains available.
    hoi5::News warnings;
    warnings.report(20,"battle_losses","A","",hoi5::NewsPriority::important,0);
    const auto* loss=warnings.latestImportant(0,"battle_losses",19);
    check(loss && !warnings.latestImportant(1,"battle_losses",19));
    check(!warnings.latestImportant(0,"battle_losses",21));
    check(warnings.latestImportant(0,"battle_losses",19)==loss);
    // Reports may be backdated: no day-order assumptions are allowed.
    warnings.report(1,"battle_losses","Old","",hoi5::NewsPriority::important,0);
    check(warnings.latestImportant(0,"battle_losses",19)==loss);
    warnings.report(22,"battle_losses","B","",hoi5::NewsPriority::important,1);
    check(warnings.latestImportant(1,"battle_losses",19)->title=="B");
    const auto cloned=warnings;
    check(cloned.latestImportant(0,"battle_losses",19)->title=="A");
    warnings.saveFields(archive);
    check(warnings.latestImportant(0,"battle_losses",19)==loss);
    std::cout << "100000 archived entries; 10000 unchanged frames: " << elapsed
              << " ms; old archive scan alone for 1000 frames: " << scanMs
              << " ms; visibility refreshed only on archive/observer changes\n";
}
