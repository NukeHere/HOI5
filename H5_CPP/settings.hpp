#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <locale>
#include <regex>
#include <random>
#include <sstream>

namespace hoi5 {

struct Settings {
    float soundVolume = 80, musicVolume = 60;
    bool fullscreen = false;
    int resolution = 1;
    bool visualLighting = true, movingSun = false, visualWind = true;
    float sunAngle = .72f;
    // 0: always detailed; 2.55: always overview (maximum game zoom is 2.5).
    float detailZoom = .40f;
    int gpuPreference = 2;
    int frameLimit = 60;
    std::string controlBindings;
    std::string lanNickname, lanAddress;
    int autosaveInterval = 2;
};

struct SettingsFiles {
    std::filesystem::path preferred, portable;

    std::filesystem::path latest() const {
        std::error_code preferredError, portableError;
        const auto preferredTime = std::filesystem::last_write_time(preferred,preferredError);
        const auto portableTime = std::filesystem::last_write_time(portable,portableError);
        if (!portableError && (preferredError || portableTime > preferredTime)) return portable;
        return preferred;
    }
};

inline SettingsFiles settingsFiles(const std::filesystem::path& executableDirectory) {
    const auto portable = executableDirectory / "user_settings.json";
#ifdef _WIN32
    if (const auto* local = _wgetenv(L"LOCALAPPDATA"); local && *local)
        return {std::filesystem::path(local) / "HOI5" / "user_settings.json",portable};
#endif
    return {portable,portable};
}

inline Settings loadSettings(const std::filesystem::path& path,int resolutionCount) {
    Settings result;
    std::ifstream input(path);
    const std::string json{std::istreambuf_iterator<char>(input),{}};
    const auto begin = json.find_first_not_of(" \t\r\n");
    const auto end = json.find_last_not_of(" \t\r\n");
    if (begin == std::string::npos || json[begin] != '{' || json[end] != '}') return result;
    const auto field = [&](const char* key) {
        const std::regex expression(std::string("\"")+key+"\"\\s*:\\s*([^,}\\s]+)\\s*[,}]");
        std::smatch match;
        return std::regex_search(json,match,expression) ? match[1].str() : std::string{};
    };
    const auto number = [&](const char* key,double fallback) {
        const auto value = field(key);
        std::istringstream stream(value);
        stream.imbue(std::locale::classic());
        double parsed;
        return stream >> parsed && stream.eof() && std::isfinite(parsed) ? parsed : fallback;
    };
    const auto quotedField = [&](const char* key) {
        const std::regex expression(std::string("\"")+key+"\"\\s*:\\s*\"((?:[^\\\"\\\\]|\\\\.)*)\"");
        std::smatch match;
        std::string value;
        if (std::regex_search(json,match,expression)) {
            std::istringstream input(match[0].str().substr(match[0].str().find(':')+1));
            input >> std::quoted(value);
        }
        return value;
    };
    result.soundVolume = float(100*std::clamp(number("sound_volume",.8),0.,1.));
    result.musicVolume = float(100*std::clamp(number("music_volume",.6),0.,1.));
    result.fullscreen = field("fullscreen") == "true";
    result.resolution = int(std::clamp(number("resolution_index",1.),0.,double(resolutionCount-1)));
    result.visualLighting = field("visual_lighting") != "false";
    result.movingSun = field("moving_sun") == "true";
    result.visualWind = field("visual_wind") != "false";
    result.sunAngle = float(std::clamp(number("sun_angle",.72),0.,6.283185307));
    result.detailZoom = float(std::clamp(number("detail_zoom",.40),0.,2.55));
    result.gpuPreference = int(std::clamp(number("gpu_preference",2),0.,2.));
    result.frameLimit = int(std::clamp(number("frame_limit",60),30.,240.));
    result.autosaveInterval = int(std::clamp(number("autosave_interval",2),0.,7.));
    result.lanNickname=quotedField("lan_nickname");
    result.lanAddress=quotedField("lan_address");
    auto controls=field("controls");
    if(controls.size()>=2 && controls.front()=='"' && controls.back()=='"')result.controlBindings=controls.substr(1,controls.size()-2);
    return result;
}

template<class Write>
inline bool writeSettingsFile(const std::filesystem::path& path,Write write) {
    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(),error);
        if (error) return false;
    }
    auto temporary = path;
    temporary += "."+std::to_string(std::random_device{}())+".tmp";
    std::ofstream output(temporary,std::ios::trunc);
    output.imbue(std::locale::classic());
    write(output);
    output.close();
    if (output) {
        std::filesystem::rename(temporary,path,error);
        if (!error) return true;
    }
    std::filesystem::remove(temporary,error);
    return false;
}

inline bool saveSettings(const std::filesystem::path& path,const Settings& settings) {
    return writeSettingsFile(path,[&](std::ostream& output) {
    output << "{\n  \"sound_volume\": " << settings.soundVolume/100.
           << ",\n  \"music_volume\": " << settings.musicVolume/100.
           << ",\n  \"fullscreen\": " << std::boolalpha << settings.fullscreen
           << ",\n  \"resolution_index\": " << settings.resolution
           << ",\n  \"visual_lighting\": " << settings.visualLighting
           << ",\n  \"moving_sun\": " << settings.movingSun
           << ",\n  \"visual_wind\": " << settings.visualWind
           << ",\n  \"sun_angle\": " << settings.sunAngle
           << ",\n  \"detail_zoom\": " << settings.detailZoom
           << ",\n  \"gpu_preference\": " << settings.gpuPreference
           << ",\n  \"frame_limit\": " << settings.frameLimit << ",\n  \"controls\": \"" << settings.controlBindings
           << "\",\n  \"lan_nickname\": " << std::quoted(settings.lanNickname)
           << ",\n  \"lan_address\": " << std::quoted(settings.lanAddress)
           << ",\n  \"autosave_interval\": " << settings.autosaveInterval << "\n}\n";
    });
}

inline bool saveSettings(const SettingsFiles& files,const Settings& settings) {
    if (saveSettings(files.preferred,settings)) return true;
    return files.portable != files.preferred && saveSettings(files.portable,settings);
}

}
