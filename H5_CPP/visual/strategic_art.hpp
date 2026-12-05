#pragma once
#include <SFML/Graphics.hpp>
#include <cmath>
#include <algorithm>
#include <numbers>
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
inline void drawMissileLauncher(sf::RenderTarget& target,sf::Vector2f position,float scale=1){
    sf::Sprite sprite(missileLauncherArt());sprite.setOrigin({128,80});sprite.setPosition(position);sprite.setScale({.30f*scale,.30f*scale});sprite.setRotation(sf::degrees(-25));target.draw(sprite);
}
inline void drawStrategicRocket(sf::RenderTarget& target,sf::Vector2f position,sf::Vector2f direction,float scale,double seconds){
    const float length=std::max(.001f,std::hypot(direction.x,direction.y));direction/=length;const sf::Vector2f side{-direction.y,direction.x};
    const auto tail=position-direction*(44.f*scale);
    const float pulse=float(.9+.12*std::sin(seconds*24));
    artPolygon(target,{tail+side*(3.7f*scale),tail-side*(3.7f*scale),tail-direction*(23.f*scale*pulse)},{235,119,43,105});
    artPolygon(target,{tail+side*(2.2f*scale),tail-side*(2.2f*scale),tail-direction*(14.f*scale*pulse)},{255,224,145,225});
    sf::Sprite sprite(strategicRocketArt());sprite.setOrigin({64,16});sprite.setPosition(position);sprite.setScale({.23f*scale,.23f*scale});
    sprite.setRotation(sf::radians(std::atan2(direction.y,direction.x)+std::numbers::pi_v<float>/2));target.draw(sprite);
}
}
