#pragma once
// Affine matrix and pixel-centred interpolation follow Pillow Image.rotate
// and libImaging/Geometry.c (11.3.0); see third_party/Pillow/LICENSE.
#include "raster.hpp"
#include <charconv>
namespace hoi5::visual {
inline Raster rotateFacility(const Raster& source,double angle) {
    angle=std::fmod(std::fmod(angle,360.)+360.,360.);
    if(angle==0)return source;
    if(angle==90||angle==180||angle==270){
        Raster result(angle==180?source.width:source.height,angle==180?source.height:source.width);
        for(int y=0;y<result.height;++y)for(int x=0;x<result.width;++x){
            const int sx=angle==90?source.width-1-y:angle==180?source.width-1-x:y;
            const int sy=angle==90?x:angle==180?source.height-1-y:source.height-1-x;
            result.color[y*result.width+x]=source.color[sy*source.width+sx];
            result.elevation[y*result.width+x]=source.elevation[sy*source.width+sx];
        }
        return result;
    }
    const auto rounded=[](double v){char buffer[64];const auto text=std::to_chars(buffer,buffer+64,v,std::chars_format::fixed,15);double out{};std::from_chars(buffer,text.ptr,out);return out;};
    const double radians=-angle*(std::numbers::pi/180);
    // The port solver uses 15-degree steps. Preserve the reference's rounded
    // coefficients explicitly: MSVC's Python libm and MinGW differ at ties.
    constexpr std::array<Point,24> referenceRotations{{
        {1,0},{.965925826289068,-.258819045102521},{.866025403784439,-.5},
        {.707106781186548,-.707106781186548},{.5,-.866025403784439},{.258819045102521,-.965925826289068},
        {0,-1},{-.258819045102521,-.965925826289068},{-.5,-.866025403784439},
        {-.707106781186547,-.707106781186548},{-.866025403784439,-.5},{-.965925826289068,-.258819045102521},
        {-1,0},{-.965925826289068,.258819045102521},{-.866025403784439,.5},
        {-.707106781186548,.707106781186547},{-.5,.866025403784438},{-.258819045102521,.965925826289068},
        {0,1},{.25881904510252,.965925826289068},{.5,.866025403784439},
        {.707106781186547,.707106781186548},{.866025403784438,.5},{.965925826289068,.258819045102521}}};
    const Point rotation=std::fmod(angle,15.)==0?referenceRotations[int(angle/15)]:Point{rounded(std::cos(radians)),rounded(std::sin(radians))};
    const double a=rotation.x,b=rotation.y,d=-b,e=a;
    double c=a*(-source.width*.5)+b*(-source.height*.5);c+=source.width*.5;
    double f=d*(-source.width*.5)+e*(-source.height*.5);f+=source.height*.5;
    double minX=1e20,minY=1e20,maxX=-1e20,maxY=-1e20;
    for(Point p:{Point{0,0},Point{double(source.width),0},Point{double(source.width),double(source.height)},Point{0,double(source.height)}}){
        const double x=a*p.x+b*p.y+c,y=d*p.x+e*p.y+f;
        minX=std::min(minX,x);maxX=std::max(maxX,x);minY=std::min(minY,y);maxY=std::max(maxY,y);
    }
    const int width=int(std::ceil(maxX)-std::floor(minX)),height=int(std::ceil(maxY)-std::floor(minY));
    const double tx=-(width-source.width)*.5,ty=-(height-source.height)*.5;
    c+=a*tx+b*ty;f+=d*tx+e*ty;
    const auto cubic=[](double v1,double v2,double v3,double v4,double t){return v2+t*((-v1+v3)+t*(2*(v1-v2)+v3-v4+t*(-v1+v2-v3+v4)));};
    Raster result(width,height);
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        const double sx=a*(x+.5)+b*(y+.5)+c,sy=d*(x+.5)+e*(y+.5)+f;
        if(sx<0||sy<0||sx>=source.width||sy>=source.height)continue;
        const int ix=int(std::floor(sx-.5)),iy=int(std::floor(sy-.5));
        const double fx=sx-.5-ix,fy=sy-.5-iy;
        const auto index=[&](int px,int py){return std::clamp(py,0,source.height-1)*source.width+std::clamp(px,0,source.width-1);};
        Rgba premult{};
        for(int channel=0;channel<4;++channel){
            double rows[4];
            for(int j=0;j<4;++j){
                double values[4];
                for(int k=0;k<4;++k){const auto pixel=source.color[index(ix+k-1,iy+j-1)];
                    const int product=pixel[channel]*pixel[3]+128;
                    values[k]=channel==3?pixel[3]:((product>>8)+product)>>8;
                }
                rows[j]=cubic(values[0],values[1],values[2],values[3],fx);
            }
            premult[channel]=std::uint8_t(std::clamp(cubic(rows[0],rows[1],rows[2],rows[3],fy),0.,255.));
        }
        const int alpha=premult[3];auto& dest=result.color[y*width+x];dest[3]=std::uint8_t(alpha);
        for(int channel=0;channel<3;++channel)dest[channel]=std::uint8_t(alpha==0?premult[channel]:std::min(255,int(premult[channel])*255/alpha));
        const auto z=[&](int px,int py){return double(std::clamp(int(std::nearbyint(source.elevation[index(px,py)]*6+128)),0,255));};
        const double z0=z(ix,iy)+(z(ix+1,iy)-z(ix,iy))*fx;
        const double z1=z(ix,iy+1)+(z(ix+1,iy+1)-z(ix,iy+1))*fx;
        result.elevation[y*width+x]=float((int(z0+(z1-z0)*fy)-128)/6.);
    }
    return result;
}
}
