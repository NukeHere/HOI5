#pragma once
#include <SFML/Graphics.hpp>
#include <cmath>
#include <algorithm>
#include <numbers>
#include <string_view>
namespace hoi5::visual {
// Small cached overhead illustrations; no per-frame texture generation.
inline void artPolygon(sf::RenderTarget& target,std::initializer_list<sf::Vector2f> points,sf::Color color){
    sf::ConvexShape shape(points.size());std::size_t i=0;for(auto p:points)shape.setPoint(i++,p);shape.setFillColor(color);target.draw(shape);
}
inline void artBox(sf::RenderTarget& target,sf::Vector2f p,sf::Vector2f size,sf::Color color){sf::RectangleShape shape(size);shape.setPosition(p);shape.setFillColor(color);target.draw(shape);}
inline const sf::Texture& strategicRocketArt(){
    static const sf::Texture texture=[] {
        sf::RenderTexture target({128,256});target.clear(sf::Color::Transparent);
        artPolygon(target,{{53,165},{29,213},{50,204},{64,185},{78,204},{99,213},{75,165}},{72,86,88});
        artPolygon(target,{{53,67},{53,187},{57,207},{71,207},{75,187},{75,67},{69,35},{64,16},{59,35}},{190,202,198});
        artPolygon(target,{{53,67},{53,187},{58,201},{62,201},{62,41},{59,35}},{232,235,219});
        artPolygon(target,{{69,35},{75,67},{75,187},{70,203},{68,203},{68,44}},{104,124,128});
        artPolygon(target,{{55,60},{59,35},{64,16},{69,35},{73,60}},{48,62,70});
        artPolygon(target,{{57,49},{60,35},{64,23},{64,54}},{106,125,133});
        artBox(target,{53,93},{22,7},{136,63,46});artBox(target,{53,101},{22,2},{230,208,167});
        for(int y:{79,135,172})artBox(target,{54,float(y)},{20,2},{107,127,129});
        artBox(target,{61,116},{3,13},{64,80,87});artBox(target,{57,205},{14,8},{48,57,58});
        target.display();auto result=target.getTexture();result.setSmooth(true);return result;
    }();return texture;
}
enum class ProjectileArt { rocket,ballistic,cruise,bomb,interceptor };
inline ProjectileArt projectileArt(std::string_view type) {
    if(type=="ballistic_missile" || type=="heavy_strategic_missile")return ProjectileArt::ballistic;
    if(type=="cruise_missile")return ProjectileArt::cruise;
    if(type.find("bomb")!=std::string_view::npos || type=="bunker_buster")return ProjectileArt::bomb;
    return ProjectileArt::rocket;
}
struct ProjectilePose {sf::Vector2f point,direction;};
inline ProjectilePose projectilePose(sf::Vector2f launch,sf::Vector2f target,float fraction,ProjectileArt art) {
    const auto path=target-launch;
    const float t=std::clamp(fraction,0.f,1.f);
    float height=0.f,slope=0.f;
    if(art==ProjectileArt::cruise) {
        const float u=std::min(t/.22f,1.f),v=t>=1.f?1.f:std::max((t-.72f)/.28f,0.f);
        height=27.f*u*u*(3.f-2.f*u)*(1.f-v*v*v);
        slope=t<.22f?27.f*6.f*u*(1.f-u)/.22f:-27.f*3.f*v*v/.28f;
    } else if(art==ProjectileArt::bomb) {
        height=86.f*(1.f-t*t);slope=-172.f*t;
    } else if(art==ProjectileArt::interceptor) {
        height=95.f+12.f*t*(1.f-t);slope=12.f*(1.f-2.f*t);
    } else {
        const float peak=art==ProjectileArt::ballistic?std::clamp(path.length()*.34f,65.f,260.f):22.f;
        height=4.f*peak*t*(1.f-t);slope=4.f*peak*(1.f-2.f*t);
    }
    return {launch+path*t-sf::Vector2f{0,height},path-sf::Vector2f{0,slope}};
}
inline const sf::Texture& cruiseMissileArt(){
    static const sf::Texture texture=[] {
        sf::RenderTexture target({128,256});target.clear(sf::Color::Transparent);
        artPolygon(target,{{58,142},{12,181},{12,192},{58,174},{70,174},{116,192},{116,181},{70,142}},{98,133,126});
        artPolygon(target,{{57,84},{36,112},{36,120},{57,108},{71,108},{92,120},{92,112},{71,84}},{124,155,147});
        artPolygon(target,{{64,29},{76,66},{76,203},{70,218},{58,218},{52,203},{52,66}},{174,199,186});
        artPolygon(target,{{64,38},{64,216},{57,209},{56,66}},{219,230,202});
        artPolygon(target,{{64,29},{72,52},{56,52}},{72,105,109});
        artBox(target,{57,158},{14,31},{69,94,99});
        artBox(target,{60,161},{8,22},{48,68,76});
        artBox(target,{58,199},{12,11},{212,146,69});
        target.display();auto result=target.getTexture();result.setSmooth(true);return result;
    }();return texture;
}
inline const sf::Texture& bombArt(){
    static const sf::Texture texture=[] {
        sf::RenderTexture target({128,256});target.clear(sf::Color::Transparent);
        artPolygon(target,{{54,150},{29,206},{48,197},{64,170},{80,197},{99,206},{74,150}},{118,131,95});
        artPolygon(target,{{64,55},{81,77},{86,108},{81,145},{72,171},{56,171},{47,145},{42,108},{47,77}},{126,144,99});
        artPolygon(target,{{63,57},{63,164},{54,160},{47,132},{46,105},{51,77}},{187,186,128});
        artBox(target,{44,104},{40,6},{228,177,71});
        artBox(target,{56,176},{16,9},{64,77,64});
        target.display();auto result=target.getTexture();result.setSmooth(true);return result;
    }();return texture;
}
inline const sf::Texture& missileLauncherArt(){
    static const sf::Texture texture=[] {
        sf::RenderTexture target({256,160});target.clear(sf::Color::Transparent);
        artPolygon(target,{{20,62},{219,62},{240,79},{240,132},{32,132},{20,116}},{0,0,0,52});
        for(int x:{39,76,122,165,207})for(int y:{48,111}){
            artBox(target,{float(x),float(y)},{23,19},{27,34,32});artBox(target,{float(x+3),float(y+3)},{17,4},{61,68,58});
        }
        artPolygon(target,{{24,63},{218,63},{235,78},{235,111},{24,111}},{63,78,56});
        artBox(target,{26,65},{177,6},{140,151,108});artBox(target,{26,102},{207,9},{44,57,44});
        // Forward cab, windscreen, side windows and paired lamps.
        artPolygon(target,{{193,63},{222,63},{235,78},{235,104},{193,104}},{125,140,99});
        artBox(target,{216,70},{12,26},{37,60,67});artBox(target,{216,70},{3,26},{135,170,165});
        artBox(target,{197,66},{14,6},{49,77,78});artBox(target,{197,96},{14,5},{49,77,78});
        artBox(target,{232,66},{4,7},{223,216,157});artBox(target,{232,98},{4,7},{223,216,157});
        artBox(target,{32,73},{164,25},{44,58,43});
        // Long raised missile cradle with a pointed ballistic missile.
        artPolygon(target,{{32,76},{47,66},{163,66},{187,80},{163,94},{47,94},{32,86}},{172,180,144});
        artPolygon(target,{{47,68},{163,68},{184,80},{47,80}},{204,208,173});
        artPolygon(target,{{47,82},{184,82},{162,94},{47,94}},{99,119,83});
        artPolygon(target,{{163,66},{188,80},{163,94}},{48,63,64});
        for(int x:{58,101,145}){artBox(target,{float(x),67},{5,26},{73,88,61});artBox(target,{float(x),67},{5,5},{162,171,127});}
        artBox(target,{31,76},{15,13},{34,45,36});artBox(target,{34,78},{6,8},{111,128,100});
        target.display();auto result=target.getTexture();result.setSmooth(true);return result;
    }();return texture;
}
inline void drawMissileLauncher(sf::RenderTarget& target,sf::Vector2f position,float scale=1,sf::Angle heading=sf::degrees(-25)){
    sf::Sprite sprite(missileLauncherArt());sprite.setOrigin({128,80});sprite.setPosition(position);sprite.setScale({.30f*scale,.30f*scale});sprite.setRotation(heading);target.draw(sprite);
}
inline void drawStrategicRocket(sf::RenderTarget& target,sf::Vector2f position,sf::Vector2f direction,float scale,double seconds,
                               ProjectileArt art=ProjectileArt::rocket){
    const float length=std::max(.001f,std::hypot(direction.x,direction.y));direction/=length;const sf::Vector2f side{-direction.y,direction.x};
    const auto tail=position-direction*(44.f*scale);
    const float pulse=float(.9+.12*std::sin(seconds*24));
    if(art!=ProjectileArt::bomb) {
        const float exhaust=art==ProjectileArt::cruise?.44f:1.f;
        artPolygon(target,{tail+side*(3.7f*scale),tail-side*(3.7f*scale),tail-direction*(23.f*scale*pulse*exhaust)},{235,119,43,145});
        artPolygon(target,{tail+side*(2.2f*scale),tail-side*(2.2f*scale),tail-direction*(14.f*scale*pulse*exhaust)},{255,224,145,235});
    }
    sf::Sprite sprite(art==ProjectileArt::cruise?cruiseMissileArt():art==ProjectileArt::bomb?bombArt():strategicRocketArt());
    sprite.setOrigin({64,art==ProjectileArt::bomb?55.f:art==ProjectileArt::cruise?29.f:16.f});sprite.setPosition(position);sprite.setScale({.23f*scale,.23f*scale});
    sprite.setRotation(sf::radians(std::atan2(direction.y,direction.x)+std::numbers::pi_v<float>/2));target.draw(sprite);
}
}
