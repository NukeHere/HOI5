#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../visual/chunk_disk_cache.hpp"
#include <cassert>
#include <iostream>
int main(int argc,char** argv){using namespace hoi5::visual;
 const std::filesystem::path root=argc>1?argv[1]:"visual-cache-test";
 SurfaceDiskCache cache(root,false);cache.configure(123456,20);
 PreparedSurface original{SurfaceWorld(Raster(16,12)),std::vector<Rgba>(192),std::vector<Point>(192),std::vector<std::uint8_t>(192),{12.5,23.5},1};
 for(int i=0;i<192;++i){original.world.surface.color[i]={111,127,std::uint8_t(i%37),255};original.world.surface.elevation[i]=i*.25f;original.flow[i]={float(i)*.1f,float(i)*.3f};original.grid[i]=i%2;original.waterInfo[i]={7,8,9,10};}
 cache.save({1,2},456,original);assert(cache.contains({1,2},456));
 SurfaceDiskCache reopened(root,false);reopened.configure(123456,20);
 const auto loaded=reopened.load({1,2},456,original.origin,16,12);assert(loaded);
 assert(loaded->world.surface.color==original.world.surface.color&&loaded->world.surface.elevation==original.world.surface.elevation&&loaded->waterInfo==original.waterInfo&&loaded->grid==original.grid);
 for(int i=0;i<192;++i)assert(loaded->flow[i].x==original.flow[i].x&&loaded->flow[i].y==original.flow[i].y);
 assert(!cache.load({1,2},999,original.origin,16,12)&&!cache.load({1,2},456,original.origin,12,16));
 const auto path=cache.root()/"1_2.surface";{std::fstream corrupt(path,std::ios::in|std::ios::out|std::ios::binary);const auto offset=std::filesystem::file_size(path)/2;corrupt.seekg(offset);const auto byte=corrupt.get();corrupt.seekp(offset);corrupt.put(char(byte^0x5a));}
 assert(!cache.load({1,2},456,original.origin,16,12));
 cache.save({1,2},456,original);assert(cache.load({1,2},456,original.origin,16,12));
 std::cout<<"Disk cache roundtrip/reopen, stale signature, dimensions, corruption and overwrite passed\n";
}
