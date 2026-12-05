#pragma once
#include "world_surface.hpp"
#include <filesystem>
#include <fstream>
#include <cstring>
#include <optional>
#include <chrono>
#include <thread>
#include <cstdlib>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <compressapi.h>
#ifdef near
#undef near
#undef far
#endif
#endif
namespace hoi5::visual {
class SurfaceDiskCache {
    static constexpr std::uint32_t version=12;
    static constexpr std::uint64_t magic=0x3141484341433548ull;
    struct Header {
        std::uint64_t magicTag{},signature{},rawSize{},packedSize{},checksum{};
        std::uint32_t format{},width{},height{},codec{};
        double x{},y{},pixelSize{};
    };
    std::filesystem::path base,directory;
    static std::uint64_t checksum(std::span<const std::uint8_t> data){std::uint64_t h=1469598103934665603ull;for(auto b:data){h^=b;h*=1099511628211ull;}return h;}
    std::filesystem::path file(std::pair<int,int> key)const{return directory/(std::to_string(key.first)+"_"+std::to_string(key.second)+".surface");}
    static std::vector<std::uint8_t> pack(std::span<const std::uint8_t> raw,std::uint32_t& codec){
#ifdef _WIN32
        COMPRESSOR_HANDLE compressor{};
        if(CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&compressor)){
            SIZE_T size=0;Compress(compressor,const_cast<std::uint8_t*>(raw.data()),raw.size(),nullptr,0,&size);
            std::vector<std::uint8_t> result(size);
            const bool okay=size&&Compress(compressor,const_cast<std::uint8_t*>(raw.data()),raw.size(),result.data(),result.size(),&size);
            CloseCompressor(compressor);if(okay&&size<raw.size()){codec=1;result.resize(size);return result;}
        }
#endif
        codec=0;return {raw.begin(),raw.end()};
    }
    static bool unpack(std::span<const std::uint8_t> packed,std::span<std::uint8_t> raw,std::uint32_t codec){
        if(codec==0){if(raw.size()!=packed.size())return false;std::memcpy(raw.data(),packed.data(),raw.size());return true;}
#ifdef _WIN32
        if(codec==1){DECOMPRESSOR_HANDLE decompressor{};if(!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&decompressor))return false;
            SIZE_T size=0;const bool okay=Decompress(decompressor,const_cast<std::uint8_t*>(packed.data()),packed.size(),raw.data(),raw.size(),&size);CloseDecompressor(decompressor);return okay&&size==raw.size();}
#endif
        return false;
    }
