#pragma once
#include "world_surface.hpp"
#include "hex_layout.hpp"
#include <set>
namespace hoi5::visual {
// settlements.py:paint_shared_yards. The union is eroded once, not each hex
// separately, so a connected complex has no seam at internal cell borders.
inline std::vector<std::uint8_t> paintSharedYards(SurfaceWorld& world,Point origin,
        std::span<const FacilityPlacement> facilities,std::span<const TileVisualInput> tiles){
    const int width=world.surface.width,height=world.surface.height;
    std::vector<std::uint8_t> serviceLanes(std::size_t(width)*height);
    std::map<int,std::vector<const FacilityPlacement*>> groups;
    for(const auto& item:facilities)if(item.mergeSize>1)groups[item.group].push_back(&item);
    std::map<std::pair<int,int>,const TileVisualInput*> inputs;
    for(const auto& tile:tiles)inputs[{tile.cell.q,tile.cell.r}]=&tile;
    for(const auto& [id,members]:groups){
        std::set<std::pair<int,int>> cells;for(auto item:members)cells.emplace(item->cell.q,item->cell.r);
        int x0=width,y0=height,x1=0,y1=0;
        for(auto item:members){const auto c=hexCenter(item->cell);x0=std::min(x0,int(c.x-origin.x-36));y0=std::min(y0,int(c.y-origin.y-41));x1=std::max(x1,int(c.x-origin.x+37));y1=std::max(y1,int(c.y-origin.y+42));}
        x0=std::clamp(x0,0,width);x1=std::clamp(x1,0,width);y0=std::clamp(y0,0,height);y1=std::clamp(y1,0,height);
        std::vector<std::uint8_t> mask(serviceLanes.size());Raster lanes(width,height);
        for(auto item:members){
            const auto c=hexCenter(item->cell);const auto found=inputs.find({item->cell.q,item->cell.r});
            bool mixed=false;if(found!=inputs.end()){int kinds=0;for(auto area:found->second->area)kinds+=area>0;mixed=kinds>1;}
            double coverage=1;
            if(found!=inputs.end()){const auto kind=std::find(buildingKinds.begin(),buildingKinds.end(),item->kind);if(kind!=buildingKinds.end())coverage=std::clamp(found->second->area[kind-buildingKinds.begin()],0.,1.);}
            const double rx=std::max(3.,std::sqrt(coverage)*33),ry=std::max(3.,std::sqrt(coverage)*38);
            for(int y=std::max(0,int(c.y-origin.y-39));y<std::min(height,int(c.y-origin.y+40));++y)
                for(int x=std::max(0,int(c.x-origin.x-34));x<std::min(width,int(c.x-origin.x+35));++x){
                    const Point p{x+origin.x,y+origin.y};if(!insideHex(p,item->cell))continue;
                    // Adjacency joins sites; it does not turn a 10% building
                    // into a whole-cell concrete slab. Full grounds are only
                    // appropriate for a genuinely full, non-port complex.
                    if((coverage<.85||item->kind=="port")&&(std::pow((p.x-item->center.x)/rx,2)+std::pow((p.y-item->center.y)/ry,2)>1))continue;
                    // Pure adjacent sites share their entire ground, as in the
                    // sketch. Mixed hexes retain the city/other plot material.
                    if(mixed){
                        double nearest=std::hypot(p.x-item->center.x,p.y-item->center.y);
                        if(nearest>18)continue;bool owns=true;
                        for(const auto& other:facilities)if(other.cell==item->cell&&other.group!=id&&std::hypot(p.x-other.center.x,p.y-other.center.y)<nearest+2){owns=false;break;}
                        if(!owns)continue;
                    }
                    mask[y*width+x]=1;
                }
            const auto adjacent=hexNeighbors(item->cell);
            for(auto other:members)if(std::find(adjacent.begin(),adjacent.end(),other->cell)!=adjacent.end()){
                const std::array points{Point{item->center.x-origin.x,item->center.y-origin.y},Point{other->center.x-origin.x,other->center.y-origin.y}};
                lanes.line(points,{255,255,255,255},2);
            }
        }
        const auto unionMask=mask;
        for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
            const int i=y*width+x;bool inside=unionMask[i];
            if(inside)for(int dy=-2;dy<=2&&inside;++dy)for(int dx=-2;dx<=2;++dx)if(!unionMask[std::clamp(y+dy,0,height-1)*width+std::clamp(x+dx,0,width-1)]){inside=false;break;}
            mask[i]=inside&&world.groundColor[i][3]<128;
        }
        // Join mixed sites through service lanes even where their small yard
        // masks do not touch. Other facility stamps cover crossings afterwards.
        for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
            const int i=y*width+x;
            bool rawLane=false;if(lanes.color[i][3]){const auto cell=hexAt({x+origin.x,y+origin.y});rawLane=cells.contains({cell.q,cell.r});}
            serviceLanes[i]|=rawLane;
            const bool lane=rawLane&&world.groundColor[i][3]<128;
            if(!mask[i]&&!lane)continue;
            const Rgba floor=lane?Rgba{151,151,131,0}:members.front()->kind=="farms"?Rgba{136,143,89,0}:Rgba{116,123,109,0};
            world.surface.color[i]=world.groundColor[i]=floor;
            world.groundHeight[i]+=.15f;world.surface.elevation[i]=world.groundHeight[i];
            serviceLanes[i]|=lane;
        }
    }
    return serviceLanes;
}
}
