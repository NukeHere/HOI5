#pragma once
#include "raster.hpp"
#include <string_view>

namespace hoi5::visual {
// Coordinates, colours and relief are transcribed from visual-preview/world.py.
// City/village houses are placed by the settlement generator, not this stamp.
inline Raster facilityBase(std::string_view kind,bool pad=true) {
    Raster im(96,80);
    const auto rect=[&](std::array<int,4>b,Rgba c,double z=0){im.rectangle(b,c,z);};
    const auto oval=[&](std::array<int,4>b,Rgba c,double z=0){im.ellipse(b,c,z);};
    const auto line=[&](std::initializer_list<Point>p,Rgba c,int w=2,double z=0){im.line(std::span(p.begin(),p.size()),c,w,z);};
    const auto shed=[&](std::array<int,4>b,Rgba c=Rgba{162,163,148,255},double z=7){
        const auto[x0,y0,x1,y1]=b;rect(b,c,z);
        auto dark=c;for(int k=0;k<3;++k)dark[k]=std::uint8_t(c[k]*.65);
        rect({x0,y1-3,x1,y1},dark,z*.5);
        line({{double(x0+1),double(y0+1)},{double(x1-1),double(y0+1)}},{193,196,182,255},1,z+.3);
        auto rib=c;for(int k=0;k<3;++k)rib[k]=std::uint8_t(std::max(0,int(c[k])-9));
        for(int x=x0+3;x<x1-2;x+=5)line({{double(x),double(y0+2)},{double(x),double(y1-5)}},rib,1,z);
    };
    if(kind=="port") {
        rect({33,8,90,69},{126,132,119,255},.4);
        rect({7,21,70,30},{164,165,146,255},2.5);rect({8,51,70,60},{164,165,146,255},2.5);
        shed({57,10,88,24},{162,163,148,255},6);
        const Rgba cs[]={{133,75,54,255},{62,104,121,255},{159,140,75,255}};
        for(int i=0;i<3;++i)rect({47+i*12,36,55+i*12,46},cs[i],3);
        line({{24,20},{27,8},{46,13}},{75,88,83,255},2,12);
        line({{25,9},{26,35}},{157,163,141,255},1,11);
    }else if(kind=="airbase") {
        rect({4,29,92,42},{79,91,90,255},.2);
        for(int x=10;x<90;x+=11)rect({x,35,x+5,36},{211,210,185,255},.25);
        rect({13,44,86,67},{116,126,118,255},.2);
        for(int x:{20,43,66})shed({x,51,x+17,68},{151,157,144,255},7);
        shed({72,12,82,24},{158,163,153,255},14);
    }else if(kind=="fieldHelipad") {
        oval({21,11,76,66},{117,133,117,255},.2);oval({29,19,68,58},{170,176,154,255},.35);
        line({{40,29},{40,49}},{229,224,184,255},3,.4);
        line({{56,29},{56,49}},{229,224,184,255},3,.4);
        line({{40,39},{56,39}},{229,224,184,255},3,.4);
        shed({7,55,22,65},{121,131,95,255},3);
    }else if(kind=="fortification") {
        oval({8,7,85,72},{111,119,78,255},2);oval({20,16,76,61},{139,142,121,255},5);
        rect({31,42,65,56},{91,102,91,255},5);rect({37,48,59,57},{31,39,35,255},2);
        line({{5,20},{14,20},{14,7},{30,7}},{76,80,54,255},3,.2);
        line({{72,64},{84,64},{84,47},{94,47}},{76,80,54,255},3,.2);
    }else if(kind=="farms") {
        const Rgba cs[]={{153,151,87,255},{125,143,78,255},{162,150,94,255}};
        for(int i=0;i<3;++i){rect({5+i*28,9,29+i*28,57},cs[i],.1);auto c=cs[i];
            for(int k=0;k<3;++k)c[k]-=10;
            for(int y=13;y<55;y+=5)line({{double(7+i*28),double(y)},{double(27+i*28),double(y)}},c,1,.1);
        }
        shed({9,61,28,73},{160,96,65,255},4);shed({38,61,65,70},{182,186,165,255},3);
    }else if(kind=="mine") {
        oval({5,8,69,67},{111,100,77,255},-1);oval({12,15,62,60},{143,126,91,255},-2);
        oval({20,23,54,53},{79,77,65,255},-3);oval({29,30,46,46},{46,50,45,255},-4);
        shed({67,18,89,37},{149,146,128,255},5);
        line({{71,53},{75,30},{86,53},{71,53}},{67,78,72,255},2,12);
        line({{74,41},{83,41},{76,34},{81,34}},{178,177,150,255},1,12);
    }else {
        if(pad)rect({6,7,90,73},{113,122,104,255},.2);
        if(kind=="industry") {
            for(auto b:{std::array{12,12,47,33},std::array{12,42,62,63},std::array{56,12,78,36}})shed(b,{162,163,148,255},8);
            for(int x:{68,81})oval({x-3,48,x+3,56},{93,101,96,255},17);
            line({{44,41},{44,35},{72,35}},{165,165,142,255},2,4);
        }else if(kind=="warehouse") {
            shed({12,12,81,40},{165,171,153,255},7);shed({12,48,48,66},{153,159,143,255},5);
            for(int x:{58,70,81})rect({x,49,x+7,61},{140,114,75,255},2);
        }else if(kind=="supplyDepot") {
            shed({12,10,40,28},{132,141,104,255},4);
            for(int x=14;x<84;x+=14)for(int y:{40,54})rect({x,y,x+9,y+8},{137,119,78,255},2.2);
            oval({63,12,81,28},{102,126,109,255},4);
        }else if(kind=="refinery"||kind=="fuelStorage") {
            for(auto v:{std::array{24,25,11},std::array{51,25,10},std::array{25,54,10},std::array{51,53,9}}){
                const auto[x,y,r]=v;
                oval({x-r,y-r,x+r,y+r},{164,173,164,255},7);
                oval({x-r+3,y-r+3,x+r-3,y+r-3},{191,194,179,255},7.8);
            }
            if(kind=="refinery") {
                for(int x:{72,83})oval({x-3,13,x+3,35},{163,173,169,255},17);
                shed({68,47,86,65},{144,153,140,255},6);
                line({{25,37},{25,41},{76,41},{76,34}},{188,178,132,255},2,3);
            }
        }else if(kind=="oilGasRig") {
            line({{21,62},{34,11},{48,62},{21,62}},{87,98,87,255},3,13);
            for(int y:{25,35,46})line({{27,double(y)},{42,double(y)},{28,double(y-8)}},{164,166,135,255},1,14);
            shed({59,40,85,62},{152,143,118,255},5);
            line({{35,63},{35,68},{72,68},{72,61}},{163,148,104,255},2,1.3);
            oval({60,15,80,34},{149,160,148,255},5);
        }
    }
    return im;
}
}
