#pragma once
#include "surface_world.hpp"
#include "resample.hpp"
#include <random>
#include <optional>
namespace hoi5::visual {
struct Town {Point center;double radius{},population{};bool modern{};int seed{};};
// Randomness is injected: callers can replay the Python draws for differential
// tests, or use a tile-local generator without consuming simulation RNG state.
template<class Uniform>
inline std::vector<std::vector<Point>> townStreets(const Town& town,Uniform&& uniform) {
    std::vector<std::vector<Point>> streets;
    const double rotation=uniform(-.6,.6),r=town.radius;
    const auto[cx,cy]=town.center;
    for(double ring:(town.modern?std::vector<double>{.42,.73}:std::vector<double>{.64})){
        std::vector<Point> points;
        for(int i=0;i<70;++i){
            const double angle=i*2*std::numbers::pi/69;
            const double rr=r*ring*(1+.07*std::sin(angle*3+rotation)+.04*std::cos(angle*5));
            points.push_back({cx+std::cos(angle)*rr,cy+std::sin(angle)*rr*.85});
        }
        streets.push_back(std::move(points));
    }
    for(int j=0;j<(town.modern?5:3);++j){
        const double angle=rotation+j*2*std::numbers::pi/(town.modern?5:3)+uniform(-.18,.18);
        streets.push_back({{cx,cy},{cx+std::cos(angle+.14)*r*.45,cy+std::sin(angle+.14)*r*.45},
                          {cx+std::cos(angle)*r*.94,cy+std::sin(angle)*r*.88}});
    }
    if(town.modern)for(double shift:{-.35,.2})streets.push_back({{cx-r*.83,cy+r*shift},
        {cx-r*.23,cy+r*(shift-.10)},{cx+r*.70,cy+r*(shift+.11)}});
    return streets;
}
inline std::vector<std::uint8_t> dilate(std::span<const std::uint8_t> source,int width,int height,int radius) {
    std::vector<std::uint8_t> temporary(source.size()),out(source.size());
    // ImageFilter.MaxFilter uses an edge-extended square window.
    for(int y=0;y<height;++y){std::deque<int> queue;int next=0;
        for(int x=0;x<width;++x){
            while(next<=std::min(width-1,x+radius)){while(!queue.empty()&&source[y*width+queue.back()]<=source[y*width+next])queue.pop_back();queue.push_back(next++);}
            while(queue.front()<x-radius)queue.pop_front();temporary[y*width+x]=source[y*width+queue.front()];
        }
    }
    for(int x=0;x<width;++x){std::deque<int> queue;int next=0;
        for(int y=0;y<height;++y){
            while(next<=std::min(height-1,y+radius)){while(!queue.empty()&&temporary[queue.back()*width+x]<=temporary[next*width+x])queue.pop_back();queue.push_back(next++);}
            while(queue.front()<y-radius)queue.pop_front();out[y*width+x]=temporary[queue.front()*width+x];
        }
    }
    return out;
}
template<class Uniform,class Integer>
inline int paintTown(SurfaceWorld& world,const Town& town,std::span<const float> ground,
                     std::span<const float> road,std::span<const float> water,Uniform&& uniform,Integer&& integer) {
    const int width=world.surface.width,height=world.surface.height;
    std::vector<std::uint8_t> blocked(ground.size()),near(ground.size());
    for(std::size_t i=0;i<ground.size();++i){blocked[i]=std::max(road[i],water[i])>.06;near[i]=road[i]>.1;}
    blocked=dilate(blocked,width,height,1);near=dilate(near,width,height,15);
    const int target=std::min(210,int(16+6*std::sqrt(town.population/10000)));
    int placed=0;
    for(int attempt=0;attempt<target*160&&placed<target;++attempt){
        const int x=int(town.center.x+uniform(-town.radius,town.radius));
        const int y=int(town.center.y+uniform(-town.radius,town.radius));
        if(x<0||y<0||x>=width||y>=height||std::hypot(x-town.center.x,y-town.center.y)>town.radius-7||!near[y*width+x])continue;
        const int bw=town.modern?integer(8,13):integer(5,8),bh=town.modern?integer(7,11):integer(5,8);
        const int x0=x-bw/2,y0=y-bh/2,x1=x0+bw,y1=y0+bh;
        if(x0<0||y0<0||x1>width||y1>height)continue;
        bool occupied=false;float low=std::numeric_limits<float>::infinity(),high=-low;
        for(int py=y0;py<y1;++py)for(int px=x0;px<x1;++px){const int i=py*width+px;occupied|=blocked[i]!=0;low=std::min(low,ground[i]);high=std::max(high,ground[i]);}
        if(occupied||high-low>8)continue;
        const float foundation=high+.4f;
        const bool tall=town.modern&&std::hypot(x-town.center.x,y-town.center.y)<town.radius*.50;
        const float z=foundation+float(tall?uniform(12,21):town.modern?uniform(5,11):4);
        const std::array<std::array<double,3>,3> palette{{{159,165,155},{154,150,129},{125,148,153}}};
        auto roof=town.modern?palette[integer(0,3)]:std::array<double,3>{151,106,73};
        const double variation=uniform(-8,8);for(auto& channel:roof)channel+=variation;
        const int face=tall?3:2,index=int(world.objects.size());
        world.objects.push_back({town.modern?"city":"village",{double(x),double(y)},{x0,y0,x1,y1},attempt+town.seed,1,foundation,high});
        for(int py=y0;py<y1;++py)for(int px=x0;px<x1;++px){
            const int i=py*width+px;const bool facade=py>=y1-face;
            world.surface.elevation[i]=facade?float(z+(foundation+.7-z)*(py-(y1-face))/(face-1)):z;
            double multiplier=facade?.60:px==x1-1?.72:1;
            auto& color=world.surface.color[i];color[3]=0;
            for(int c=0;c<3;++c)color[c]=std::uint8_t(std::clamp(roof[c]*multiplier+(py==y0&&px<x1-1?14:0),0.,255.));
            if(py==y1-1&&px>x0&&px<x1-1&&(px-x0-1)%3==0)color=town.modern?Rgba{136,165,166,0}:Rgba{80,70,51,0};
            if(bw>9&&py==y0+2&&px>=x0+2&&px<x0+4)color={103,120,119,0};
            world.ids[i]=index;
        }
        for(int py=std::max(0,y0-1);py<std::min(height,y1+1);++py)
            for(int px=std::max(0,x0-1);px<std::min(width,x1+1);++px)blocked[py*width+px]=1;
        ++placed;
    }
    return placed;
}
// Render the entire district in the prototype's coordinate system, then shrink
// streets AND houses together. Shrinking only the district radius leaves no
// house-sized gaps between its streets.
inline int paintScaledTown(SurfaceWorld& world,const Town& town,std::span<const float> ground,std::span<const float> water,std::optional<Cell> cell={},Point worldOrigin={},std::vector<float>* roadCoverage=nullptr) {
    const double referenceRadius=town.modern?112:54,scale=town.radius/referenceRadius;
    const int side=int(referenceRadius*2+16),middle=side/2;
    const Point origin{town.center.x-middle*scale,town.center.y-middle*scale};
    Raster base(side,side),roadImage(side*2,side*2);
    std::vector<float> localGround(std::size_t(side)*side),localWater(localGround.size()),road(localGround.size());
    for(int y=0;y<side;++y)for(int x=0;x<side;++x){
        const int wx=std::clamp(int(std::nearbyint(origin.x+x*scale)),0,world.surface.width-1),wy=std::clamp(int(std::nearbyint(origin.y+y*scale)),0,world.surface.height-1);
        const auto src=std::size_t(wy)*world.surface.width+wx,dst=std::size_t(y)*side+x;
        localGround[dst]=ground[src]/float(scale);base.elevation[dst]=localGround[dst];base.color[dst]=world.surface.color[src];
        localWater[dst]=world.ids[src]>=0||world.reserved[src]?1:water[src];
        if(cell&&!insideHex({wx+worldOrigin.x,wy+worldOrigin.y},*cell,38,1))localWater[dst]=1;
    }
    SurfaceWorld patch(std::move(base));
    const Town reference{{double(middle),double(middle)},referenceRadius,town.population,town.modern,town.seed};
    std::mt19937 streetRng(town.seed),houseRng(town.seed+100);
    const auto streetUniform=[&](double a,double b){return std::uniform_real_distribution<double>(a,b)(streetRng);};
    const auto uniform=[&](double a,double b){return std::uniform_real_distribution<double>(a,b)(houseRng);};
    const auto integer=[&](int a,int b){return std::uniform_int_distribution<int>(a,b-1)(houseRng);};
    const auto streets=townStreets(reference,streetUniform);
    for(std::size_t i=0;i<streets.size();++i){auto points=streets[i];for(auto& p:points){p.x=std::nearbyint(p.x*2);p.y=std::nearbyint(p.y*2);}roadImage.line(points,{255,255,255,255},i<(town.modern?2u:1u)?4:6);}
    std::vector<std::uint8_t> bytes(roadImage.color.size());for(std::size_t i=0;i<bytes.size();++i)bytes[i]=roadImage.color[i][0];
    const auto mask=resampleBytes(bytes,side*2,side*2,1,side,side,Filter::lanczos);
    for(std::size_t i=0;i<road.size();++i)road[i]=mask[i]/255.f*(1-localWater[i]);
    if(roadCoverage){const int rw=int(std::nearbyint(side*scale));const auto raw=resampleBytes(mask,side,side,1,rw,rw,Filter::lanczos);
        const int ox=int(std::nearbyint(origin.x)),oy=int(std::nearbyint(origin.y));
        for(int y=0;y<rw;++y)for(int x=0;x<rw;++x){const int wx=x+ox,wy=y+oy;if(wx<0||wy<0||wx>=world.surface.width||wy>=world.surface.height)continue;const auto i=wy*world.surface.width+wx;
            if(world.reserved[i]||world.ids[i]>=0||(cell&&!insideHex({wx+worldOrigin.x,wy+worldOrigin.y},*cell,38,1)))continue;
            (*roadCoverage)[i]=std::max((*roadCoverage)[i],raw[y*rw+x]/255.f);
        }
    }
    const int placed=paintTown(patch,reference,localGround,road,localWater,uniform,integer);
    Raster layer(side,side);
    for(std::size_t i=0;i<road.size();++i){
        if(patch.ids[i]>=0){layer.color[i]=patch.surface.color[i];layer.color[i][3]=255;}
        else if(road[i]>0)layer.color[i]={115,124,120,std::uint8_t(road[i]*255)};
    }
    const auto art=resizeFacility(layer,scale);
    const int x0=int(std::nearbyint(origin.x)),y0=int(std::nearbyint(origin.y)),first=int(world.objects.size());
    for(const auto& object:patch.objects){
        auto copy=object;copy.center={origin.x+object.center.x*scale,origin.y+object.center.y*scale};
        copy.bounds={int(std::floor(origin.x+object.bounds[0]*scale)),int(std::floor(origin.y+object.bounds[1]*scale)),int(std::ceil(origin.x+object.bounds[2]*scale)),int(std::ceil(origin.y+object.bounds[3]*scale))};
        copy.foundation*=float(scale);copy.terrainMax*=float(scale);world.objects.push_back(std::move(copy));
    }
    for(int y=0;y<art.height;++y)for(int x=0;x<art.width;++x){
        const int wx=x+x0,wy=y+y0;if(wx<0||wy<0||wx>=world.surface.width||wy>=world.surface.height)continue;
        const auto i=std::size_t(wy)*world.surface.width+wx;const auto color=art.color[y*art.width+x];
        if(world.ids[i]>=0||world.reserved[i]||color[3]==0)continue;
        const double alpha=color[3]/255.;for(int c=0;c<3;++c)world.surface.color[i][c]=std::uint8_t(std::nearbyint(world.surface.color[i][c]*(1-alpha)+color[c]*alpha));
        const int px=std::clamp(int((x+.5)*side/art.width),0,side-1),py=std::clamp(int((y+.5)*side/art.height),0,side-1),p=py*side+px;
        if(patch.ids[p]>=0){world.ids[i]=first+patch.ids[p];world.surface.elevation[i]=std::max(world.surface.elevation[i],patch.surface.elevation[p]*float(scale));world.surface.color[i][3]=0;}
        else world.surface.elevation[i]+=float(alpha*.18*scale);
    }
    return placed;
}
}
