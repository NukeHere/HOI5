#pragma once
#include "prototype_core.hpp"
#include "rotate.hpp"
#include "resample.hpp"
#include "facilities.hpp"
#include <span>
#include <string>
#include <optional>
#include <map>
#include <tuple>
#include <stdexcept>
#include <functional>
namespace hoi5::visual {
struct FacilityPlacement {
    std::string kind;
    Cell cell;
    Point center;
    double scale=.44,angle{};
    int group=-1,mergeSize=1;
};
inline double coverageScale(double area){return .5+.5*std::clamp(area,0.,1.);}
inline std::array<int,4> facilityBounds(const FacilityPlacement& facility){
    const auto art=resizeFacility(rotateFacility(facilityBase(facility.kind),facility.angle),facility.scale);
    const int x=int(std::nearbyint(facility.center.x-art.width*.5)),y=int(std::nearbyint(facility.center.y-art.height*.5));
    return {x,y,x+art.width,y+art.height};
}
inline std::vector<FacilityPlacement> packFacilities(Cell cell,std::vector<std::pair<std::string,double>> requests,bool city,std::vector<FacilityPlacement> out={},const std::function<bool(std::array<int,4>)>& dryPlot={}){
    std::stable_sort(requests.begin(),requests.end(),[](const auto& a,const auto& b){return a.second>b.second;});
    std::vector<std::array<int,4>> occupied;for(const auto& item:out)occupied.push_back(facilityBounds(item));const auto center=hexCenter(cell);
    if(requests.empty())return out;
    const auto total=requests.size()+out.size();
    const double base=total==1&&!city?.42:std::min(.23,.42/std::sqrt(double(total)+int(city)));
    for(std::size_t i=0;i<requests.size();++i){
        double scale=base*coverageScale(requests[i].second);bool placed=false;
        for(int shrink=0;shrink<12&&!placed;++shrink){
            const int w=std::max(8,int(std::nearbyint(96*scale))),h=std::max(8,int(std::nearbyint(80*scale)));
            const double angle=(i*2.399963229728653);const Point preferred{city?std::cos(angle)*22:0,city?std::sin(angle)*22:0};
            double best=1e30;Point chosen{};std::array<int,4> chosenBox{};
            for(int dy=-28;dy<=28;dy+=2)for(int dx=-28;dx<=28;dx+=2){
                const int x0=int(std::nearbyint(center.x+dx-w*.5)),y0=int(std::nearbyint(center.y+dy-h*.5));const std::array<int,4> box{x0,y0,x0+w,y0+h};
                bool free=true;for(Point p:{Point{double(x0),double(y0)},Point{double(x0+w-1),double(y0)},Point{double(x0),double(y0+h-1)},Point{double(x0+w-1),double(y0+h-1)}})free&=insideHex(p,cell,38,2);
                if(!free)continue;
                if(dryPlot&&requests[i].first!="oilGasRig"&&requests[i].first!="port"&&!dryPlot(box))continue;
                for(const auto& b:occupied)if(box[0]<b[2]+2&&box[2]+2>b[0]&&box[1]<b[3]+2&&box[3]+2>b[1]){free=false;break;}
                if(!free)continue;
                const double score=std::pow(dx-preferred.x,2)+std::pow(dy-preferred.y,2);
                if(score<best){best=score;chosen={center.x+dx,center.y+dy};chosenBox=box;}
            }
            if(best<1e30){out.push_back({requests[i].first,cell,chosen,scale});occupied.push_back(chosenBox);placed=true;}
            else scale*=.85;
        }
        if(!placed)throw std::runtime_error("Visual facility packing could not fit cell");
    }
    return out;
}
inline void groupFacilities(std::span<FacilityPlacement> facilities) {
    std::vector<bool> visited(facilities.size());int group=0;
    std::map<std::tuple<std::string,int,int>,std::size_t> lookup;
    for(std::size_t i=0;i<facilities.size();++i)if(facilities[i].kind!="mixed")lookup[{facilities[i].kind,facilities[i].cell.q,facilities[i].cell.r}]=i;
    for(std::size_t start=0;start<facilities.size();++start){
        if(visited[start]||facilities[start].kind=="mixed")continue;
        std::vector<std::size_t> stack{start},members;visited[start]=true;
        while(!stack.empty()){
            const auto i=stack.back();stack.pop_back();members.push_back(i);
            for(const auto cell:hexNeighbors(facilities[i].cell)){
                const auto found=lookup.find({facilities[start].kind,cell.q,cell.r});
                if(found!=lookup.end()&&!visited[found->second]){visited[found->second]=true;stack.push_back(found->second);}
            }
        }
        for(auto i:members){facilities[i].group=group;facilities[i].mergeSize=int(members.size());}
        ++group;
    }
}
struct PortPlacement {FacilityPlacement facility;double pierWater{},quayLand{},score{};};
inline std::optional<PortPlacement> portPose(std::span<const float> sea,int width,int height,Point target,double scale=.42,double radius=38,Point mapOrigin={},std::optional<Cell> allowed={},const std::function<bool(const FacilityPlacement&)>& fits={}) {
    struct Candidate {double distance;int x,y;};
    std::vector<Candidate> candidates;
    int x0=0,y0=0,x1=width,y1=height;
    if(allowed){const auto center=hexCenter(*allowed,radius);x0=std::clamp(int(center.x-mapOrigin.x-radius)-1,0,width);x1=std::clamp(int(center.x-mapOrigin.x+radius)+2,0,width);y0=std::clamp(int(center.y-mapOrigin.y-radius)-1,0,height);y1=std::clamp(int(center.y-mapOrigin.y+radius)+2,0,height);}
    for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x)if(sea[y*width+x]>.02&&sea[y*width+x]<.98)
        candidates.push_back({std::pow(x+mapOrigin.x-target.x,2)+std::pow(y+mapOrigin.y-target.y,2),x,y});
    std::stable_sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a.distance<b.distance;});
    std::vector<Cell> cells;
    if(allowed)cells.push_back(*allowed);
    for(const auto p:candidates){const auto cell=hexAt({p.x+mapOrigin.x,p.y+mapOrigin.y},radius);
        if(allowed&&cell!=*allowed)continue;
        if(std::find(cells.begin(),cells.end(),cell)==cells.end())cells.push_back(cell);
        if(cells.size()==14)break;
    }
    const std::array<Point,4> tips{{{12,25},{12,55},{20,25},{20,55}}},shore{{{65,17},{81,20},{70,53},{83,58}}};
    const auto sample=[&](Point p){const int x=std::clamp(int(std::nearbyint(p.x-mapOrigin.x)),0,width-1),y=std::clamp(int(std::nearbyint(p.y-mapOrigin.y)),0,height-1);return sea[y*width+x];};
    std::optional<PortPlacement> best;
    for(const auto cell:cells){
        const auto center=hexCenter(cell,radius);
        const int reach=allowed?36:8,step=allowed?2:4;
        for(int dx=-reach;dx<=reach;dx+=step)for(int dy=-reach;dy<=reach;dy+=step){
            if(!allowed&&std::hypot(dx,dy)+24>std::sqrt(3.)*radius*.5-1)continue;
            const Point origin{center.x+dx,center.y+dy};
            if(allowed&&!insideHex(origin,cell,radius,-4))continue;
            for(int angle=0;angle<360;angle+=15){
                // float32 means are preserved for the sea samples used by NumPy.
                float wet=0,dry=0;
                for(auto p:tips)wet+=sample(transformFacilityPoint(p,origin,scale,angle));
                for(auto p:shore)dry+=1-sample(transformFacilityPoint(p,origin,scale,angle));
                wet*=.25f;dry*=.25f;
                if(allowed){
                    // The land-side quay belongs to this hex. Only the piers
                    // may extend into the actual neighbouring water tile.
                    bool landFits=true;for(auto p:shore)landFits&=insideHex(transformFacilityPoint(p,origin,scale,angle),cell,radius,.3);
                    if(!landFits)continue;
                }
                const double score=8*std::min(wet,dry)+wet+dry-std::hypot(origin.x-target.x,origin.y-target.y)*.001-std::hypot(dx,dy)*.002;
                if(!best||score>best->score){FacilityPlacement pose{"port",cell,origin,scale,double(angle)};if(fits&&!fits(pose))continue;best=PortPlacement{pose,wet,dry,score};}
            }
        }
    }
    if(allowed&&best&&(best->pierWater<=.7||best->quayLand<=.7))return std::nullopt;
    return best;
}
}
