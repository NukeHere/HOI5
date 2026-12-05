#pragma once
#include "raster.hpp"
#include <string>
#include <optional>

namespace hoi5::visual {
struct SurfaceObject {
    std::string kind;
    Point center;
    std::array<int,4> bounds;
    int seed{};
    float health=1,foundation{},terrainMax{};
    std::optional<Cell> ownerCell;
};
struct SurfaceWorld {
    Raster surface;
    std::vector<Rgba> groundColor;
    std::vector<float> groundHeight;
    std::vector<int> ids;
    std::vector<std::uint8_t> reserved;
    std::vector<SurfaceObject> objects;
    explicit SurfaceWorld(Raster base):surface(std::move(base)),groundColor(surface.color),groundHeight(surface.elevation),ids(surface.color.size(),-1),reserved(surface.color.size()){}
    bool footprintFree(std::array<int,4> bounds,int margin=1)const{
        for(int y=std::max(0,bounds[1]-margin);y<std::min(surface.height,bounds[3]+margin);++y)
            for(int x=std::max(0,bounds[0]-margin);x<std::min(surface.width,bounds[2]+margin);++x)if(reserved[y*surface.width+x])return false;
        return true;
    }

    // stamp_facility: all visible stamp pixels stand on a persistent level
    // terrace above the maximum terrain sample, including sloping mountains.
    int stampFacility(std::string_view kind,Point center,const Raster& art) {
        const int x0=int(std::nearbyint(center.x-art.width*.5));
        const int y0=int(std::nearbyint(center.y-art.height*.5));
        if(!footprintFree({x0,y0,x0+art.width,y0+art.height})){
            if(kind!="port")return -1;
            // Rotated ports have large transparent corners. Those corners
            // cannot make a valid quay disappear beside another coastal site.
            for(int y=0;y<art.height;++y)for(int x=0;x<art.width;++x){const int wx=x+x0,wy=y+y0;
                if(wx<0||wy<0||wx>=surface.width||wy>=surface.height||art.color[y*art.width+x][3]<=100)continue;
                if(ids[wy*surface.width+wx]>=0)return -1;
            }
        }
        float terrainMax=-std::numeric_limits<float>::infinity();
        for(int y=0;y<art.height;++y)for(int x=0;x<art.width;++x){
            const int wx=x+x0,wy=y+y0;
            if(wx<0||wy<0||wx>=surface.width||wy>=surface.height||art.color[y*art.width+x][3]<=100)continue;
            terrainMax=std::max(terrainMax,surface.elevation[wy*surface.width+wx]);
        }
        if(!std::isfinite(terrainMax))return -1;
        const float foundation=terrainMax+.65f;
        const int index=int(objects.size());
        objects.push_back({std::string(kind),center,{x0,y0,x0+art.width,y0+art.height},index+17,1,foundation,terrainMax});
        for(int y=std::max(0,y0-1);y<std::min(surface.height,y0+art.height+1);++y)
            for(int x=std::max(0,x0-1);x<std::min(surface.width,x0+art.width+1);++x)reserved[y*surface.width+x]=1;
        for(int y=0;y<art.height;++y)for(int x=0;x<art.width;++x){
            const int wx=x+x0,wy=y+y0,local=y*art.width+x;
            if(wx<0||wy<0||wx>=surface.width||wy>=surface.height||art.color[local][3]<=100)continue;
            const auto i=std::size_t(wy)*surface.width+wx;
            groundHeight[i]=foundation+std::min(art.elevation[local],0.f);
            if(kind!="port"&&kind!="farms"&&kind!="fieldHelipad"){
                groundColor[i][0]=111;groundColor[i][1]=119;groundColor[i][2]=103;
            }
            surface.color[i]={art.color[local][0],art.color[local][1],art.color[local][2],0};
            surface.elevation[i]=foundation+art.elevation[local];ids[i]=index;
        }
        return index;
    }
};

// Original immutable colour is retained once. Repeated impacts union coverage,
// so neither uint8 arithmetic nor a dirty upload rectangle can turn it black.
struct ScorchLayer {
    int width{},height{};
    std::vector<Rgba> original;
    std::vector<float> coverage;
    ScorchLayer(int w,int h,std::span<const Rgba> base):width(w),height(h),original(base.begin(),base.end()),coverage(base.size()){}
    std::array<int,4> hit(Point center,double radius,std::span<Rgba> destination) {
        const int x0=std::clamp(int(center.x-radius*1.1),0,width),y0=std::clamp(int(center.y-radius*1.1),0,height);
        const int x1=std::clamp(int(center.x+radius*1.1)+1,0,width),y1=std::clamp(int(center.y+radius*1.1)+1,0,height);
        for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
            const auto i=std::size_t(y)*width+x;
            coverage[i]=std::max(coverage[i],scorchCoverage(std::hypot(x-center.x,y-center.y),radius,original[i][3]/255.f));
            const auto rgb=scorchedColor({original[i][0],original[i][1],original[i][2]},coverage[i]);
            destination[i]={rgb[0],rgb[1],rgb[2],original[i][3]};
        }
        return {x0,y0,x1-x0,y1-y0};
    }
    void reset(std::span<Rgba> destination) {
        std::copy(original.begin(),original.end(),destination.begin());std::fill(coverage.begin(),coverage.end(),0.f);
    }
};
}
