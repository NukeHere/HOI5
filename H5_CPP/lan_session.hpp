#pragma once

#include <SFML/Network.hpp>
#include <SFML/System/Time.hpp>
#include <lz4.h>
#include <lz4hc.h>
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <chrono>
#include <deque>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hoi5::lan {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
inline constexpr unsigned short discoveryPort = 46381;
inline constexpr unsigned short gamePort = 46382;
inline constexpr std::uint32_t protocol = 0x48354c03;
inline constexpr int maxCountries = 30;
inline constexpr std::size_t chunkSize = 32768, maxGroups = 32;
inline constexpr std::size_t maxWorldSize = 128 * 1024 * 1024;
using Names = std::array<std::array<std::string, 3>, maxCountries>;

struct Address {
    sf::IpAddress ip;
    unsigned short port;
    std::string text() const { return ip.toString() + ":" + std::to_string(port); }
    friend bool operator==(const Address&, const Address&) = default;
};

inline std::optional<Address> parseAddress(std::string_view input) {
    auto separator = input.find(':');
    auto ip = input.substr(0, separator);
    if (std::ranges::count(ip, '.') != 3 ||
        !std::ranges::all_of(ip, [](char c) { return c == '.' || (c >= '0' && c <= '9'); }))
        return std::nullopt;
    const auto address = sf::IpAddress::resolve(std::string(ip));
    if (!address || *address == sf::IpAddress::Any || *address == sf::IpAddress::Broadcast) return std::nullopt;
    unsigned port = gamePort;
    if (separator != std::string_view::npos) {
        auto value = input.substr(separator + 1);
        const auto result = std::from_chars(value.data(), value.data() + value.size(), port);
        if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || !port || port > 65535)
            return std::nullopt;
    }
    return Address{*address, static_cast<unsigned short>(port)};
}

struct Lobby {
    unsigned seed{};
    int size{50}, count{12}, difficulty{1};
    bool loaded{}, started{};
    std::string saveName;
    std::array<int, maxCountries> slots{}, levels{}, teams{}, capitals{};
    Names names{};
    std::array<std::string, maxCountries> players{};
    std::array<bool, maxCountries> connected{}, disabledBots{};
    friend bool operator==(const Lobby&, const Lobby&) = default;

    void write(sf::Packet& packet) const {
        packet << seed << size << count << difficulty << loaded << started << saveName;
        for (int i = 0; i < count; ++i) {
            packet << slots[i] << levels[i] << teams[i] << capitals[i] << players[i] << connected[i] << disabledBots[i];
            for (const auto& name : names[i]) packet << name;
        }
    }
    bool read(sf::Packet& packet) {
        if (!(packet >> seed >> size >> count >> difficulty >> loaded >> started >> saveName) || saveName.size()>240 ||
            size < 1 || size > 150 || count < 1 || count > maxCountries || difficulty < 0 || difficulty > 3)
            return false;
        std::array<bool, maxCountries> occupied{};
        for (int i = 0; i < count; ++i) {
            if (!(packet >> slots[i] >> levels[i] >> teams[i] >> capitals[i] >> players[i] >> connected[i] >> disabledBots[i]) ||
                slots[i] < 0 || slots[i] >= maxCountries || std::exchange(occupied[slots[i]], true) ||
                levels[i] < -1 || levels[i] > 3 || teams[i] < 0 || teams[i] > maxCountries ||
                capitals[i] < -1 || capitals[i] >= size * size || players[i].size() > 96)
                return false;
            for (auto& name : names[i]) if (!(packet >> name) || name.size() > 192) return false;
        }
        return packet.endOfPacket();
    }
};

enum class Order : std::uint8_t {
    moveDivisions, cancelDivisions, recruit, cancelRecruit, startResearch, cancelResearch, switchResearch,
    build, cancelBuild, buildPriority, production, trade, tax, support, foreignAction, answerOffer, answerProtest,
    createArmy, addToArmy, detachFromArmy, toggleFront, clearFront, setFront, setOffensive, capitulate,
    createWing, transferAircraft, setWingRisk, setWingMission, targetWing, rebaseWing, moveDefense,
    deployLauncher, cancelStrike, launchStrike,
    count
};
struct Command {
    Order order{};
    int target{}, value{};
    std::vector<int> units;
    std::string text;
    double amount{};
};
struct ReceivedCommand { int country; Command command; };

