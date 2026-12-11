#ifdef _WIN32
#include <winsock2.h>
#include <iphlpapi.h>
#else
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#endif

#include "lan_addresses.hpp"

namespace hoi5::lan {

std::vector<Address> localAddresses(Address primary) {
    std::vector<Address> result{primary};
    const auto append=[&](const sockaddr* address) {
        if (!address || address->sa_family!=AF_INET) return;
        const auto* ipv4=reinterpret_cast<const sockaddr_in*>(address);
        const Address entry{sf::IpAddress(ntohl(ipv4->sin_addr.s_addr)),primary.port};
        if (entry.ip!=sf::IpAddress::Any && std::ranges::find(result,entry)==result.end())
            result.push_back(entry);
    };
#ifdef _WIN32
    ULONG length=16*1024;
    std::vector<std::byte> buffer(length);
    ULONG status=ERROR_BUFFER_OVERFLOW;
    for (int attempt=0;attempt<3 && status==ERROR_BUFFER_OVERFLOW;++attempt) {
        buffer.resize(length);
        status=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|
            GAA_FLAG_SKIP_DNS_SERVER,nullptr,reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()),&length);
    }
    if (status==NO_ERROR) {
        for (auto* adapter=reinterpret_cast<const IP_ADAPTER_ADDRESSES*>(buffer.data());adapter;adapter=adapter->Next) {
            if (adapter->OperStatus!=IfOperStatusUp) continue;
            for (auto* address=adapter->FirstUnicastAddress;address;address=address->Next)
                append(address->Address.lpSockaddr);
        }
    }
#else
    ifaddrs* adapters{};
    if (getifaddrs(&adapters)==0) {
        for (auto* adapter=adapters;adapter;adapter=adapter->ifa_next)
            if (adapter->ifa_flags&IFF_UP) append(adapter->ifa_addr);
        freeifaddrs(adapters);
    }
#endif
    return result;
}

}
