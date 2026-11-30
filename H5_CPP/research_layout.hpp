#pragma once
#include "research_models.hpp"
#include <functional>
#include <stdexcept>
#include <tuple>

namespace hoi5 {
struct ResearchTreePoint { float x{},y{}; };
struct ResearchTreeNode { int column{},row{};ResearchTreePoint position; };
struct ResearchTreeEdge { std::string source,target;std::vector<ResearchTreePoint> points; };
struct ResearchTreeLayout {
    static constexpr float cardWidth=224,cardHeight=84;
    static constexpr float minimumRowGap=64,busLaneSpacing=18,busMargin=24;
    std::map<std::string,ResearchTreeNode> nodes;
    std::vector<ResearchTreeEdge> edges;
    std::vector<std::pair<std::string,std::string>> exclusions;
    float width{},height{};
};

// Every dependency moves downward. Tier is a label, not a screen row.
// Horizontal buses live in row gaps; long connections use column gutters.
inline ResearchTreeLayout layoutResearchTree(const std::vector<ResearchTechnology>& catalog,ResearchGroup group) {
    ResearchTreeLayout result;std::vector<std::string> branches;
    std::map<std::string,const ResearchTechnology*> technologies;
    for(const auto& t:catalog)if(t.group==group) {
        if(std::ranges::find(branches,t.branch)==branches.end())branches.push_back(t.branch);
        technologies[t.id]=&t;
    }
    // Keep strongly connected branches nearby; exclusive alternatives form one
    // indivisible block, so their special connector stays between neighbours.
    std::vector<std::vector<std::string>> blocks;
    std::set<std::string> placed;
    for(const auto& branch:branches)if(!placed.contains(branch)) {
        std::vector<std::string> block{branch};placed.insert(branch);
        const auto first=std::ranges::find_if(catalog,[&](const auto& t){return t.group==group && t.branch==branch;});
        if(first!=catalog.end() && !first->exclusiveGroup.empty())for(const auto& other:branches)if(!placed.contains(other) &&
            std::ranges::any_of(catalog,[&](const auto& t){return t.group==group && t.branch==other && t.exclusiveGroup==first->exclusiveGroup;})) {
            placed.insert(other);block.push_back(other);
        }
        blocks.push_back(block);
    }
    std::vector<int> order;for(int i=0;i<int(blocks.size());++i)order.push_back(i);
    const auto cost=[&](const std::vector<int>& sequence) {
        std::map<std::string,int> column;int index=0;
        for(int block:sequence)for(const auto& branch:blocks[block])column[branch]=index++;
        int value=0;for(const auto& [id,t]:technologies)for(const auto& parent:t->prerequisites)if(technologies.contains(parent)) {
            const int d=std::abs(column.at(t->branch)-column.at(technologies.at(parent)->branch));value+=d*d+2*d;
        }
        return value;
    };
    int best=cost(order);
    if(order.size()<=8) {
        auto candidate=order;
        do {const int score=cost(candidate);if(score<best){best=score;order=candidate;}}while(std::next_permutation(candidate.begin(),candidate.end()));
    } else for(int pass=0;pass<20;++pass) {
        auto winner=order;int score=best;
        for(int from=0;from<int(order.size());++from)for(int to=0;to<int(order.size());++to) {
            auto candidate=order;const int block=candidate[from];candidate.erase(candidate.begin()+from);candidate.insert(candidate.begin()+to,block);
            const int next=cost(candidate);if(next<score){score=next;winner=std::move(candidate);}
        }
        if(score==best)break;best=score;order=std::move(winner);
    }
    branches.clear();for(int block:order)for(const auto& branch:blocks[block])branches.push_back(branch);
    for(const auto& [id,t]:technologies)result.nodes[id].column=int(std::ranges::find(branches,t->branch)-branches.begin());
    for(const auto& block:blocks)if(block.size()>1)for(std::size_t i=1;i<block.size();++i) {
        std::string a,b;for(const auto& [id,t]:technologies)if(t->tier==1) {
            if(t->branch==block[i-1])a=id;if(t->branch==block[i])b=id;
        }
        if(!a.empty() && !b.empty())result.exclusions.emplace_back(a,b);
    }
    std::map<std::string,int> visited;
    std::function<int(const std::string&)> rank=[&](const std::string& id) {
        if(visited[id]==1)throw std::logic_error("Cyclic research layout");
        if(visited[id]==2)return result.nodes.at(id).row;
        visited[id]=1;int row=0;
        for(const auto& parent:technologies.at(id)->prerequisites)if(technologies.contains(parent))row=std::max(row,rank(parent)+1);
        visited[id]=2;return result.nodes.at(id).row=row;
    };
    int rows=0;for(auto& [id,node]:result.nodes)rows=std::max(rows,rank(id)+1);
    struct Route {std::string source,target;bool straight{},adjacent{};int gutter{},verticalLane{},outLane{},inLane{};};
    std::vector<Route> routes;
    struct Interval {std::string bus;float low{},high{};int lane{};};
    // Sharing a bus is intentional only for connections from the same source
    // or into the same target. Other overlapping intervals get separate lanes.
    const auto assign=[](std::vector<Interval>& intervals) {
        std::ranges::sort(intervals,[](const auto& a,const auto& b){return std::tie(a.low,a.high,a.bus)<std::tie(b.low,b.high,b.bus);});
        std::vector<float> ends;
        for(auto& i:intervals) {
            int lane=0;while(lane<int(ends.size()) && ends[lane]+1>=i.low)++lane;
            if(lane==int(ends.size()))ends.push_back(i.high);else ends[lane]=i.high;
            i.lane=lane;
        }
        return int(ends.size());
    };
    std::map<int,std::map<std::string,Interval>> vertical;
    for(const auto& t:catalog)if(result.nodes.contains(t.id))for(const auto& parent:t.prerequisites)if(result.nodes.contains(parent)) {
        const auto& from=result.nodes.at(parent);const auto& to=result.nodes.at(t.id);
        bool straight=from.column==to.column;
        if(straight)for(const auto& [id,node]:result.nodes)
            if(node.column==from.column && node.row>from.row && node.row<to.row)straight=false;
        Route route{parent,t.id,straight,to.row==from.row+1};
        if(!route.straight && !route.adjacent) {
            route.gutter=to.column+(from.column<to.column?0:1);
            auto& buses=vertical[route.gutter];const auto key="in:"+t.id;
            if(!buses.contains(key))buses[key]={key,float(from.row),float(to.row)};
            else buses[key].low=std::min(buses[key].low,float(from.row));
        }
        routes.push_back(route);
    }
    std::vector<float> gutterWidth(branches.size()+1,52);
    for(auto& [gutter,buses]:vertical) {
        std::vector<Interval> intervals;for(auto [key,i]:buses)intervals.push_back(i);
        const int lanes=assign(intervals);gutterWidth[gutter]=std::max(52.f,32.f+lanes*9.f);
        for(const auto& i:intervals)buses.at(i.bus).lane=i.lane;
    }
    std::vector<float> columns(branches.size());float x=8;
    for(int col=0;col<int(branches.size());++col){x+=gutterWidth[col];columns[col]=x;x+=ResearchTreeLayout::cardWidth;}
    result.width=x+gutterWidth.back()+8;
    std::map<int,std::map<std::string,Interval>> horizontal;
    const auto addBus=[&](int gap,const std::string& key,float a,float b) {
        auto& buses=horizontal[gap];const float low=std::min(a,b),high=std::max(a,b);
        if(!buses.contains(key))buses[key]={key,low,high};
        else {buses[key].low=std::min(buses[key].low,low);buses[key].high=std::max(buses[key].high,high);}
    };
    const auto gutterX=[&](const Route& route) {
        const auto& to=result.nodes.at(route.target);
        const float left=route.gutter==to.column?columns[to.column]-gutterWidth[route.gutter]:columns[to.column]+ResearchTreeLayout::cardWidth;
        return left+16+vertical.at(route.gutter).at("in:"+route.target).lane*9;
    };
    for(const auto& route:routes)if(!route.straight) {
        const auto& from=result.nodes.at(route.source);const auto& to=result.nodes.at(route.target);
        const float sx=columns[from.column]+ResearchTreeLayout::cardWidth/2,tx=columns[to.column]+ResearchTreeLayout::cardWidth/2;
        if(route.adjacent)addBus(from.row,"out:"+route.source,sx,tx);
        else {const float gx=gutterX(route);addBus(from.row,"out:"+route.source,sx,gx);addBus(to.row-1,"in:"+route.target,gx,tx);}
    }
    std::vector<float> gapHeight(rows,ResearchTreeLayout::minimumRowGap),rowY(rows);float y=16;
    for(auto& [gap,buses]:horizontal) {
        std::vector<Interval> intervals;for(auto [key,i]:buses)intervals.push_back(i);
        gapHeight[gap]=std::max(ResearchTreeLayout::minimumRowGap,2*ResearchTreeLayout::busMargin+assign(intervals)*ResearchTreeLayout::busLaneSpacing);
        for(const auto& i:intervals)buses.at(i.bus).lane=i.lane;
    }
    for(int row=0;row<rows;++row){rowY[row]=y;y+=ResearchTreeLayout::cardHeight+gapHeight[row];}
    result.height=y;
    for(auto& [id,node]:result.nodes)node.position={columns[node.column],rowY[node.row]};
    for(const auto& route:routes) {
        const auto& from=result.nodes.at(route.source);const auto& to=result.nodes.at(route.target);
        const float sx=from.position.x+ResearchTreeLayout::cardWidth/2,tx=to.position.x+ResearchTreeLayout::cardWidth/2;
        const float sy=from.position.y+ResearchTreeLayout::cardHeight+3,ty=to.position.y-4;
        ResearchTreeEdge edge{route.source,route.target,{{sx,sy}}};
        if(!route.straight) {
            const float outY=rowY[from.row]+ResearchTreeLayout::cardHeight+ResearchTreeLayout::busMargin+
                horizontal.at(from.row).at("out:"+route.source).lane*ResearchTreeLayout::busLaneSpacing;
            edge.points.push_back({sx,outY});
            if(route.adjacent)edge.points.push_back({tx,outY});
            else {
                const float gx=gutterX(route),inY=rowY[to.row-1]+ResearchTreeLayout::cardHeight+ResearchTreeLayout::busMargin+
                    horizontal.at(to.row-1).at("in:"+route.target).lane*ResearchTreeLayout::busLaneSpacing;
                edge.points.push_back({gx,outY});edge.points.push_back({gx,inY});edge.points.push_back({tx,inY});
            }
        }
        edge.points.push_back({tx,ty});result.edges.push_back(std::move(edge));
    }
    return result;
}
inline const ResearchTreeLayout& researchTreeLayout(ResearchGroup group) {
    static const std::array<ResearchTreeLayout,3> layouts{
        layoutResearchTree(researchCatalog(),ResearchGroup::industry),layoutResearchTree(researchCatalog(),ResearchGroup::military),
        layoutResearchTree(researchCatalog(),ResearchGroup::science)};
    return layouts.at(int(group));
}
}