inline std::uint64_t checksum(std::string_view bytes) {
    std::uint64_t result = 14695981039346656037ull;
    for (unsigned char byte : bytes) { result ^= byte; result *= 1099511628211ull; }
    return result;
}

struct Snapshot {
    std::uint64_t revision{};
    std::vector<std::string> groups;
};

struct PublishedSnapshot {
    struct Block {
        std::uint64_t hash;
        std::string compressed;
    };
    Snapshot data;
    std::vector<std::uint64_t> hashes;
    std::vector<std::vector<Block>> chunks;

    explicit PublishedSnapshot(Snapshot snapshot,const PublishedSnapshot* previous=nullptr) : data(std::move(snapshot)) {
        for (std::size_t index=0;index<data.groups.size();++index) {
            const auto& group=data.groups[index];
            hashes.push_back(checksum(group));
            auto& parts = chunks.emplace_back();
            for (std::size_t at = 0; at < group.size(); at += chunkSize) {
                const auto raw = std::string_view(group).substr(at,chunkSize);
                const auto hash=checksum(raw);
                const auto part=at/chunkSize;
                if (previous && index<previous->chunks.size() && part<previous->chunks[index].size() &&
                    previous->chunks[index][part].hash==hash) {
                    parts.push_back(previous->chunks[index][part]);
                    continue;
                }
                std::string packed(raw.size()-1,'\0');
                const int size=LZ4_compress_HC(raw.data(),packed.data(),int(raw.size()),int(packed.size()),4);
                packed.resize(size > 0 ? std::size_t(size) : 0);
                parts.push_back({hash,std::move(packed)});
            }
        }
    }
};

enum class Message : std::uint8_t {
    hello, welcome, denied, ping, lobby, command, manifest, chunk, commit, repair, notice, leave, removed
};

// Each frame has a bounded length. A slow or incomplete TCP frame cannot hold
// the UI thread, block other players, or reserve an arbitrary receive buffer.
class Connection {
    static constexpr std::size_t maxFrame = chunkSize + 4096;
    static constexpr std::size_t maxQueued = 256 * 1024;
    struct Frame { std::string bytes; std::size_t sent{}; };
    std::deque<Frame> outgoing;
    std::size_t queued{};
    std::array<char, 4> header{};
    std::size_t headerBytes{}, bodyBytes{};
    std::string body;

public:
    sf::TcpSocket socket;
    Clock::time_point lastMessage = Clock::now();
    bool idle() const { return outgoing.empty(); }

    bool send(Message type, const sf::Packet& data = {}) {
        const auto length = data.getDataSize() + 1;
        if (length > maxFrame || queued + length + 4 > maxQueued) return false;
        auto& frame = outgoing.emplace_back().bytes;
        for (int shift = 24; shift >= 0; shift -= 8) frame.push_back(char((length >> shift) & 255));
        frame.push_back(char(type));
        if (const auto size = data.getDataSize()) frame.append(static_cast<const char*>(data.getData()), size);
        queued += frame.size();
        return true;
    }

    template<class Receive> bool pump(Receive receive) {
        std::size_t budget = 128 * 1024;
        while (budget && !outgoing.empty()) {
            auto& frame = outgoing.front();
            std::size_t count{};
            const auto result = socket.send(frame.bytes.data() + frame.sent,
                std::min(budget, frame.bytes.size() - frame.sent), count);
            frame.sent += count;
            budget -= count;
            if (frame.sent == frame.bytes.size()) {
                queued -= frame.bytes.size();
                outgoing.pop_front();
            }
            if (result == sf::Socket::Status::NotReady || result == sf::Socket::Status::Partial) break;
            if (result != sf::Socket::Status::Done) return false;
        }
        budget = 128 * 1024;
        for (int frames = 0; frames < 64 && budget; ) {
            const bool readingHeader = headerBytes != header.size();
            char* destination = readingHeader ? header.data() + headerBytes : body.data() + bodyBytes;
            const auto remaining = readingHeader ? header.size() - headerBytes : body.size() - bodyBytes;
            std::size_t count{};
            const auto result = socket.receive(destination, std::min(budget, remaining), count);
            if (result == sf::Socket::Status::NotReady) break;
            if (result != sf::Socket::Status::Done || !count) return false;
            budget -= count;
            if (readingHeader) {
                headerBytes += count;
                if (headerBytes == header.size()) {
                    std::size_t length{};
                    for (unsigned char c : header) length = (length << 8) | c;
                    if (!length || length > maxFrame) return false;
                    body.resize(length);
                }
            } else {
                bodyBytes += count;
                if (bodyBytes != body.size()) continue;
                sf::Packet packet;
                packet.append(body.data() + 1, body.size() - 1);
                if (!receive(static_cast<Message>(body.front()), packet)) return false;
                lastMessage = Clock::now();
                headerBytes = bodyBytes = 0;
                ++frames;
            }
        }
        return Clock::now() - lastMessage < 12s;
    }
};

