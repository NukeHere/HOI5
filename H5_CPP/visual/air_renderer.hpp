#pragma once
#include "air_history.hpp"
#include <SFML/Graphics.hpp>
#include <filesystem>
#include <memory>
namespace hoi5::visual {
class AirRenderer {
    struct Impl;std::unique_ptr<Impl> impl;
public:
    explicit AirRenderer(const std::filesystem::path& aircraftImage);
    ~AirRenderer();
    void prepare(sf::Vector2u size,const sf::View& camera,double seconds,std::span<const FlightInput> flights,float sunAngle,bool lighting);
    const sf::Texture& trailTexture()const;
    const sf::Texture& planeTexture()const;
    void draw(sf::RenderTarget& target,const sf::View& camera,double seconds,std::span<const FlightInput> flights,float sunAngle,bool lighting);
};
}
