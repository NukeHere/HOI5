#pragma once
#include "prototype_core.hpp"
#include <span>
namespace hoi5::visual {
// Exact squared Euclidean distance transform, using lower envelopes of
// parabolas in each axis. Linear work per image, independent of coast length.
inline std::vector<float> squaredDistance(std::span<const std::uint8_t> mask,int width,int height,bool target) {
    std::vector<float> temporary(mask.size()),result(mask.size());
    const int maximum=std::max(width,height);
    std::vector<float> f(maximum),output(maximum);std::vector<int> sites(maximum);std::vector<double> bounds(maximum+1);
    const auto pass=[&](int size){
        int k=0;sites[0]=0;bounds[0]=-std::numeric_limits<double>::infinity();bounds[1]=std::numeric_limits<double>::infinity();
        for(int q=1;q<size;++q){
            double crossing;
            do{const int v=sites[k];crossing=(double(f[q])-double(f[v])+double(q)*q-double(v)*v)/(2*(q-v));if(crossing>bounds[k])break;--k;}while(k>=0);
            ++k;sites[k]=q;bounds[k]=crossing;bounds[k+1]=std::numeric_limits<double>::infinity();
        }
        k=0;for(int q=0;q<size;++q){while(bounds[k+1]<q)++k;const int d=q-sites[k];output[q]=float(d*d)+f[sites[k]];}
    };
    for(int y=0;y<height;++y){for(int x=0;x<width;++x)f[x]=(mask[y*width+x]!=0)==target?0.f:1e12f;pass(width);for(int x=0;x<width;++x)temporary[y*width+x]=output[x];}
    for(int x=0;x<width;++x){for(int y=0;y<height;++y)f[y]=temporary[y*width+x];pass(height);for(int y=0;y<height;++y)result[y*width+x]=output[y];}
    return result;
}
}
