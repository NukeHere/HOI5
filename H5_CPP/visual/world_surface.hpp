#pragma once
#include "surface_world.hpp"
#include "world_visual_state.hpp"
namespace hoi5::visual {
inline constexpr std::array<std::string_view,14> buildingKinds{"city","village","warehouse","supplyDepot","port","fuelStorage","refinery","oilGasRig","industry","farms","mine","airbase","fortification","fieldHelipad"};
struct TileVisualInput {
    Cell cell;
    double elevation{},ridge{},trees{},grass{},rock{},sand{},snow{},water{},population{};
    std::array<double,14> area{};
    std::array<double,14> health=[] {std::array<double,14> values{};values.fill(1);return values;}();
    std::vector<GroundScar> scars;
};
struct PreparedSurface {
    SurfaceWorld world;
    std::vector<Rgba> waterInfo;
    std::vector<Point> flow;
    std::vector<std::uint8_t> grid;
    Point origin;
    double pixelSize=1;
};
inline double visualHash(int x,int y,int seed=0) {
    std::uint32_t n=std::uint32_t(x)*1597334677u^std::uint32_t(y)*3812015801u^std::uint32_t(seed);
    n=(n^(n>>16))*2246822519u;n=(n^(n>>13))*3266489917u;
    return double(n^(n>>16))/4294967295.;
}
// Chunk-local preparation reads only the supplied immutable game snapshot.
// World-space samples and seeds are shared across chunks; halo pixels supply
// normals and the complete 144-pixel shadow ray at visible chunk boundaries.
PreparedSurface prepareWorldSurface(int width,int height,Point origin,std::span<const TileVisualInput> tiles,double pixelSize=1);
void applySurfaceDamage(SurfaceWorld& world,Point origin,double pixelSize,std::span<const TileVisualInput> tiles);
}
