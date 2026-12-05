#pragma once
#include "world_surface.hpp"
#include "surface.hpp"
#include "noise_field.hpp"
#include <map>
#include <bit>
#include <queue>
#include <set>
#include <memory>
namespace hoi5::visual {
inline double visualLandHeight(const TileVisualInput& tile){
    const double height=std::max(0.,(tile.elevation-.25)*140+tile.ridge*22);
    const double phase=std::clamp((height-18)/47,0.,1.),blend=phase*phase*(3-2*phase);
    return height*(.55+1.05*blend);
}
struct StreamSegment {Point a,b;double along{},length{},total{},levelA{},levelB{};bool tributary=false;};
struct StreamSample {double distance=1e30,across{},along{},width{},level{},river=0;};
struct TerrainNetwork {
    // Shared world-aligned field, filtered before chunk sampling.
    int heightX{},heightY{},heightWidth{},heightRows{};
    bool border=false;Point low{},high{};std::uint64_t fieldRevision=1469598103934665603ull;
    double edgeDistance(Point p)const{return std::max({low.x-p.x,low.y-p.y,p.x-high.x,p.y-high.y});}
    double edgeBlend(Point p)const{if(!border)return 0;const double t=std::clamp((edgeDistance(p)+85)/200,0.,1.);return t*t*(3-2*t);}
    bool intersects(Point origin,double extent)const{return border&&origin.x<high.x+420&&origin.y<high.y+420&&origin.x+extent>low.x-420&&origin.y+extent>low.y-420;}
    std::vector<float> baseHeight;
    double heightSample(int x,int y)const{return baseHeight[std::clamp(y-heightY,0,heightRows-1)*heightWidth+std::clamp(x-heightX,0,heightWidth-1)];}
    double landAt(Point p)const{
        if(baseHeight.empty())return 0;
        const double x=p.x/8-.5,y=p.y/8-.5;const int ix=int(std::floor(x)),iy=int(std::floor(y));const double u=x-ix,v=y-iy;
        return (heightSample(ix,iy)*(1-u)+heightSample(ix+1,iy)*u)*(1-v)+(heightSample(ix,iy+1)*(1-u)+heightSample(ix+1,iy+1)*u)*v;
    }
    std::vector<RidgeSegment> ridges;
    std::vector<StreamSegment> streams;
    std::vector<std::vector<Point>> roads;
    struct RoadSegment {Point a,b;};std::vector<RoadSegment> roadSegments;
    std::map<std::pair<int,int>,std::vector<int>> roadBins;
    std::map<std::pair<int,int>,std::uint64_t> roadSignatures;
    double roadDistance(Point p)const{
        double best=1e30;const auto found=roadBins.find({int(std::floor(p.x/32)),int(std::floor(p.y/32))});if(found==roadBins.end())return best;
        for(int i:found->second){const auto& s=roadSegments[i];const double dx=s.b.x-s.a.x,dy=s.b.y-s.a.y,denom=dx*dx+dy*dy;if(denom<=0)continue;const double t=std::clamp(((p.x-s.a.x)*dx+(p.y-s.a.y)*dy)/denom,0.,1.);best=std::min(best,std::hypot(p.x-s.a.x-dx*t,p.y-s.a.y-dy*t));}return best;
    }
    std::set<std::pair<int,int>> protectedCells;
    std::map<std::pair<int,int>,std::vector<int>> ridgeBins,streamBins;
    std::vector<float> zeroCrests;
    static constexpr int bin=128;
    void index(){
        roadBins.clear();roadSegments.clear();for(const auto& road:roads)for(std::size_t n=1;n<road.size();++n){const auto a=road[n-1],b=road[n];const int i=int(roadSegments.size());roadSegments.push_back({a,b});for(int y=int(std::floor((std::min(a.y,b.y)-5)/32));y<=int(std::floor((std::max(a.y,b.y)+5)/32));++y)for(int x=int(std::floor((std::min(a.x,b.x)-5)/32));x<=int(std::floor((std::max(a.x,b.x)+5)/32));++x)roadBins[{x,y}].push_back(i);}
        ridgeBins.clear();streamBins.clear();zeroCrests.assign(ridges.size()+1,0);
        for(std::size_t n=1;n<zeroCrests.size();++n){const double c=zeroCrests[n-1];zeroCrests[n]=float(c+std::pow(std::max(5-c,0.),2)/20);}
        const auto insert=[](auto& bins,int i,Point a,Point b,double support){
            for(int y=int(std::floor((std::min(a.y,b.y)-support)/bin));y<=int(std::floor((std::max(a.y,b.y)+support)/bin));++y)
                for(int x=int(std::floor((std::min(a.x,b.x)-support)/bin));x<=int(std::floor((std::max(a.x,b.x)+support)/bin));++x)bins[{x,y}].push_back(i);
        };
        for(int i=0;i<int(ridges.size());++i)insert(ridgeBins,i,ridges[i].a,ridges[i].b,std::max(ridges[i].az,ridges[i].bz)/.75);
        for(int i=0;i<int(streams.size());++i)insert(streamBins,i,streams[i].a,streams[i].b,42);
    }
    float ridgeAt(Point p)const{
        if(ridges.empty())return 0;
        const auto zero=[&](float c,std::size_t n){
            if(c==0)return zeroCrests[n];
            for(std::size_t k=0;k<n&&c<5;++k){const float next=float(c+std::pow(5-double(c),2)/20);if(next==c)break;c=next;}return c;
        };
        const auto found=ridgeBins.find({int(std::floor(p.x/bin)),int(std::floor(p.y/bin))});
        if(found==ridgeBins.end())return zeroCrests.back();
        float crest=0;std::size_t next=0;bool positive=false;
        for(int i:found->second){
            const auto& s=ridges[i];
            const double vx=s.b.x-s.a.x,vy=s.b.y-s.a.y,denom=vx*vx+vy*vy;
            if(denom>0){const double x=p.x-s.a.x,y=p.y-s.a.y,t=std::clamp((x*vx+y*vy)/denom,0.,1.);
                const double candidate=std::max(0.,s.az*(1-t)+s.bz*t-std::hypot(x-vx*t,y-vy*t)*.75);
                if(!positive){if(candidate==0){next=std::size_t(i)+1;continue;}crest=zeroCrests[i];positive=true;}
                else crest=zero(crest,std::size_t(i)-next);
                crest=float(std::max(double(crest),candidate)+std::pow(std::max(5-std::abs(crest-candidate),0.),2)/20);
            }
            next=std::size_t(i)+1;
        }
        return positive?zero(crest,ridges.size()-next):zeroCrests.back();
    }
    StreamSample streamAt(Point p)const{
        StreamSample out;const auto found=streamBins.find({int(std::floor(p.x/bin)),int(std::floor(p.y/bin))});if(found==streamBins.end())return out;
        for(int i:found->second){const auto& s=streams[i];const double vx=(s.b.x-s.a.x)/s.length,vy=(s.b.y-s.a.y)/s.length;
            const double x=p.x-s.a.x,y=p.y-s.a.y,t=std::clamp(x*vx+y*vy,0.,s.length),distance=std::hypot(x-vx*t,y-vy*t);
            const double along=s.along+t,mouth=s.tributary?0.:std::clamp((along-(s.total-55))/55,0.,1.);
            const double width=3+2*std::clamp(along/std::max(s.total,1.),0.,1.)+mouth*mouth*(3-2*mouth)*5;
            const double signedDistance=distance-width;
            if(signedDistance<out.distance){const double ocean=s.tributary?0.:std::clamp((along-(s.total-20))/30,0.,1.);out={signedDistance,x*vy-y*vx,along,width,s.levelA+(s.levelB-s.levelA)*t/s.length,1-ocean*ocean*(3-2*ocean)};}
        }
        return out;
    }
};
inline std::vector<Point> roundedRoute(std::vector<Point> points){
    if(points.size()<2)return points;
    // scene.py:road_route, two endpoint-preserving Chaikin passes.
    for(int pass=0;pass<2;++pass){std::vector<Point> out{points.front()};for(std::size_t i=1;i<points.size();++i){const auto a=points[i-1],b=points[i];out.push_back({a.x*.75+b.x*.25,a.y*.75+b.y*.25});out.push_back({a.x*.25+b.x*.75,a.y*.25+b.y*.75});}out.push_back(points.back());points=std::move(out);}return points;
}
inline std::shared_ptr<TerrainNetwork> buildTerrainNetwork(std::span<const TileVisualInput> tiles){
    auto out=std::make_shared<TerrainNetwork>();if(tiles.empty())return out;
    std::map<std::pair<int,int>,int> lookup;
    std::vector<double> levels(tiles.size());std::vector<bool> built(tiles.size());
    for(int i=0;i<int(tiles.size());++i){const auto& tile=tiles[i];for(double value:{tile.elevation,tile.ridge,tile.water}){out->fieldRevision^=std::bit_cast<std::uint64_t>(value);out->fieldRevision*=1099511628211ull;}lookup[{tile.cell.q,tile.cell.r}]=i;levels[i]=tile.water>.55?0:visualLandHeight(tile);for(double area:tile.area)built[i]=built[i]||area>0;}
    double minX=1e30,minY=1e30,maxX=-1e30,maxY=-1e30;
    for(const auto& tile:tiles){const auto p=hexCenter(tile.cell);minX=std::min(minX,p.x);minY=std::min(minY,p.y);maxX=std::max(maxX,p.x);maxY=std::max(maxY,p.y);}
    out->border=tiles.size()>=400;out->low={minX-33,minY-38};out->high={maxX+33,maxY+38};
    const double padding=out->border?450:110;
    out->heightX=int(std::floor((minX-padding)/8));out->heightY=int(std::floor((minY-padding)/8));
    out->heightWidth=int(std::ceil((maxX+padding)/8))-out->heightX+1;out->heightRows=int(std::ceil((maxY+padding)/8))-out->heightY+1;
    out->baseHeight.resize(std::size_t(out->heightWidth)*out->heightRows);std::vector<float> weights(out->baseHeight.size());
    constexpr double support=38*2.2;
    for(int i=0;i<int(tiles.size());++i){const auto center=hexCenter(tiles[i].cell);const double z=tiles[i].water>.55?-(2+(tiles[i].water-.55)*50):levels[i];
        for(int y=std::max(0,int((center.y-support)/8)-out->heightY);y<std::min(out->heightRows,int((center.y+support)/8)-out->heightY+1);++y)
            for(int x=std::max(0,int((center.x-support)/8)-out->heightX);x<std::min(out->heightWidth,int((center.x+support)/8)-out->heightX+1);++x){
                const double dx=(x+out->heightX+.5)*8-center.x,dy=(y+out->heightY+.5)*8-center.y,k=std::max(0.,1-(dx*dx+dy*dy)/(support*support));const float w=float(k*k*k);const auto n=y*out->heightWidth+x;weights[n]+=w;out->baseHeight[n]+=float(z)*w;
            }
    }
    for(std::size_t i=0;i<weights.size();++i)out->baseHeight[i]/=std::max(weights[i],.0001f);
    out->baseHeight=gaussianSmooth(out->baseHeight,out->heightWidth,out->heightRows,18./8);
    if(out->border){
        const auto noise=[](Point p,double spacing,int seed){const double x=p.x/spacing,y=p.y/spacing;const int ix=int(std::floor(x)),iy=int(std::floor(y));const double u=x-ix,v=y-iy,a=u*u*(3-2*u),b=v*v*(3-2*v);return (visualHash(ix,iy,seed)*(1-a)+visualHash(ix+1,iy,seed)*a)*(1-b)+(visualHash(ix,iy+1,seed)*(1-a)+visualHash(ix+1,iy+1,seed)*a)*b;};
        for(int y=0;y<out->heightRows;++y)for(int x=0;x<out->heightWidth;++x){const Point p{(x+out->heightX+.5)*8,(y+out->heightY+.5)*8};const double blend=out->edgeBlend(p);if(blend<=0)continue;
            const double warp=noise(p,260,710)*150;const Point q{p.x+warp,p.y-warp*.65};
            const double trunk=1-std::abs(noise(q,175,711)*2-1),spur=1-std::abs(noise(q,68,712)*2-1);
            const double target=105+150*trunk*trunk+42*spur*spur;auto& z=out->baseHeight[y*out->heightWidth+x];z=float(z*(1-blend)+target*blend);
        }
        out->baseHeight=gaussianSmooth(out->baseHeight,out->heightWidth,out->heightRows,8./8);
    }
    struct Peak {Point p;double z;};std::vector<Peak> peaks;
    for(int y=int(std::floor(minY/155));y<=int(std::ceil(maxY/155));++y)for(int x=int(std::floor(minX/155));x<=int(std::ceil(maxX/155));++x){
        const Point p{(x+.5)*155+(visualHash(x,y,301)-.5)*118,(y+.5)*155+(visualHash(x,y,302)-.5)*118};const double z=out->landAt(p);
        if(z>34)peaks.push_back({p,z*(.95+.18*visualHash(x,y,303))});
    }
    std::map<std::pair<int,int>,std::vector<int>> peakBins;
    for(int i=0;i<int(peaks.size());++i)peakBins[{int(std::floor(peaks[i].p.x/270)),int(std::floor(peaks[i].p.y/270))}].push_back(i);
    for(std::size_t i=0;i<peaks.size();++i){const auto& a=peaks[i];std::vector<std::pair<double,int>> neighbors;
        const int bx=int(std::floor(a.p.x/270)),by=int(std::floor(a.p.y/270));
        for(int y=by-1;y<=by+1;++y)for(int x=bx-1;x<=bx+1;++x){const auto bin=peakBins.find({x,y});if(bin==peakBins.end())continue;
            for(int j:bin->second)if(j!=int(i)){const auto& b=peaks[j];const double d=std::hypot(a.p.x-b.p.x,a.p.y-b.p.y);if(d<270&&b.z>a.z)neighbors.push_back({d,j});}}
        std::sort(neighbors.begin(),neighbors.end());
        if(!neighbors.empty()){const auto& b=peaks[neighbors.front().second];out->ridges.push_back({a.p,b.p,a.z,b.z});}
        const double angle=visualHash(int(i),17,304)*2*std::numbers::pi,length=70+visualHash(int(i),19,305)*65;
        out->ridges.push_back({a.p,{a.p.x+length*std::cos(angle),a.p.y+length*std::sin(angle)},a.z,a.z*.28});
    }
    for(int i=0;i<int(tiles.size());++i)if(tiles[i].water<=.55)levels[i]=std::max(0.,out->landAt(hexCenter(tiles[i].cell)));
    // A real campaign has no river topology field. Derive visual drainage once
    // from its real elevations/water, retaining gameplay hex classifications.
    // Plot placement subsequently consumes the water mask. Hydrology itself
    // stays identical after save/load and does not reroute when a city grows.
    using Node=std::pair<double,int>;std::priority_queue<Node,std::vector<Node>,std::greater<Node>> open;
    std::vector<double> fill(tiles.size(),std::numeric_limits<double>::infinity());std::vector<int> parent(tiles.size(),-1);
    for(int i=0;i<int(tiles.size());++i)if(tiles[i].water>.55){fill[i]=0;open.push({0,i});}
    while(!open.empty()){const auto [height,i]=open.top();open.pop();if(height!=fill[i])continue;
        for(auto cell:hexNeighbors(tiles[i].cell)){const auto it=lookup.find({cell.q,cell.r});if(it==lookup.end())continue;const int j=it->second;
            const double next=std::max(levels[j],height+.001);if(next<fill[j]){fill[j]=next;parent[j]=i;open.push({next,j});}
        }
    }
    std::vector<int> sources;for(int i=0;i<int(tiles.size());++i)if(levels[i]>48&&parent[i]>=0)sources.push_back(i);
    std::stable_sort(sources.begin(),sources.end(),[&](int a,int b){return levels[a]>levels[b];});
    std::vector<Point> heads;std::set<int> used;const int limit=std::clamp(int(tiles.size()/250),2,18);
    for(int source:sources){
        const auto head=hexCenter(tiles[source].cell);bool near=false;for(auto p:heads)near|=std::hypot(head.x-p.x,head.y-p.y)<185;if(near)continue;
        std::vector<int> route;std::set<int> seen;int i=source;
        while(i>=0&&seen.insert(i).second){route.push_back(i);if(tiles[i].water>.55||used.contains(i))break;i=parent[i];}
        const bool tributary=used.contains(route.back())&&tiles[route.back()].water<=.55;
        if(route.size()<4||(!tributary&&tiles[route.back()].water<=.55))continue;
        std::vector<Point> points;for(int id:route)points.push_back(hexCenter(tiles[id].cell));
        if(tributary){const Point join=points.back();double nearest=1e30;Point projected=join;
            for(const auto& segment:out->streams){const double dx=segment.b.x-segment.a.x,dy=segment.b.y-segment.a.y,t=std::clamp(((join.x-segment.a.x)*dx+(join.y-segment.a.y)*dy)/(segment.length*segment.length),0.,1.);const Point p{segment.a.x+dx*t,segment.a.y+dy*t};const double d=std::hypot(p.x-join.x,p.y-join.y);if(d<nearest){nearest=d;projected=p;}}
            points.back()=projected;
        }
        points=roundedRoute(std::move(points));
        double total=0;for(std::size_t k=1;k<points.size();++k)total+=std::hypot(points[k].x-points[k-1].x,points[k].y-points[k-1].y);
        if(total<200)continue;
        // Resample and bend long straight runs; the endpoint envelope keeps
        // springs, mouths and tributary joins fixed rather than opening gaps.
        std::vector<Point> bent{points.front()};double traversed=0;
        const double phase=visualHash(tiles[source].cell.q,tiles[source].cell.r,412)*2*std::numbers::pi;
        for(std::size_t k=1;k<points.size();++k){const auto a=points[k-1],b=points[k];const double dx=b.x-a.x,dy=b.y-a.y,d=std::hypot(dx,dy);if(d<.001)continue;
            const int steps=std::max(1,int(std::ceil(d/6)));
            for(int j=1;j<=steps;++j){const double f=double(j)/steps,arc=traversed+d*f,envelope=std::pow(std::sin(std::numbers::pi*arc/total),2),offset=9*envelope*std::sin(arc/36+phase);
                bent.push_back({a.x+dx*f-dy/d*offset,a.y+dy*f+dx/d*offset});}
            traversed+=d;
        }
        points=std::move(bent);total=0;for(std::size_t k=1;k<points.size();++k)total+=std::hypot(points[k].x-points[k-1].x,points[k].y-points[k-1].y);
        double along=0,level=levels[source]-1.6;
        const auto sampleLevel=[&](Point p){return std::max(0.,out->landAt(p)-1.6);};
        for(std::size_t k=1;k<points.size();++k){const auto a=points[k-1],b=points[k];const double length=std::hypot(b.x-a.x,b.y-a.y);if(length<=.001)continue;
            const double next=std::min(level,sampleLevel(b));out->streams.push_back({a,b,along,length,total,level,next,tributary});along+=length;level=next;
        }
        used.insert(route.begin(),route.end());heads.push_back(head);if(int(heads.size())>=limit)break;
    }
    out->index();
    // scene.py:road_route. Route nearby real settlements/sites with its coarse
    // A* slope costs and endpoint-preserving Chaikin smoothing.
    std::vector<int> sites;for(int i=0;i<int(tiles.size());++i)if(built[i]&&tiles[i].water<=.55)sites.push_back(i);
    std::map<std::pair<int,int>,std::vector<int>> siteBins;for(int i:sites){const auto p=hexCenter(tiles[i].cell);siteBins[{int(std::floor(p.x/215)),int(std::floor(p.y/215))}].push_back(i);}
    std::set<std::pair<int,int>> links;
    for(int i:sites){std::vector<std::pair<double,int>> neighbors;const auto a=hexCenter(tiles[i].cell);const int bx=int(std::floor(a.x/215)),by=int(std::floor(a.y/215));
        for(int y=by-1;y<=by+1;++y)for(int x=bx-1;x<=bx+1;++x){const auto bin=siteBins.find({x,y});if(bin==siteBins.end())continue;for(int j:bin->second)if(j!=i){const auto b=hexCenter(tiles[j].cell);const double d=std::hypot(a.x-b.x,a.y-b.y);if(d<215)neighbors.push_back({d,j});}}
        std::sort(neighbors.begin(),neighbors.end());for(std::size_t n=0;n<std::min<std::size_t>(2,neighbors.size());++n)links.insert(std::minmax(i,neighbors[n].second));
    }
    for(auto [i,j]:links){const auto start=hexCenter(tiles[i].cell),end=hexCenter(tiles[j].cell);constexpr double step=10;
        const int x0=int(std::floor((std::min(start.x,end.x)-70)/step)),y0=int(std::floor((std::min(start.y,end.y)-70)/step));
        const int w=int(std::ceil((std::max(start.x,end.x)+70)/step))-x0+1,h=int(std::ceil((std::max(start.y,end.y)+70)/step))-y0+1;
        const auto node=[&](Point p){return (int(std::round(p.y/step))-y0)*w+int(std::round(p.x/step))-x0;};const int a=node(start),b=node(end);
        std::vector<double> cost(w*h),best(w*h,1e30);std::vector<int> parentRoad(w*h,-1);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){const Point p{(x+x0)*step,(y+y0)*step};const double gx=(out->landAt({p.x+step,p.y})-out->landAt({p.x-step,p.y}))/(2*step),gy=(out->landAt({p.x,p.y+step})-out->landAt({p.x,p.y-step}))/(2*step);const auto cell=hexAt(p);const auto tile=lookup.find({cell.q,cell.r});const bool sea=tile==lookup.end()||tiles[tile->second].water>.55;
            cost[y*w+x]=sea?10000:1+(gx*gx+gy*gy)*18+std::max(0.,out->landAt(p))*.012+(out->streamAt(p).distance<0?7:0);}
        std::priority_queue<Node,std::vector<Node>,std::greater<Node>> heap;best[a]=0;heap.push({0,a});
        while(!heap.empty()){const auto [priority,n]=heap.top();heap.pop();if(n==b)break;const int x=n%w,y=n/w;
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){if((dx==0&&dy==0)||x+dx<0||x+dx>=w||y+dy<0||y+dy>=h)continue;const int next=(y+dy)*w+x+dx;const double value=best[n]+std::hypot(double(dx),double(dy))*(cost[n]+cost[next])*.5;
                if(value<best[next]){best[next]=value;parentRoad[next]=n;heap.push({value+std::hypot(double(next%w-b%w),double(next/w-b/w)),next});}}
        }
        if(parentRoad[b]<0||best[b]>1000)continue;std::vector<Point> route{end};for(int n=parentRoad[b];n!=a&&n>=0;n=parentRoad[n])route.push_back({(n%w+x0)*step,(n/w+y0)*step});route.push_back(start);std::reverse(route.begin(),route.end());out->roads.push_back(roundedRoute(std::move(route)));
    }
    out->index();
    // Only chunks touched by changed routes need a new cached surface.
    for(const auto& road:out->roadSegments){for(int y=int(std::floor((std::min(road.a.y,road.b.y)-533)/384));y<=int(std::floor((std::max(road.a.y,road.b.y)+149)/384));++y)
        for(int x=int(std::floor((std::min(road.a.x,road.b.x)-533)/384));x<=int(std::floor((std::max(road.a.x,road.b.x)+149)/384));++x){auto& hash=out->roadSignatures[{x,y}];for(double value:{road.a.x,road.a.y,road.b.x,road.b.y}){hash^=std::bit_cast<std::uint64_t>(value);hash*=1099511628211ull;}}}
    return out;
}
PreparedSurface prepareNetworkSurface(int width,int height,Point origin,std::span<const TileVisualInput> tiles,double pixelSize,const TerrainNetwork& network);
}