public:
    explicit SurfaceDiskCache(const std::filesystem::path& portable,bool userProfile=true){
        std::error_code error;
        if(const auto* chosen=std::getenv("HOI5_VISUAL_CACHE_DIR");userProfile&&chosen&&*chosen){base=std::filesystem::path(chosen);std::filesystem::create_directories(base,error);if(error)base.clear();return;}
#ifdef _WIN32
        if(const auto* local=_wgetenv(L"LOCALAPPDATA");userProfile&&local&&*local){base=std::filesystem::path(local)/"HOI5"/"visual-cache";std::filesystem::create_directories(base,error);if(!error)return;}
#endif
        base=portable/"visual-cache";error.clear();std::filesystem::create_directories(base,error);if(error)base.clear();
    }
    void configure(std::uint64_t seed,int size){
        directory.clear();if(base.empty())return;
        auto candidate=base/("v"+std::to_string(version))/(std::to_string(seed)+"_"+std::to_string(size));std::error_code error;std::filesystem::create_directories(candidate,error);if(!error)directory=std::move(candidate);
    }
    const std::filesystem::path& root()const{return directory;}
    bool contains(std::pair<int,int> key,std::uint64_t signature)const{
        if(directory.empty())return false;std::ifstream input(file(key),std::ios::binary);Header h{};return bool(input.read(reinterpret_cast<char*>(&h),sizeof(h)))&&h.magicTag==magic&&h.format==version&&h.signature==signature;
    }
    std::optional<PreparedSurface> load(std::pair<int,int> key,std::uint64_t signature,Point origin,int width,int height,double pixelSize=1)const{
        if(directory.empty())return std::nullopt;
        Header h{};std::ifstream input(file(key),std::ios::binary);if(!input.read(reinterpret_cast<char*>(&h),sizeof(h)))return std::nullopt;
        const auto count=std::size_t(width)*height,rawSize=count*21;
        if(h.magicTag!=magic||h.format!=version||h.signature!=signature||h.width!=unsigned(width)||h.height!=unsigned(height)||h.rawSize!=rawSize||h.packedSize>64*1024*1024||h.x!=origin.x||h.y!=origin.y||h.pixelSize!=pixelSize)return std::nullopt;
        std::vector<std::uint8_t> packed(std::size_t(h.packedSize)),raw(rawSize);if(!input.read(reinterpret_cast<char*>(packed.data()),packed.size())||input.peek()!=std::char_traits<char>::eof())return std::nullopt;input.close();
        if(!unpack(packed,raw,h.codec)||checksum(raw)!=h.checksum)return std::nullopt;
        SurfaceWorld world{Raster(width,height)};std::vector<Rgba> info(count);std::vector<Point> flow(count);std::vector<std::uint8_t> grid(count);
        const auto* cursor=raw.data();const auto read=[&](void* target,std::size_t bytes){std::memcpy(target,cursor,bytes);cursor+=bytes;};
        read(world.surface.color.data(),count*4);read(world.surface.elevation.data(),count*4);read(info.data(),count*4);
        for(std::size_t i=0;i<count;++i){std::array<float,2> p{};read(p.data(),8);if(!std::isfinite(p[0])||!std::isfinite(p[1])||std::abs(p[0])>1e7||std::abs(p[1])>1e7||!std::isfinite(world.surface.elevation[i])||std::abs(world.surface.elevation[i])>1e5)return std::nullopt;flow[i]={p[0],p[1]};}
        read(grid.data(),count);
        world.groundColor.clear();world.groundHeight.clear();world.ids.clear();world.reserved.clear();
        return PreparedSurface{std::move(world),std::move(info),std::move(flow),std::move(grid),origin,pixelSize};
    }
    void save(std::pair<int,int> key,std::uint64_t signature,const PreparedSurface& source)const{
        if(directory.empty())return;
        const auto& surface=source.world.surface;const auto count=surface.color.size();std::vector<std::uint8_t> raw(count*21);auto* cursor=raw.data();
        const auto append=[&](const void* data,std::size_t bytes){std::memcpy(cursor,data,bytes);cursor+=bytes;};
        append(surface.color.data(),count*4);append(surface.elevation.data(),count*4);append(source.waterInfo.data(),count*4);
        for(auto point:source.flow){const std::array<float,2> p{float(point.x),float(point.y)};append(p.data(),8);}append(source.grid.data(),count);
        Header h{};h.magicTag=magic;h.signature=signature;h.format=version;h.width=surface.width;h.height=surface.height;h.rawSize=raw.size();h.checksum=checksum(raw);h.x=source.origin.x;h.y=source.origin.y;h.pixelSize=source.pixelSize;
        auto packed=pack(raw,h.codec);h.packedSize=packed.size();
        const auto target=file(key);auto temporary=target;temporary+=L"."+std::to_wstring(std::hash<std::thread::id>{}(std::this_thread::get_id()))+L".tmp";
        {std::ofstream output(temporary,std::ios::binary|std::ios::trunc);if(!output)return;output.write(reinterpret_cast<const char*>(&h),sizeof(h));output.write(reinterpret_cast<const char*>(packed.data()),packed.size());if(!output)return;}
        std::error_code error;std::filesystem::rename(temporary,target,error);if(error)std::filesystem::remove(temporary,error);
    }
};
}