struct Advertisement {
    Address address;
    std::string host;
    int players{}, capacity{};
    Clock::time_point seen;
    std::uint64_t id{};
    bool started{};
};

struct Resume {
    Address address;
    std::string host, nickname;
    std::uint64_t id{}, token{};
    bool started{};
    friend bool operator==(const Resume&, const Resume&) = default;
};

class Session {
    struct Seat {
        std::uint64_t token{};
        std::string name;
        int country{-1};
        bool online{};
    };
    struct Peer {
        Connection connection;
        std::uint64_t token{};
        bool closing{}, left{}, replaced{};
        std::uint32_t repairGroups{}, transferringRepairs{};
        std::shared_ptr<const PublishedSnapshot> base, sending;
        std::size_t group{}, chunk{};
    };

    std::string version, hostName, nick;
    unsigned short lanDiscoveryPort{};
    bool hosting{}, searching{}, welcomed{}, dirty{};
    int localCountry{-1};
    std::uint64_t token{}, revision{}, lobbyId{};
    Clock::time_point noticeUntil{};
    std::vector<Seat> seats;
    sf::TcpListener listener;
    sf::UdpSocket discovery;
    std::vector<std::unique_ptr<Peer>> peers;
    std::unique_ptr<Connection> client;
    std::future<std::unique_ptr<Connection>> connecting;
    std::optional<Address> server;
    Clock::time_point nextDiscovery{}, nextPing{};
    std::shared_ptr<const PublishedSnapshot> latest;
    std::future<std::shared_ptr<const PublishedSnapshot>> staging;
    std::shared_ptr<const Snapshot> received;
    Snapshot incoming;
    std::vector<std::uint64_t> expectedHashes;
    bool snapshotReady{};

    static std::uint64_t newId() {
        std::random_device random;
        std::uint64_t result{};
        do { result = (std::uint64_t(random()) << 32) | random(); } while(result<2);
        return result;
    }

