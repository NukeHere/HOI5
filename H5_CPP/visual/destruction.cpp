#include "world_surface.hpp"
#include "resample.hpp"
#include <random>
namespace hoi5::visual {
namespace {
std::uint8_t channel(double value){return std::uint8_t(std::clamp(value,0.,255.));}
void damageObject(SurfaceWorld& world,int index){
    const auto& object=world.objects[index];const auto [x0,y0,x1,y1]=object.bounds;
    const int w=x1-x0,h=y1-y0;if(w<=0||h<=0)return;
    const double health=object.health;
    std::vector<std::uint8_t> coarse(25);for(int y=0;y<5;++y)for(int x=0;x<5;++x)coarse[y*5+x]=std::uint8_t(visualHash(x,y,object.seed)*255);
    const auto noise=resampleBytes(coarse,5,5,1,w,h,Filter::bilinear);
    Raster ruins(w,h);
    if(health<.3){
        if(object.kind=="tree"){
            const std::array<Point,2> branch{{{w*.48,h*.5},{w*.66,h*.72}}};ruins.line(branch,{62,49,32,220},1);
            ruins.ellipse({int(w*.4),int(h*.43),int(w*.6),int(h*.6)},{76,61,39,255});
        }else if(object.kind=="farms"){
            for(int y=2;y<h-2;y+=4){const std::array<Point,2> row{{{2.,double(y)},{double(w-2),double(y)}}};ruins.line(row,{68,63,38,190},1);}
        }else{
            if(w>=3&&h>=3){const Rgba wall{81,81,69,230};ruins.rectangle({1,1,w-2,1},wall);ruins.rectangle({1,h-2,w-2,h-2},wall);ruins.rectangle({1,1,1,h-2},wall);ruins.rectangle({w-2,1,w-2,h-2},wall);}
            std::mt19937 random(object.seed);
            for(int i=0;i<std::max(4,w*h/100);++i){
                const int x=std::uniform_int_distribution<int>(1,std::max(2,w-3)-1)(random),y=std::uniform_int_distribution<int>(1,std::max(2,h-3)-1)(random);
                const int r=std::uniform_int_distribution<int>(1,3)(random),c=std::uniform_int_distribution<int>(75,128)(random);
                const std::array<Point,3> points{{{double(x),double(y)},{double(std::min(w-1,x+r*2)),double(y+1)},{double(std::min(w-1,x+r)),double(std::min(h-1,y+r*2))}}};
                const auto edge=[](Point a,Point b,Point p){return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);};
                for(int py=0;py<h;++py)for(int px=0;px<w;++px){const Point p{double(px),double(py)};const double a=edge(points[0],points[1],p),b=edge(points[1],points[2],p),d=edge(points[2],points[0],p);
                    if((a>=0&&b>=0&&d>=0)||(a<=0&&b<=0&&d<=0))ruins.pixel(px,py,{channel(c),channel(c-3),channel(c-11),240},0);
                }
            }
        }
    }
    for(int y=std::max(0,y0);y<std::min(world.surface.height,y1);++y)for(int x=std::max(0,x0);x<std::min(world.surface.width,x1);++x){
        const auto i=std::size_t(y)*world.surface.width+x;if(world.ids[i]!=index)continue;
        const int px=x-x0,py=y-y0,local=py*w+px;const double grain=noise[local]/255.;
        auto& color=world.surface.color[i];auto& height=world.surface.elevation[i];const auto source=color;
        const float ground=world.groundHeight[i];
        if(health>=.3&&(object.kind=="city"||object.kind=="village")){
            const double radius=(1-health)*std::min(w,h)*.65;
            if(std::pow(px-w*.53,2)+std::pow(py-h*.40,2)<radius*radius){color={61,62,53,0};height=ground+1.5f;}
        }else if(health>=.3){
            double u=double(px)/std::max(1,w-1),v=double(py)/std::max(1,h-1);if(object.seed&1)u=1-u;if(object.seed&2)v=1-v;
            const double rank=std::clamp(u*.44+v*.35+grain*.32-.06,0.,1.),threshold=(1-health)*1.12;
            const bool raised=height-ground>1.3f,broken=rank<threshold&&(raised||object.kind=="farms");
            if(object.kind=="tree"){
                for(int c=0;c<3;++c)color[c]=channel(source[c]*health+std::array{102,91,53}[c]*(1-health));
                if(broken)color=world.groundColor[i];
            }else{
                if(broken)for(int c=0;c<3;++c)color[c]=channel(world.groundColor[i][c]*.4+std::array{128,123,107}[c]*.6+(grain-.5)*18);
                if(raised&&rank>=threshold&&rank<threshold+.07)for(int c=0;c<3;++c)color[c]=channel(source[c]*.63);
                if(broken&&grain>.54)for(int c=0;c<3;++c)color[c]=channel(source[c]*.73);
            }
            if(broken)height=ground+.5f+float(grain)*1.3f;
        }else{
            color=world.groundColor[i];height=ground;
            const auto art=ruins.color[local];if(art[3]>0){color={art[0],art[1],art[2],color[3]};height=ground+(object.kind=="tree"?1.1f:2.f);}
        }
    }
}
}
void applySurfaceDamage(SurfaceWorld& world,Point origin,double pixelSize,std::span<const TileVisualInput> tiles){
    std::vector<GroundScar> scars;std::map<std::pair<int,int>,const TileVisualInput*> lookup;
    for(const auto& tile:tiles){lookup[{tile.cell.q,tile.cell.r}]=&tile;for(const auto& scar:tile.scars)scars.push_back(scar);}
    if(!scars.empty()){
        ScorchLayer scorch(world.surface.width,world.surface.height,world.groundColor);
        for(const auto& scar:scars)scorch.hit({(scar.position.x-origin.x)/pixelSize,(scar.position.y-origin.y)/pixelSize},blastRadius(scar.kind)/pixelSize,world.groundColor);
        for(std::size_t i=0;i<world.ids.size();++i)if(world.ids[i]<0)world.surface.color[i]=world.groundColor[i];
    }
    for(int index=0;index<int(world.objects.size());++index){
        auto& object=world.objects[index];const Point point{origin.x+object.center.x*pixelSize,origin.y+object.center.y*pixelSize};
        double health=1;
        if(object.kind=="tree")for(const auto& scar:scars){const double distance=std::hypot(point.x-scar.position.x,point.y-scar.position.y),radius=blastRadius(scar.kind);
            if(distance<radius){double damage=std::min(1.,(1-distance/radius)*1.6+(scar.kind==2?.6:.25));damage*=std::min(1.,radius/std::max(object.bounds[2]-object.bounds[0],object.bounds[3]-object.bounds[1])*1.6);health=std::max(0.,health-damage*1.6);}
        }else{
            const auto cell=object.ownerCell.value_or(hexAt(point));const auto tile=lookup.find({cell.q,cell.r});const auto kind=std::find(buildingKinds.begin(),buildingKinds.end(),object.kind);
            if(tile!=lookup.end()&&kind!=buildingKinds.end())health=std::clamp(tile->second->health[kind-buildingKinds.begin()],0.,1.);
        }
        object.health=float(health);if(health<1)damageObject(world,index);
    }
}
}
