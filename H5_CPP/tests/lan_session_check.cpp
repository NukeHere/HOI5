#include "../lan_preferences.hpp"
#include "../autosave.hpp"

#include <iostream>
#include <thread>

namespace {
using namespace hoi5::lan;

template<class Condition> void waitFor(Session& host, Session& client, Condition condition) {
    const auto deadline = Clock::now()+5s;
    do {
        host.pump();
        client.pump();
        if (condition()) return;
        std::this_thread::sleep_for(2ms);
    } while (Clock::now()<deadline);
    throw std::runtime_error("LAN condition timed out");
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main(int argc,char** argv) try {
    const auto files=argc>1 ? std::filesystem::path(argv[1]) : std::filesystem::current_path()/"lan-session-test";
    hoi5::Settings settings;
    settings.lanNickname="Гойда \"Клиент\"";
    settings.lanAddress="127.0.0.1:46382";
    settings.autosaveInterval=5;
    require(hoi5::saveSettings(files/"settings.json",settings),"Could not write LAN settings");
    const auto saved=hoi5::loadSettings(files/"settings.json",5);
    require(saved.lanNickname==settings.lanNickname && saved.lanAddress==settings.lanAddress &&
        saved.autosaveInterval==5,"Settings did not survive restart");
    using hoi5::save::nextAutosaveHour;
    require(nextAutosaveHour(0,1)==24 && nextAutosaveHour(24,1)==48 &&
        nextAutosaveHour(0,2)==31*24 && nextAutosaveHour(31*24,2)==60*24 &&
        nextAutosaveHour(31*24,3)==60*24 && nextAutosaveHour(0,5)==182*24 &&
        nextAutosaveHour(0,6)==366*24,"Autosave calendar boundaries");
    require(hoi5::save::autosavePath(files/"Campaign.h5save")==files/"Campaign.autosave.h5save" &&
        hoi5::save::autosavePath(files/"Campaign.autosave.h5save")==files/"Campaign.autosave.h5save",
        "Autosave path grows after loading an autosave");
    TextField field;
    field.address=true;
    field.insert(hoi5::lan::unicode("127.0.0.1:46382"));
    field.move(0,true);
    field.insert(hoi5::lan::unicode("192.168.1.1:46382\n"));
    require(field.value==sf::String("192.168.1.1:46382"),"IP selection did not replace field contents");
    require(parseAddress("127.0.0.1:46382").has_value(),"IPv4/port parsing");
    require(!parseAddress("127.0.0.1:65536") && !parseAddress("localhost"),"Invalid endpoint accepted");
    sf::UdpSocket probe;
    require(probe.bind(sf::Socket::AnyPort)==sf::Socket::Status::Done,"No UDP port for LAN test");
    const auto port=probe.getLocalPort();
    probe.unbind();
    Session host("lan-test",port), client("lan-test",port);
    Lobby lobby;
    for (int i=0;i<lobby.count;++i) lobby.slots[i]=i;
    lobby.names[4][0]="Пятая страна";
    require(host.host("Хост",lobby,sf::Socket::AnyPort),"Could not host game");
    client.search();
    waitFor(host,client,[&]{return !client.advertisements.empty();});
    require(client.advertisements.front().host=="Хост","Incorrect discovery host");
    const Address endpoint{sf::IpAddress::LocalHost,host.address()->port};
    client.join(endpoint,"Абракадабра");
    waitFor(host,client,[&]{return client.connected()&&client.country()==1;});
    require(client.lobby.players[1]=="Абракадабра","Joining did not replace a bot");
    require(host.assign(1,9),"Could not assign country 10");
    waitFor(host,client,[&]{return client.country()==9;});
    require(!client.assign(9,4),"Client edited lobby assignment");
    auto loaded = host.lobby;
    loaded.loaded = true;
    loaded.capitals.fill(-1);
    loaded.capitals[0]=0;
    loaded.capitals[9]=101;
    require(host.setLobby(loaded),"Could not load lobby with two active countries");
    waitFor(host,client,[&]{return client.lobby.loaded;});
    require(client.country()==9 && client.lobby.capitals[9]==101,"Loaded country changed identity");
    auto expanded=host.lobby;
    expanded.capitals[4]=64;
    require(host.setLobby(expanded),"Could not expose a third country");
    Session guest("lan-test",port);
    guest.join(endpoint,"Игрок Б");
    waitFor(host,guest,[&]{return guest.connected() && guest.country()==4;});
    host.replaceWithBot(4);
    waitFor(host,guest,[&]{return guest.canReconnect();});
    require(host.lobby.players[4].empty(),"Bot replacement kept a human reservation");
    guest.join(endpoint,"Игрок Б");
    waitFor(host,guest,[&]{return guest.connected()&&guest.country()==4;});
    guest.close();
    waitFor(host,guest,[&]{return host.lobby.players[4].empty();});
    require(client.country()==9,"Unrelated departure reset an assigned country");
    loaded.started = true;
    require(host.setLobby(loaded),"Could not start game");
    std::vector<std::string> groups{std::string(200000,'a'), std::string(75000,'b')};
    host.publish(groups);
    std::shared_ptr<const Snapshot> snapshot;
    waitFor(host,client,[&]{return (snapshot=client.takeSnapshot())!=nullptr;});
    require(snapshot->groups==groups && snapshot->revision==1,"Initial state differs");
    groups[0][65000]='x';
    groups[1].resize(12345);
    host.publish(groups);
    require(client.send({Order::moveDivisions,202,1,{5,7}}),"Could not queue command");
    waitFor(host,client,[&]{return !host.commands.empty();});
    require(host.commands.front().country==9 && host.commands.front().command.units==std::vector{5,7},
        "Command lost country ownership");
    waitFor(host,client,[&]{return (snapshot=client.takeSnapshot())!=nullptr;});
    require(snapshot->groups==groups && snapshot->revision==2,"Delta state differs");
    client.requestRepair(1);
    waitFor(host,client,[&]{return (snapshot=client.takeSnapshot())!=nullptr;});
    require(snapshot->groups==groups,"Targeted repair differs");
    require(!host.assign(9,0),"Country changed after game start");
    client.reconnect();
    waitFor(host,client,[&]{return client.connected() && (snapshot=client.takeSnapshot())!=nullptr;});
    require(client.country()==9 && snapshot->groups==groups,"Reconnect lost saved country or current state");
    require(client.resume && client.resume->started && writeResume(files/"resume.txt",*client.resume),"Could not persist session seat");
    const auto token=readResume(files/"resume.txt");
    require(token==client.resume,"Saved session seat differs");
    client.close();
    Session restarted("lan-test",port);
    restarted.search();
    waitFor(host,restarted,[&]{return !restarted.advertisements.empty() && restarted.advertisements.front().started;});
    require(restarted.advertisements.size()==1 && restarted.advertisements.front().id==token->id,"Running match missing or duplicated");
    restarted.join(restarted.advertisements.front().address,token->nickname,&*token);
    waitFor(host,restarted,[&]{return restarted.country()==9 && (snapshot=restarted.takeSnapshot())!=nullptr;});
    require(snapshot->groups==groups && restarted.resume->token==token->token,"Restart did not recover country 10");

    Session wrongBuild("incompatible");
    wrongBuild.join(endpoint,"Иной");
    waitFor(host,wrongBuild,[&]{return wrongBuild.canReconnect();});
    require(wrongBuild.status=="Версии игры различаются","Build mismatch was not reported");
    host.close();
    waitFor(host,restarted,[&]{return restarted.canReconnect();});
    require(restarted.notification()=="Связь с хостом потеряна","Host disconnect was not reported");
    std::cout << "LAN discovery, ownership, snapshot delta and repair passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