    Seat* seat(std::uint64_t id) {
        const auto found = std::ranges::find(seats, id, &Seat::token);
        return found == seats.end() ? nullptr : &*found;
    }
    int vacantCountry() const {
        for (int country = 0; country < lobby.count; ++country)
            if ((!lobby.loaded || lobby.capitals[country] >= 0) &&
                std::ranges::none_of(seats, [country](const Seat& row) { return row.country == country; }))
                return country;
        return -1;
    }
    void announce(std::string message) {
        showStatus(std::move(message));
        sf::Packet data;
        data << status;
        for (auto& peer : peers) if (peer && peer->token && !peer->replaced)
            peer->connection.send(Message::notice, data);
    }
    void fillPlayers(Lobby& state) const {
        state.players = {};
        state.connected = {};
        for (const auto& row : seats) if (row.country >= 0 && row.country < state.count) {
            state.players[row.country] = row.name;
            state.connected[row.country] = row.online;
        }
    }
    void reject(Peer& peer, std::string message,Message type=Message::denied) {
        sf::Packet data;
        data << message;
        peer.connection.send(type, data);
        peer.closing = true;
    }
    bool hostMessage(Peer& peer, Message message, sf::Packet& data) {
        // A heartbeat can arrive with the rejected handshake. Let pump()
        // flush the denial before it removes this connection.
        if (peer.closing) return true;
        if (!peer.token) {
            if (message != Message::hello) return false;
            std::uint32_t wire{};
            std::uint64_t credential{}, expectedLobby{};
            std::string build, name;
            if (!(data >> wire >> build >> credential >> expectedLobby >> name) || !data.endOfPacket()) return false;
            if (wire != protocol || build != version) { reject(peer, "Версии игры различаются"); return true; }
            if (name.empty() || name.size() > 96 ||
                std::ranges::any_of(name, [](unsigned char ch) { return ch < 32 || ch == 127; }))
                return false;
            const bool returning = credential != 0;
            auto* row = returning ? seat(credential) : nullptr;
            if (credential && (expectedLobby != lobbyId || !row || row->name != name)) {
                reject(peer, "Место для переподключения недоступно",Message::removed);
                return true;
            }
            if (!row) {
                const int country = vacantCountry();
                if (lobby.started || country < 0) { reject(peer, "В лобби нет доступной страны"); return true; }
                if (std::ranges::any_of(seats, [&](const Seat& other) { return other.name == name; })) {
                    reject(peer, "Этот ник уже используется");
                    return true;
                }
                do { credential = newId(); } while (seat(credential));
                row = &seats.emplace_back(Seat{credential, name, country, false});
            } else {
                for (auto& old : peers) if (old && old->token == credential) old->replaced = true;
            }
            peer.token = row->token;
            row->online = true;
            sf::Packet reply;
            reply << row->token << lobbyId << hostName << lobby.started;
            peer.connection.send(Message::welcome, reply);
            fillPlayers(lobby);
            dirty = true;
            announce(name + (returning ? " переподключился" : " подключился"));
            return true;
        }
        if (message == Message::ping) return data.endOfPacket();
        if (message == Message::leave && !lobby.started && data.endOfPacket()) {
            peer.left = true;
            return false;
        }
        if (message == Message::repair) {
            std::uint32_t groups{};
            if (!(data >> groups) || !groups || !data.endOfPacket()) return false;
            peer.repairGroups |= groups;
            return true;
        }
        if (message != Message::command || !lobby.started) return false;
        Command command;
        std::uint8_t type{};
        std::uint16_t size{};
        if (!(data >> type >> command.target >> command.value >> command.text >> command.amount >> size) ||
            type >= std::uint8_t(Order::count) || size > 256 || command.text.size() > 96) return false;
        command.order = static_cast<Order>(type);
        command.units.resize(size);
        for (auto& unit : command.units) if (!(data >> unit)) return false;
        if (!data.endOfPacket()) return false;
        const auto* row = seat(peer.token);
        if (row && row->country >= 0 && commands.size() < 512)
            commands.push_back({row->country, std::move(command)});
        return true;
    }
    bool clientMessage(Message message, sf::Packet& data) {
        if (message == Message::denied || message==Message::removed) {
            std::string reason;
            if (!(data >> reason) || !data.endOfPacket()) reason = "Подключение отклонено";
            welcomed=false;
            if (message==Message::removed) {
                removedFromLobby=true;
                resume.reset();
                token=lobbyId=0;
            }
            showStatus(std::move(reason));
            return false;
        }
        if (message == Message::welcome && !welcomed) {
            std::uint64_t newToken{}, id{};
            bool started{};
            std::string host;
            welcomed = bool(data >> newToken >> id >> host >> started) && newToken >= 2 && id >= 2 &&
                (!token || (token==newToken && id==lobbyId)) && host.size()<=96 && data.endOfPacket();
            if (welcomed) {
                token=newToken;lobbyId=id;hostName=std::move(host);
                resume = Resume{*server,hostName,nick,lobbyId,token,started};
                showStatus("Подключено");
            }
            return welcomed;
        }
        if (message == Message::ping) return data.endOfPacket();
        if (!welcomed) return false;
        if (message == Message::notice) {
            std::string message;
            if (!(data >> message) || !data.endOfPacket()) return false;
            showStatus(std::move(message));
            return true;
        }
        if (message == Message::lobby) {
            Lobby updated;
            if (!(data >> localCountry) || localCountry < -1 || !updated.read(data) || localCountry >= updated.count)
                return false;
            lobby = std::move(updated);
            if(resume) resume->started=lobby.started;
            return true;
        }
        if (message == Message::manifest) {
            std::uint32_t count{};
            if (!(data >> incoming.revision >> count) || !count || count > maxGroups) return false;
            incoming.groups = received ? received->groups : std::vector<std::string>{};
            incoming.groups.resize(count);
            expectedHashes.resize(count);
            std::size_t total{};
            for (std::size_t i = 0; i < count; ++i) {
                std::uint32_t length{};
                if (!(data >> length >> expectedHashes[i]) || (total += length) > maxWorldSize) return false;
                incoming.groups[i].resize(length);
            }
            return data.endOfPacket();
        }
        if (message == Message::chunk) {
            std::uint32_t group{}, offset{};
            std::string bytes;
            bool compressed{};
            if (!(data >> group >> offset >> compressed >> bytes) || !data.endOfPacket() ||
                group >= incoming.groups.size() || bytes.empty() || bytes.size() > chunkSize ||
                offset % chunkSize || offset >= incoming.groups[group].size()) return false;
            auto& target = incoming.groups[group];
            const auto length = std::min(chunkSize,target.size()-offset);
            if (compressed) {
                const int decoded = LZ4_decompress_safe(bytes.data(),target.data()+offset,int(bytes.size()),int(length));
                if (decoded != int(length)) return false;
            } else {
                if (bytes.size() != length) return false;
                target.replace(offset,length,bytes);
            }
            return true;
        }
        if (message == Message::commit && !incoming.groups.empty() && data.endOfPacket()) {
            std::uint32_t damaged{};
            for (std::size_t group = 0; group < incoming.groups.size(); ++group)
                if (checksum(incoming.groups[group]) != expectedHashes[group]) damaged |= std::uint32_t{1} << group;
            received = std::make_shared<const Snapshot>(std::move(incoming));
            snapshotReady = !damaged;
            if (damaged) requestRepair(std::popcount(damaged)>2 ? UINT32_MAX : damaged);
            incoming = {};
            return true;
        }
        return false;
    }

