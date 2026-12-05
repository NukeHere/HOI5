#pragma once
#include "raster.hpp"

namespace hoi5::visual {
struct SurfaceSample { Point center;float elevation{},forest{}; };
struct SurfaceFields { int width{},height{};std::vector<float> elevation,forest; };
// Same overlapping compact kernels as scene.py. The caller supplies real tile
// centres/values and a chunk origin, so the support is identical across chunks.
inline SurfaceFields interpolateSurface(int width,int height,Point origin,
                                       std::span<const SurfaceSample> samples,double radius=38) {
    SurfaceFields out{width,height,std::vector<float>(std::size_t(width)*height),std::vector<float>(std::size_t(width)*height)};
    std::vector<float> weights(out.elevation.size());
    const double support=radius*2.2;
    for(const auto& sample:samples){
        const double cx=sample.center.x-origin.x,cy=sample.center.y-origin.y;
        const int x0=std::max(0,int(cx-support)),x1=std::min(width,int(cx+support)+1);
        const int y0=std::max(0,int(cy-support)),y1=std::min(height,int(cy+support)+1);
        for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
            const double d2=((x-cx)*(x-cx)+(y-cy)*(y-cy))/(support*support);
            const float weight=float(std::pow(std::max(0.,1-d2),3));
            const auto i=std::size_t(y)*width+x;
            out.elevation[i]+=sample.elevation*weight;out.forest[i]+=sample.forest*weight;weights[i]+=weight;
        }
    }
    for(std::size_t i=0;i<weights.size();++i){out.elevation[i]/=std::max(weights[i],.0001f);out.forest[i]/=std::max(weights[i],.0001f);}
    return out;
}
struct RidgeSegment {Point a,b;double az{},bz{};};
inline std::vector<float> ridgeField(int width,int height,Point origin,std::span<const RidgeSegment> segments) {
    std::vector<float> crests(std::size_t(width)*height);
    for(const auto& s:segments){
        const double vx=s.b.x-s.a.x,vy=s.b.y-s.a.y,denom=vx*vx+vy*vy;
        if(denom==0)continue;
        for(int y=0;y<height;++y)for(int x=0;x<width;++x){
            const double px=x+origin.x-s.a.x,py=y+origin.y-s.a.y;
            const double t=std::clamp((px*vx+py*vy)/denom,0.,1.);
            const double distance=std::hypot(px-vx*t,py-vy*t);
            const double candidate=std::max(0.,s.az*(1-t)+s.bz*t-distance*.75);
            auto& crest=crests[std::size_t(y)*width+x];
            crest=float(std::max(double(crest),candidate)+std::pow(std::max(5-std::abs(crest-candidate),0.),2)/20);
        }
    }
    return crests;
}
struct CrownPixel {float relief{},leafDetail{};};
inline CrownPixel crownPixel(int ox,int oy,int radius,double phase) {
    const double radial=std::hypot(double(ox)/radius,double(oy)/(radius*.92));
    const double theta=std::atan2(double(oy),double(ox));
    const double edge=1+.08*std::sin(theta*5+phase)+.05*std::cos(theta*3-phase);
    double dome=std::pow(std::max(0.,1-std::pow(radial/edge,2)),.65)*radius*1.8;
    double detail=0;
    for(int branch=0;branch<4;++branch){
        const double angle=phase+branch*std::numbers::pi/2+.2*std::sin(phase+branch);
        const double ox0=std::cos(angle)*.43,oy0=std::sin(angle)*.38;
        const double d=std::pow((double(ox)/radius-ox0)/.53,2)+std::pow((double(oy)/radius-oy0)/.49,2);
        const double lobe=std::pow(std::max(0.,1-d),.62)*radius*(1.65+.18*std::sin(phase+branch));
        if(lobe>dome)detail=(branch-1.5)*2;
        dome=std::max(dome,lobe);
    }
    const double groove=std::exp(-std::abs(std::sin(theta*3+phase+radial*.5))*26)*std::clamp(radial-.12,0.,.7);
    return {float(std::max(0.,dome-groove*1.4)),float(detail-groove*12)};
}
// Tree colour/relief is composited against the underlying ground, not against
// the previous crown. Intersections retain the highest visible canopy pixel.
inline void stampCrown(Raster& surface,std::span<const float> ground,int cx,int cy,int radius,
                       double phase,double leafVariation,std::span<const float> grain,
                       std::span<int> ids,int objectId) {
    for(int oy=-radius;oy<=radius;++oy)for(int ox=-radius;ox<=radius;++ox){
        const int x=cx+ox,y=cy+oy;if(x<0||y<0||x>=surface.width||y>=surface.height)continue;
        const auto i=std::size_t(y)*surface.width+x;
        const auto crown=crownPixel(ox,oy,radius,phase);
        const float top=ground[i]+crown.relief;
        if(crown.relief<=.02f||top<=surface.elevation[i])continue;
        surface.elevation[i]=top;
        const double delta=leafVariation+grain[i]*9+crown.leafDetail;
        surface.color[i]={std::uint8_t(std::clamp(55+delta,0.,255.)),std::uint8_t(std::clamp(83+delta,0.,255.)),std::uint8_t(std::clamp(45+delta,0.,255.)),0};
        ids[i]=objectId;
    }
}
}
