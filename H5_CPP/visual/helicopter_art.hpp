#pragma once
#include <SFML/Graphics.hpp>
#include <stdexcept>
namespace hoi5::visual {
// Small native sprite in the same overhead, shaded style as the aircraft.
// Generated once; only the separate translucent rotor rotates each frame.
inline sf::Texture helicopterArt(){
    sf::RenderTexture canvas({256,256});canvas.setView(sf::View({64,64},{128,128}));canvas.clear(sf::Color::Transparent);
    const auto polygon=[&](std::initializer_list<sf::Vector2f> points,sf::Color color){sf::ConvexShape shape(points.size());std::size_t n=0;for(auto p:points)shape.setPoint(n++,p);shape.setFillColor(color);canvas.draw(shape);};
    polygon({{60,64},{68,64},{67,110},{64,118},{60,110}},{58,66,51});
    polygon({{46,106},{80,106},{76,113},{49,113}},{91,103,74});
    polygon({{64,17},{54,28},{49,49},{50,69},{57,81},{71,81},{78,69},{79,49},{74,29}},{37,45,38});
    polygon({{63,20},{55,31},{52,50},{53,67},{59,77},{68,77},{75,66},{76,48},{72,31}},{110,123,88});
    polygon({{64,24},{56,34},{55,46},{63,43},{72,46},{71,34}},{47,76,82});
    polygon({{63,26},{58,35},{57,42},{62,40}},{117,152,150});
    polygon({{55,50},{62,47},{63,69},{57,69}},{151,158,115});
    polygon({{65,47},{72,50},{71,70},{65,72}},{73,87,62});
    polygon({{39,55},{50,53},{51,66},{39,65}},{65,77,57});
    polygon({{78,53},{89,55},{89,65},{77,66}},{54,66,49});
    polygon({{41,55},{49,54},{49,58},{41,59}},{147,153,119});
    polygon({{79,54},{87,56},{87,59},{79,58}},{129,139,104});
    polygon({{56,68},{61,68},{61,75},{56,75}},{30,35,31});
    polygon({{67,68},{72,68},{72,75},{67,75}},{29,34,29});
    sf::CircleShape hub(4,16);hub.setOrigin({4,4});hub.setPosition({64,53});hub.setFillColor({183,185,158});canvas.draw(hub);
    polygon({{58,108},{70,108},{70,110},{58,110}},{196,199,177});
    polygon({{63,103},{65,103},{65,115},{63,115}},{182,187,163});
    canvas.display();sf::Texture texture;if(!texture.loadFromImage(canvas.getTexture().copyToImage()))throw std::runtime_error("Could not create helicopter material");texture.setSmooth(true);return texture;
}
}