    void pumpSnapshot(Peer& peer) {
        if (!latest || !peer.token || peer.closing || !peer.connection.idle()) return;
        if (!peer.sending) {
            if (peer.base == latest && !peer.repairGroups) return;
            peer.sending = latest;
            peer.transferringRepairs = std::exchange(peer.repairGroups,0);
            peer.group = peer.chunk = 0;
            sf::Packet data;
            data << latest->data.revision << std::uint32_t(latest->data.groups.size());
            for (std::size_t i = 0; i < latest->data.groups.size(); ++i)
                data << std::uint32_t(latest->data.groups[i].size()) << latest->hashes[i];
            peer.connection.send(Message::manifest, data);
        }
        const auto& snapshot = *peer.sending;
        for (int budget = 0; peer.group < snapshot.chunks.size();) {
            const auto group = peer.group;
            if (peer.chunk >= snapshot.chunks[group].size()) { ++peer.group; peer.chunk = 0; continue; }
            const auto chunk = peer.chunk;
            const auto& block = snapshot.chunks[group][chunk];
            const bool unchanged = !(peer.transferringRepairs & (std::uint32_t{1}<<group)) &&
                peer.base && group < peer.base->chunks.size() &&
                chunk < peer.base->chunks[group].size() && peer.base->chunks[group][chunk].hash == block.hash;
            if (!unchanged) {
                if (budget++ == 3) return;
                const auto offset = chunk * chunkSize;
                sf::Packet data;
                data << std::uint32_t(group) << std::uint32_t(offset) << !block.compressed.empty()
                     << (block.compressed.empty() ? snapshot.data.groups[group].substr(offset,chunkSize) : block.compressed);
                if (!peer.connection.send(Message::chunk, data)) return;
            }
            ++peer.chunk;
        }
        if (peer.connection.send(Message::commit)) peer.base = std::move(peer.sending);
    }

