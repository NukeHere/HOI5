#pragma once

#include <array>
#include <chrono>
#include <filesystem>
#include <limits>
#include <string_view>

namespace hoi5::save {

inline constexpr std::array<std::string_view,8> autosaveLabels{
    "Выключено","Каждый игровой день","Каждый месяц","Каждые 2 месяца",
    "Каждые 3 месяца","Каждые полгода","Каждый год","Каждые 2 года"
};

inline int nextAutosaveHour(int elapsed,int interval) {
    using namespace std::chrono;
    if(interval<=0 || interval>=int(autosaveLabels.size())) return std::numeric_limits<int>::max();
    if(interval==1) return (elapsed/24+1)*24;
    constexpr std::array monthSteps{1,2,3,6,12,24};
    constexpr sys_days origin=year{2000}/January/1;
    const auto date=year_month_day{origin+days{elapsed/24}};
    const int monthIndex=(int(date.year())-2000)*12+int(unsigned(date.month()))-1;
    const int step=monthSteps[interval-2];
    const int next=(monthIndex/step+1)*step;
    const auto deadline=sys_days{year{2000+next/12}/month{unsigned(next%12+1)}/1};
    return int((deadline-origin).count())*24;
}

inline std::filesystem::path autosavePath(const std::filesystem::path& currentSave) {
    auto stem=currentSave.stem().u8string();
    if(!stem.ends_with(u8".autosave")) stem+=u8".autosave";
    return currentSave.parent_path()/std::filesystem::path(stem+u8".h5save");
}

} // namespace hoi5::save
