#pragma once

#include "lan_session.hpp"
#include "settings.hpp"
#include <SFML/Window/Clipboard.hpp>
#include <SFML/Window/Event.hpp>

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

struct TextField {
    sf::String value;
    std::size_t caret{}, anchor{};
    bool address{};

    void set(sf::String text) {
        value=std::move(text);
        caret=anchor=value.getSize();
    }
    std::size_t first() const { return std::min(caret,anchor); }
    std::size_t last() const { return std::max(caret,anchor); }
    void move(std::size_t position,bool select) {
        caret=std::min(position,value.getSize());
        if(!select) anchor=caret;
    }
    void eraseSelection() {
        const auto start=first();
        value.erase(start,last()-start);
        move(start,false);
    }
    void insert(const sf::String& text) {
        sf::String filtered;
        const auto room=24-(value.getSize()-(last()-first()));
        for (const auto ch:text) {
            if(filtered.getSize()>=room) break;
            if(address ? ((ch>=U'0' && ch<=U'9') || ch==U'.' || ch==U':') :
                (ch>=32 && !(ch>=127 && ch<160) && !(ch>=0xd800 && ch<=0xdfff)))
                filtered+=ch;
        }
        if(filtered.isEmpty()) return;
        eraseSelection();
        value.insert(caret,filtered);
        move(caret+filtered.getSize(),false);
    }
    bool key(const sf::Event::KeyPressed& key) {
        using Key=sf::Keyboard::Key;
        if (key.control) {
            if(key.code==Key::A) {anchor=0;caret=value.getSize();return true;}
            if(key.code==Key::C || key.code==Key::X) {
                sf::Clipboard::setString(first()==last() ? value : value.substring(first(),last()-first()));
                if(key.code==Key::X && first()!=last()) eraseSelection();
                return true;
            }
            if(key.code==Key::V) {insert(sf::Clipboard::getString());return true;}
        }
        switch(key.code) {
        case Key::Home: move(0,key.shift);return true;
        case Key::End: move(value.getSize(),key.shift);return true;
        case Key::Left: move(!key.shift && first()!=last()?first():caret-(caret>0),key.shift);return true;
        case Key::Right: move(!key.shift && first()!=last()?last():caret+1,key.shift);return true;
        case Key::Backspace:
            if(first()==last() && caret) anchor=caret-1;
            eraseSelection();return true;
        case Key::Delete:
            if(first()==last() && caret<value.getSize()) anchor=caret+1;
            eraseSelection();return true;
        default: return false;
        }
    }
};

} // namespace hoi5::lan
