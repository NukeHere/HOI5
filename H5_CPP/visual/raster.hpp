#pragma once
// Integer ellipse/line scan conversion adapted from Pillow 11.3.0 libImaging/Draw.c.
// Copyright (c) 1996-2006 Fredrik Lundh; 1997-2006 Secret Labs AB;
// 2010-2025 Jeffrey A. Clark and contributors. See third_party/Pillow/LICENSE.
#include "prototype_core.hpp"
#include <span>
#include <stdexcept>

namespace hoi5::visual {
using Rgba=std::array<std::uint8_t,4>;
struct Raster {
    int width{},height{};
    std::vector<Rgba> color;
    std::vector<float> elevation;
    Raster(int w,int h):width(w),height(h),color(std::size_t(w)*h,Rgba{}),elevation(std::size_t(w)*h) {
        if(w<=0||h<=0)throw std::invalid_argument("Invalid visual raster size");
    }
    void pixel(int x,int y,Rgba c,double z) {
        if(x<0||y<0||x>=width||y>=height)return;
        const auto i=std::size_t(y)*width+x;
        color[i]=c;
        // world.py uses an L image to quantize relative height before conversion back to float.
        elevation[i]=float((int(std::clamp(128+z*6.,0.,255.))-128)/6.);
    }
    void rectangle(std::array<int,4> box,Rgba c,double z=0) {
        for(int y=std::max(0,box[1]);y<=std::min(height-1,box[3]);++y)
            for(int x=std::max(0,box[0]);x<=std::min(width-1,box[2]);++x)pixel(x,y,c,z);
    }
    void ellipse(std::array<int,4> box,Rgba c,double z=0) {
        // Pillow 11.3 Draw.c's doubled integer lattice and nearest-curve
        // stepping, specialised to a filled ellipse (no inner outline).
        const int a=box[2]-box[0],b=box[3]-box[1];
        if(a<0||b<0||a+b==0)return;
        const std::int64_t a2=std::int64_t(a)*a,b2=std::int64_t(b)*b;
        const auto delta=[&](int x,int y){return std::abs(a2*y*y+b2*x*x-a2*b2);};
        int x=a,y=b%2,previous=-1;
        while(true){
            if(y!=previous){
                for(int sign:{-1,1}){
                    const int row=box[1]+(sign*y+b)/2;
                    for(int col=std::max(0,box[0]+(a-x)/2);col<=std::min(width-1,box[0]+(a+x)/2);++col)pixel(col,row,c,z);
                }
                previous=y;
            }
            if(x==a%2&&y==b)break;
            int nx=x,ny=y+2;auto error=delta(nx,ny);
            if(nx>1){
                auto next=delta(x-2,y+2);
                if(error>next){nx=x-2;ny=y+2;error=next;}
                next=delta(x-2,y);
                if(error>next){nx=x-2;ny=y;}
            }
            x=nx;y=ny;
        }
    }
    void line(std::span<const Point> points,Rgba c,int thickness=2,double z=0) {
        for(std::size_t i=1;i<points.size();++i){
            const auto a=points[i-1],b=points[i];
            if(thickness==1){
                // Integer scan conversion: the tie goes towards the next row/column.
                int x=int(a.x),y=int(a.y),dx=std::abs(int(b.x)-x),dy=std::abs(int(b.y)-y);
                const int sx=b.x>=a.x?1:-1,sy=b.y>=a.y?1:-1;
                const bool horizontal=dx>dy;
                int error=horizontal?2*dy-dx:2*dx-dy;
                const int count=std::max(dx,dy);
                for(int n=0;n<count;++n){
                    pixel(x,y,c,z);
                    if(horizontal){if(error>=0){y+=sy;error-=2*dx;}error+=2*dy;x+=sx;}
                    else{if(error>=0){x+=sx;error-=2*dy;}error+=2*dx;y+=sy;}
                }
                if(i==points.size()-1)pixel(int(b.x),int(b.y),c,z);
                continue;
            }
            const double dx=b.x-a.x,dy=b.y-a.y,length=std::hypot(dx,dy);
            if(length==0){pixel(int(a.x),int(a.y),c,z);continue;}
            const auto up=[](double v){return int(v>=0?std::floor(v+.5):-std::floor(std::abs(v)+.5));};
            const auto down=[](double v){return int(v>=0?std::ceil(v-.5):-std::ceil(std::abs(v)-.5));};
            const double half=(thickness-1)*.5;
            const double ratioMax=up(half)/length,ratioMin=down(half)/length;
            const int dxmin=down(ratioMin*dy),dxmax=down(ratioMax*dy);
            const int dymin=down(ratioMin*dx),dymax=down(ratioMax*dx);
            const std::array<Point,4> v{{{a.x-dxmin,a.y+dymax},{b.x-dxmin,b.y+dymax},
                                         {b.x+dxmax,b.y-dymin},{a.x+dxmax,a.y-dymin}}};
            int low=height,high=-1;for(auto p:v){low=std::min(low,int(p.y));high=std::max(high,int(p.y));}
            for(int row=std::max(0,low);row<=std::min(height-1,high);++row){
                float left=std::numeric_limits<float>::infinity(),right=-left;
                for(int edge=0;edge<4;++edge){
                    const auto p=v[edge],q=v[(edge+1)%4];
                    if(row<std::min(p.y,q.y)||row>std::max(p.y,q.y))continue;
                    if(p.y==q.y){left=std::min(left,float(std::min(p.x,q.x)));right=std::max(right,float(std::max(p.x,q.x)));}
                    else{const float slope=float((q.x-p.x)/(q.y-p.y));const float cross=float(row-p.y)*slope+float(p.x);left=std::min(left,cross);right=std::max(right,cross);}
                }
                if(std::isfinite(left))for(int col=std::max(0,up(left));col<=std::min(width-1,down(right));++col)pixel(col,row,c,z);
            }
        }
    }
    Raster resized(int w,int h) const {
        Raster result(w,h);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            const double sx=std::clamp((x+.5)*width/w-.5,0.,double(width-1));
            const double sy=std::clamp((y+.5)*height/h-.5,0.,double(height-1));
            const int x0=int(sx),y0=int(sy),x1=std::min(width-1,x0+1),y1=std::min(height-1,y0+1);
            const double fx=sx-x0,fy=sy-y0;
            const auto a=std::size_t(y0)*width+x0,b=std::size_t(y0)*width+x1,c=std::size_t(y1)*width+x0,d=std::size_t(y1)*width+x1;
            const auto mix=[&](double aa,double bb,double cc,double dd){return (aa*(1-fx)+bb*fx)*(1-fy)+(cc*(1-fx)+dd*fx)*fy;};
            const auto index=std::size_t(y)*w+x;
            for(int channel=0;channel<4;++channel)result.color[index][channel]=std::uint8_t(std::clamp(std::nearbyint(mix(color[a][channel],color[b][channel],color[c][channel],color[d][channel])),0.,255.));
            result.elevation[index]=float(mix(elevation[a],elevation[b],elevation[c],elevation[d]));
        }
        return result;
    }
};
}