    void pumpDiscovery() {
        if (!hosting && !searching) return;
        if (searching && Clock::now() >= nextDiscovery) {
            nextDiscovery = Clock::now() + 1s;
            sf::Packet request;
            request << protocol << false << version;
            (void)discovery.send(request, sf::IpAddress::Broadcast, lanDiscoveryPort);
            (void)discovery.send(request, sf::IpAddress::LocalHost, lanDiscoveryPort);
        }
        for (int i = 0; i < 32; ++i) {
            sf::Packet data;
            std::optional<sf::IpAddress> sender;
            unsigned short port{};
            if (discovery.receive(data, sender, port) != sf::Socket::Status::Done) break;
            std::uint32_t code{};
            bool reply{};
            std::string build;
            if (!(data >> code >> reply >> build) || code != protocol || build != version || !sender) continue;
            if (hosting && !reply && data.endOfPacket()) {
                sf::Packet response;
                response << protocol << true << version << listener.getLocalPort() << hostName
                         << int(seats.size()) << lobby.count << lobbyId << lobby.started;
                (void)discovery.send(response, *sender, port);
            } else if (searching && reply) {
                unsigned short tcp{};
                std::string name;
                int count{}, capacity{};
                std::uint64_t id{};
                bool started{};
                if (!(data >> tcp >> name >> count >> capacity >> id >> started) || !data.endOfPacket() ||
                    !tcp || id<2 || name.empty() || name.size() > 96 || count < 1 || capacity < count || capacity > maxCountries)
                    continue;
                Address address{*sender, tcp};
                const auto found = std::ranges::find(advertisements, id, &Advertisement::id);
                const Advertisement entry{address, std::move(name), count, capacity, Clock::now(),id,started};
                if (found != advertisements.end()) {
                    if(found->address.ip==sf::IpAddress::LocalHost && address.ip!=sf::IpAddress::LocalHost) {
                        found->seen=entry.seen;
                        found->started=started;
                        found->players=count;
                        found->capacity=capacity;
                    }
                    else *found = entry;
                }
                else if (advertisements.size() < 64) advertisements.push_back(entry);
            }
        }
        std::erase_if(advertisements, [](const auto& row) { return Clock::now() - row.seen > 4s; });
    }

public:
    Lobby lobby;
    std::vector<Advertisement> advertisements;
    std::deque<ReceivedCommand> commands;
    std::string status;
    std::optional<Resume> resume;
    bool removedFromLobby{};

    explicit Session(std::string build,unsigned short scanPort=discoveryPort)
        : version(std::move(build)), lanDiscoveryPort(scanPort) {
        listener.setBlocking(false);
        discovery.setBlocking(false);
    }
    bool isHost() const { return hosting; }
    bool isClient() const { return server.has_value() && !hosting; }
    bool connected() const { return hosting || (client && welcomed); }
    bool busy() const { return connecting.valid() || (client && !welcomed); }
    bool canReconnect() const { return isClient() && !client && !connecting.valid(); }
    int country() const { return hosting ? seats.front().country : localCountry; }
    std::optional<Address> address() const { return server; }
    std::string_view notification() const {
        return Clock::now()<noticeUntil ? std::string_view(status) : std::string_view{};
    }
    void showStatus(std::string message) {
        status=std::move(message);
        noticeUntil=Clock::now()+15s;
    }

