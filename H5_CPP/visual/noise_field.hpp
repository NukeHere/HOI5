#pragma once
#include "prototype_core.hpp"
#include <stdexcept>
namespace hoi5::visual {
// Float-image bicubic resize used by scene.py:noise. The world lattice is
// infinite, so neighbouring cached rectangles share samples and filter support.
template<class Sample>
std::vector<float> bicubicNoiseField(int width,int height,Point origin,double pixelSize,Point cellSize,Sample&& sample){
    if(width<=0||height<=0||pixelSize<=0||cellSize.x<=0||cellSize.y<=0)throw std::invalid_argument("Invalid noise field geometry");
    struct Row {int first{};std::vector<double> weights;};
    const auto kernel=[](double x){x=std::abs(x);if(x<1)return (1.5*x-2.5)*x*x+1;if(x<2)return (((x-5)*x+8)*x-4)*-.5;return 0.;};
    const auto coefficients=[&](int size,double offset,double spacing){
        std::vector<Row> rows(size);const double filterScale=std::max(1.,pixelSize/spacing),support=2*filterScale;
        for(int p=0;p<size;++p){auto& row=rows[p];const double center=(offset+(p+.5)*pixelSize)/spacing;
            row.first=int(std::floor(center-support+.5));const int end=int(std::floor(center+support+.5));double sum=0;
            for(int q=row.first;q<end;++q){const double weight=kernel((q+.5-center)/filterScale);row.weights.push_back(weight);sum+=weight;}
            if(sum!=0)for(auto& weight:row.weights)weight/=sum;
        }return rows;
    };
    const auto xs=coefficients(width,origin.x,cellSize.x),ys=coefficients(height,origin.y,cellSize.y);
    const int firstY=ys.front().first,lastY=ys.back().first+int(ys.back().weights.size());
    std::vector<float> horizontal(std::size_t(lastY-firstY)*width),result(std::size_t(width)*height);
    for(int y=firstY;y<lastY;++y)for(int x=0;x<width;++x){double value=0;const auto& row=xs[x];for(std::size_t k=0;k<row.weights.size();++k)value+=float(sample(row.first+int(k),y))*row.weights[k];horizontal[(y-firstY)*width+x]=float(value);}
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){double value=0;const auto& row=ys[y];for(std::size_t k=0;k<row.weights.size();++k)value+=horizontal[(row.first+int(k)-firstY)*width+x]*row.weights[k];result[y*width+x]=float(value);}
    return result;
}
}
