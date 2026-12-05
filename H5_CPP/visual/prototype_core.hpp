#pragma once
// Direct translation of visual-preview/trails.py and world.py, v4.1.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>
#include <numbers>
#include <limits>

namespace hoi5::visual {
struct Point { double x{},y{}; };
struct Cell { int q{},r{}; bool operator==(const Cell&)const=default; };
inline Point hexCenter(Cell cell,double radius=38) {
    return {(cell.q+.5*(cell.r&1))*std::sqrt(3.)*radius,cell.r*radius*1.5};
}
inline Cell hexAt(Point point,double radius=38) {
    Cell best{};double distance=std::numeric_limits<double>::infinity();
    const int row=int(std::nearbyint(point.y/(radius*1.5)));
    for(int r=row-1;r<=row+1;++r){
        const int col=int(std::nearbyint(point.x/(std::sqrt(3.)*radius)-.5*(r&1)));
        for(int q=col-1;q<=col+1;++q){
            const auto c=hexCenter({q,r},radius);
            const double d=(c.x-point.x)*(c.x-point.x)+(c.y-point.y)*(c.y-point.y);
            if(d<distance){distance=d;best={q,r};}
        }
    }
    return best;
}
inline std::array<Cell,6> hexNeighbors(Cell cell) {
    const auto [q,r]=cell;const int s=r&1;
    return {{{q-1,r},{q+1,r},{q+s,r+1},{q+s-1,r+1},{q+s,r-1},{q+s-1,r-1}}};
}
inline bool insideHex(Point p,Cell cell,double radius=38,double margin=0) {
    const auto c=hexCenter(cell,radius);
    const double x=std::abs(p.x-c.x),y=std::abs(p.y-c.y),limit=std::sqrt(3.)*radius*.5-margin;
    return x<=limit&&.5*x+std::sqrt(3.)*.5*y<=limit;
}
inline Point transformFacilityPoint(Point p,Point origin,double scale,double angle) {
    p.x-=48;p.y-=40;angle*=std::numbers::pi/180.;
    return {(p.x*std::cos(angle)+p.y*std::sin(angle))*scale+origin.x,
        (-p.x*std::sin(angle)+p.y*std::cos(angle))*scale+origin.y};
}

// scene.py:smooth, including edge padding and the two separable convolution passes.
inline std::vector<float> gaussianSmooth(const std::vector<float>& input,int width,int height,double sigma) {
    const int radius=int(std::ceil(sigma*2.5));
    std::vector<float> kernel(radius*2+1),horizontal(input.size()),result(input.size());
    float sum=0;
    for(int k=-radius;k<=radius;++k)sum+=(kernel[k+radius]=float(std::exp(-k*k/(2*sigma*sigma))));
    for(auto& weight:kernel)weight/=sum;
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        float value=0;
        for(int k=-radius;k<=radius;++k)value+=kernel[k+radius]*input[y*width+std::clamp(x+k,0,width-1)];
        horizontal[y*width+x]=value;
    }
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        float value=0;
        for(int k=-radius;k<=radius;++k)value+=kernel[k+radius]*horizontal[std::clamp(y+k,0,height-1)*width+x];
        result[y*width+x]=value;
    }
    return result;
}
struct SmokePoint { double x{},y{},birth{}; };
struct TrailVertex { float x,y,nx,ny,birth,edge; };
class TrailHistory {
public:
    static constexpr double lifetime=6.4,interval=.10;
    std::array<std::deque<SmokePoint>,4> strips;
    long long last=-1;
    void update(double seconds,double width,double height) {
        const auto target=static_cast<long long>(std::floor(seconds/interval));
        if(target<last){ for(auto& s:strips)s.clear(); last=-1; }
        const auto first=std::max(last+1,target-static_cast<long long>(std::ceil(lifetime/interval)));
        for(auto sample=first;sample<=target;++sample){
            const double birth=sample*interval;
            for(int plane=0;plane<2;++plane){
                const double phase=birth*.115+plane*1.6;
                const Point position{(.48+std::sin(phase)*.285)*width,(.36+plane*.19+std::cos(phase)*.095)*height};
                Point forward{std::cos(phase)*.285*width,-std::sin(phase)*.095*height};
                const double length=std::hypot(forward.x,forward.y);
                forward.x/=length; forward.y/=length;
                const Point side{-forward.y,forward.x};
                for(int engine=0;engine<2;++engine){
                    const double offset=(engine*2-1)*3.;
                    strips[plane*2+engine].push_back({position.x-forward.x*18+side.x*offset,
                        position.y-forward.y*18+side.y*offset,birth});
                }
            }
        }
        last=target;
        for(auto& s:strips)while(!s.empty()&&seconds-s.front().birth>lifetime)s.pop_front();
    }
    std::vector<TrailVertex> vertices() const {
        std::vector<TrailVertex> result;
        for(const auto& strip:strips)for(std::size_t i=1;i<strip.size();++i){
            const auto& a=strip[i-1];const auto& b=strip[i];
            const double dx=b.x-a.x,dy=b.y-a.y,length=std::max(std::hypot(dx,dy),.001);
            const float nx=float(-dy/length),ny=float(dx/length);
            const auto append=[&](const SmokePoint& p,float edge){result.push_back({float(p.x),float(p.y),nx,ny,float(p.birth),edge});};
            append(a,-1);append(a,1);append(b,-1);append(b,-1);append(a,1);append(b,1);
        }
        return result;
    }
};

// Coverage is merged against immutable material, never multiplied into old colors.
inline float scorchCoverage(double distance,double radius,float water=0) {
    const double t=std::clamp(1-distance/(radius*1.1),0.,1.);
    return float(.40*t*t*(3-2*t)*(1-water));
}
inline std::array<std::uint8_t,3> scorchedColor(std::array<std::uint8_t,3> base,float coverage) {
    constexpr std::array<double,3> tint{.65,.78,.85};
    for(int i=0;i<3;++i)base[i]=static_cast<std::uint8_t>(std::nearbyint(base[i]*(1-coverage*tint[i])));
    return base;
}
}