    void close() {
        if (connecting.valid()) (void)connecting.get();
        if (staging.valid()) (void)staging.get();
        if (client && welcomed && !lobby.started) {
            client->send(Message::leave);
            client->pump([](auto,auto&){return true;});
        }
        listener.close();
        discovery.unbind();
        peers.clear();
        client.reset();
        server.reset();
        seats.clear();
        commands.clear();
        advertisements.clear();
        latest.reset();
        received.reset();
        incoming = {};
        lobby = {};
        status.clear();
        noticeUntil={};
        resume.reset();
        removedFromLobby=false;
        localCountry = -1;
        token = revision = lobbyId = 0;
        hosting = searching = welcomed = dirty = snapshotReady = false;
    }
    void search() {
        if (hosting || searching) return;
        searching = discovery.bind(sf::Socket::AnyPort) == sf::Socket::Status::Done;
        nextDiscovery = {};
        if (!searching) status = "Поиск LAN недоступен. Можно подключиться по IP";
    }
    bool host(std::string name, Lobby initial, unsigned short port = gamePort,sf::IpAddress bind=sf::IpAddress::Any) {
        close();
        if (listener.listen(port,bind) != sf::Socket::Status::Done &&
            listener.listen(sf::Socket::AnyPort,bind) != sf::Socket::Status::Done) {
            status = "Не удалось открыть TCP-порт";
            return false;
        }
        hosting = true;
        lobbyId=newId();
        server = Address{bind==sf::IpAddress::Any ? sf::IpAddress::getLocalAddress().value_or(sf::IpAddress::LocalHost) : bind,
            listener.getLocalPort()};
        hostName = std::move(name);
        seats.push_back({1, hostName, 0, true});
        setLobby(std::move(initial));
        if (discovery.bind(lanDiscoveryPort,bind) != sf::Socket::Status::Done)
            status = "Поиск LAN недоступен. Подключайтесь по адресу";
        return true;
    }
    void join(Address address, std::string name,const Resume* previous=nullptr) {
        const auto lease=previous ? std::optional(*previous) : std::nullopt;
        close();
        server = address;
        nick = lease ? lease->nickname : std::move(name);
        if(lease) {token=lease->token;lobbyId=lease->id;}
        search();
        reconnect();
    }
    void reconnect() {
        if (!isClient() || connecting.valid()) return;
        client.reset();
        welcomed = false;
        showStatus("Подключение…");
        const auto endpoint = *server;
        connecting = std::async(std::launch::async, [endpoint] {
            auto result = std::make_unique<Connection>();
            if (result->socket.connect(endpoint.ip, endpoint.port, sf::seconds(2)) != sf::Socket::Status::Done)
                return std::unique_ptr<Connection>{};
            result->socket.setBlocking(false);
            result->lastMessage = Clock::now();
            return result;
        });
    }
    bool setLobby(Lobby state) {
        const auto capacity = state.loaded
            ? std::count_if(state.capitals.begin(), state.capitals.begin()+state.count, [](int tile) { return tile >= 0; })
            : state.count;
        if (!hosting || capacity < int(seats.size())) return false;
        for (auto& row : seats)
            if (row.country >= state.count || (state.loaded && row.country >= 0 && state.capitals[row.country] < 0))
                row.country = -1;
        auto previous = std::exchange(lobby,std::move(state));
        for (auto& row : seats) if (row.country < 0) row.country = vacantCountry();
        fillPlayers(lobby);
        dirty |= lobby != previous;
        return true;
    }
    bool assign(int from, int to) {
        if (!hosting || lobby.started || from < 0 || to < 0 || from >= lobby.count || to >= lobby.count ||
            (lobby.loaded && (lobby.capitals[from] < 0 || lobby.capitals[to] < 0))) return false;
        for (auto& row : seats) {
            if (row.country == from) row.country = to;
            else if (row.country == to) row.country = from;
        }
        fillPlayers(lobby);
        dirty = true;
        return true;
    }
    bool replaceWithBot(int country) {
        if (!hosting || lobby.started) return false;
        const auto found = std::ranges::find(seats, country, &Seat::country);
        if (found == seats.end() || found->token == 1) return false;
        const auto name=found->name;
        for (auto& peer:peers) if (peer->token==found->token) {
            peer->token=0;
            reject(*peer,"Хост удалил вас из лобби",Message::removed);
        }
        seats.erase(found);
        lobby.disabledBots[country]=false;
        fillPlayers(lobby);
        dirty = true;
        announce(name+" удалён из лобби");
        return true;
    }

    bool removeBot(int country) {
        if (!hosting || lobby.started || country < 0 || country >= lobby.count ||
            !lobby.players[country].empty()) return false;
        if (lobby.loaded) {
            if (lobby.capitals[country]<0 || lobby.disabledBots[country]) return false;
            lobby.disabledBots[country]=true;
        } else {
            for (int i=country;i+1<lobby.count;++i) {
                lobby.slots[i]=lobby.slots[i+1];
                lobby.levels[i]=lobby.levels[i+1];
                lobby.teams[i]=lobby.teams[i+1];
                lobby.names[i][0]=std::move(lobby.names[i+1][0]);
                lobby.names[i][1]=std::move(lobby.names[i+1][1]);
            }
            --lobby.count;
            lobby.names[lobby.count][0].clear();
            lobby.names[lobby.count][1].clear();
            for (auto& row:seats) if (row.country>country) --row.country;
            fillPlayers(lobby);
        }
        dirty=true;
        return true;
    }

    int availableBotSlot(int spawnCount,int selected=-1) const {
        if (!hosting || lobby.started) return -1;
        if (lobby.loaded) {
            const auto disabled=[&](int country) {
                return country>=0 && country<lobby.count && lobby.capitals[country]>=0 &&
                    lobby.players[country].empty() && lobby.disabledBots[country];
            };
            if (disabled(selected)) return selected;
            for (int country=0;country<lobby.count;++country)
                if (disabled(country)) return country;
            return -1;
        }
        spawnCount=std::min(spawnCount,maxCountries);
        if (lobby.count>=spawnCount) return -1;
        const auto occupied=std::span(lobby.slots).first(lobby.count);
        for (int slot=0;slot<spawnCount;++slot)
            if (std::ranges::find(occupied,slot)==occupied.end()) return slot;
        return -1;
    }

