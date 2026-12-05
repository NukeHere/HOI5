#pragma once
// Filter coefficient generation and fixed-point rounding adapted from
// Pillow 11.3.0 libImaging/Resample.c; see third_party/Pillow/LICENSE.
#include "raster.hpp"
namespace hoi5::visual {
enum class Filter {bilinear,lanczos};
struct FilterRow {int first{};std::vector<int> coefficients;};
inline std::vector<FilterRow> filterRows(int input,int output,Filter filter) {
    std::vector<FilterRow> rows(output);
    const double scale=double(input)/output,filterScale=std::max(scale,1.);
    const double support=(filter==Filter::lanczos?3:1)*filterScale;
    const auto sinc=[](double x){return x==0?1.:std::sin(x*std::numbers::pi)/(x*std::numbers::pi);};
    for(int i=0;i<output;++i){
        const double center=(i+.5)*scale;
        auto& row=rows[i];row.first=std::max(0,int(center-support+.5));
        const int end=std::min(input,int(center+support+.5));
        std::vector<double> weights;double sum=0;
        for(int p=row.first;p<end;++p){
            const double x=(p-center+.5)/filterScale;
            const double w=filter==Filter::bilinear?std::max(0.,1-std::abs(x)):
                           (x>=-3&&x<3?sinc(x)*sinc(x/3):0.);
            weights.push_back(w);sum+=w;
        }
        for(double w:weights){const double fixed=(sum==0?w:w/sum)*(1<<22);row.coefficients.push_back(int(fixed+(fixed<0?-.5:.5)));}
    }
    return rows;
}
inline std::vector<std::uint8_t> resampleBytes(std::span<const std::uint8_t> source,
                        int width,int height,int channels,int newWidth,int newHeight,Filter filter) {
    const auto horizontal=filterRows(width,newWidth,filter),vertical=filterRows(height,newHeight,filter);
    std::vector<std::uint8_t> temporary(std::size_t(newWidth)*height*channels),out(std::size_t(newWidth)*newHeight*channels);
    for(int y=0;y<height;++y)for(int x=0;x<newWidth;++x)for(int c=0;c<channels;++c){
        const auto& row=horizontal[x];std::int64_t sum=1<<21;
        for(std::size_t k=0;k<row.coefficients.size();++k)sum+=source[(std::size_t(y)*width+row.first+k)*channels+c]*std::int64_t(row.coefficients[k]);
        temporary[(std::size_t(y)*newWidth+x)*channels+c]=std::uint8_t(std::clamp(sum>>22,std::int64_t(0),std::int64_t(255)));
    }
    for(int y=0;y<newHeight;++y)for(int x=0;x<newWidth;++x)for(int c=0;c<channels;++c){
        const auto& row=vertical[y];std::int64_t sum=1<<21;
        for(std::size_t k=0;k<row.coefficients.size();++k)sum+=temporary[((row.first+k)*newWidth+x)*channels+c]*std::int64_t(row.coefficients[k]);
        out[(std::size_t(y)*newWidth+x)*channels+c]=std::uint8_t(std::clamp(sum>>22,std::int64_t(0),std::int64_t(255)));
    }
    return out;
}
inline Raster resizeFacility(const Raster& source,double scale) {
    if(scale==1)return source;
    const int width=std::max(8,int(std::nearbyint(source.width*scale)));
    const int height=std::max(8,int(std::nearbyint(source.height*scale)));
    std::vector<std::uint8_t> rgba(source.color.size()*4),heightBytes(source.color.size());
    for(std::size_t i=0;i<source.color.size();++i){
        // RGBA resize in Pillow converts to premultiplied RGBa first.
        for(int c=0;c<3;++c){const int product=source.color[i][c]*source.color[i][3]+128;rgba[i*4+c]=std::uint8_t(((product>>8)+product)>>8);}
        rgba[i*4+3]=source.color[i][3];
        heightBytes[i]=std::uint8_t(std::clamp(int(std::nearbyint(source.elevation[i]*6+128)),0,255));
    }
    const auto resized=resampleBytes(rgba,source.width,source.height,4,width,height,Filter::lanczos);
    const auto relief=resampleBytes(heightBytes,source.width,source.height,1,width,height,Filter::bilinear);
    Raster result(width,height);const double vertical=std::min(1.,std::pow(scale/.75,.6));
    for(std::size_t i=0;i<result.color.size();++i){
        const int alpha=resized[i*4+3];result.color[i][3]=std::uint8_t(alpha);
        for(int c=0;c<3;++c)result.color[i][c]=std::uint8_t(alpha==0?resized[i*4+c]:std::min(255,int(resized[i*4+c])*255/alpha));
        result.elevation[i]=float((int(relief[i])-128)/6.f*vertical);
    }
    return result;
}
}
