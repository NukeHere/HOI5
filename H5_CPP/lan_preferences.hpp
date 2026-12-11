#pragma once

#include "lan_session.hpp"
#include "settings.hpp"
#include "text_field.hpp"

namespace hoi5::lan {

inline std::optional<Resume> readResume(const std::filesystem::path& path) {
    std::ifstream input(path);
    std::string address, host, nick;
    std::uint64_t id{}, token{};
    bool started{};
    if (!(input >> std::quoted(address) >> std::quoted(host) >> std::quoted(nick) >> id >> token >> started) ||
        host.empty() || host.size()>96 || nick.empty() || nick.size()>96 || id<2 || token<2) return {};
    if (const auto endpoint=parseAddress(address)) return Resume{*endpoint,std::move(host),std::move(nick),id,token,started};
    return {};
}

inline bool writeResume(const std::filesystem::path& path,const Resume& resume) {
    return writeSettingsFile(path,[&](std::ostream& out) {
        out << std::quoted(resume.address.text()) << ' ' << std::quoted(resume.host) << ' '
            << std::quoted(resume.nickname) << ' ' << resume.id << ' ' << resume.token << ' ' << resume.started << '\n';
    });
}

inline sf::String unicode(std::string_view text) {
    return sf::String::fromUtf8(text.begin(),text.end());
}

using hoi5::TextField;

} // namespace hoi5::lan