    int addBot(int spawnCount,int selected=-1) {
        const int slot=availableBotSlot(spawnCount,selected);
        if (slot<0) return -1;
        if (lobby.loaded) {
            lobby.disabledBots[slot]=false;
            dirty=true;
            return slot;
        }
        const int country=lobby.count++;
        lobby.slots[country]=slot;
        lobby.levels[country]=-1;
        lobby.teams[country]=0;
        lobby.capitals[country]=-1;
        lobby.names[country][0].clear();
        lobby.names[country][1].clear();
        lobby.disabledBots[country]=false;
        fillPlayers(lobby);
        dirty=true;
        return country;
    }

    bool hasRemotePlayers() const { return std::ranges::any_of(peers, [](const auto& peer) { return peer->token != 0; }); }
    bool canPublish() const { return hosting && !staging.valid(); }

    void publish(std::vector<std::string> groups) {
        if (!canPublish() || groups.empty() || groups.size() > maxGroups) return;
        std::size_t total{};
        for (const auto& group : groups) if ((total += group.size()) > maxWorldSize) return;
        staging = std::async(std::launch::async,[snapshot=Snapshot{++revision,std::move(groups)},previous=latest]() mutable {
            return std::make_shared<const PublishedSnapshot>(std::move(snapshot),previous.get());
        });
    }
    std::shared_ptr<const Snapshot> takeSnapshot() { return std::exchange(snapshotReady,false) ? received : nullptr; }
    void requestRepair(std::uint32_t groups = UINT32_MAX) {
        sf::Packet data;
        data << groups;
        if (client) client->send(Message::repair,data);
    }
    bool send(const Command& command) {
        if (!connected() || !isClient() || localCountry < 0 || !lobby.started || command.units.size() > 256) return false;
        sf::Packet data;
        data << std::uint8_t(command.order) << command.target << command.value << command.text << command.amount
             << std::uint16_t(command.units.size());
        for (int unit : command.units) data << unit;
        return client->send(Message::command, data);
    }

    void pump() {
        pumpDiscovery();
        const bool heartbeat = Clock::now() >= nextPing;
        if (heartbeat) nextPing = Clock::now() + 1s;
        if (hosting) {
            if (staging.valid() && staging.wait_for(0s)==std::future_status::ready) latest=staging.get();
            for (int i = 0; i < 8 && peers.size() < maxCountries + 4; ++i) {
                auto next = std::make_unique<Peer>();
                if (listener.accept(next->connection.socket) != sf::Socket::Status::Done) break;
                next->connection.socket.setBlocking(false);
                peers.push_back(std::move(next));
            }
            std::erase_if(peers, [&](const auto& entry) {
                auto& peer = *entry;
                if (peer.replaced) return true;
                if (heartbeat) peer.connection.send(Message::ping);
                const bool live = peer.connection.pump([&](auto type, auto& data) { return hostMessage(peer, type, data); });
                if (live && !(peer.closing && peer.connection.idle())) return false;
                if (auto* row = peer.token ? seat(peer.token) : nullptr) {
                    row->online = false;
                    showStatus(row->name + (peer.left ? " покинул лобби" : " отключился"));
                    if(peer.left) std::erase_if(seats,[&](const Seat& entry){return entry.token==peer.token;});
                    fillPlayers(lobby);
                    dirty = true;
                    sf::Packet data;
                    data << status;
                    for (auto& other : peers) if (other && other.get() != &peer && other->token)
                        other->connection.send(Message::notice, data);
                }
                return true;
            });
            for (auto& peer : peers) {
                if (dirty && peer->token) {
                    sf::Packet data;
                    if(peer->replaced) continue;
                    data << seat(peer->token)->country;
                    lobby.write(data);
                    peer->connection.send(Message::lobby, data);
                }
                if (lobby.started) pumpSnapshot(*peer);
            }
            dirty = false;
        }
        if (connecting.valid() && connecting.wait_for(0s) == std::future_status::ready) {
            client = connecting.get();
            if (client) {
                sf::Packet data;
                data << protocol << version << token << lobbyId << nick;
                client->send(Message::hello, data);
                incoming = {};
                received.reset();
                snapshotReady = false;
            } else showStatus("Не удалось подключиться");
        }
        if (client) {
            if (heartbeat) client->send(Message::ping);
            if (!client->pump([&](auto type, auto& data) { return clientMessage(type, data); })) {
                if (welcomed || status == "Подключение…") showStatus("Связь с хостом потеряна");
                welcomed = false;
                client.reset();
            }
        }
    }
};

} // namespace hoi5::lan
