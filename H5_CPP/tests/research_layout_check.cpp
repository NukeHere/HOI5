#include "../research_layout.hpp"
#include <iostream>

int main() try {
    using namespace hoi5;
    const auto check=[](bool value,const std::string& message){if(!value)throw std::runtime_error(message);};
    for(auto group:{ResearchGroup::industry,ResearchGroup::military,ResearchGroup::science}) {
        const auto layout=layoutResearchTree(researchCatalog(),group);
        std::size_t dependencies=0;
        for(const auto& t:researchCatalog())if(t.group==group)for(const auto& parent:t.prerequisites)
            if(layout.nodes.contains(parent))++dependencies;
        check(layout.edges.size()==dependencies,"Dependency missing from tree");
        for(const auto& edge:layout.edges) {
            check(layout.nodes.at(edge.source).row<layout.nodes.at(edge.target).row,"Dependency points upward");
            check(edge.points.front().y<edge.points.back().y,"Arrow direction is not downward");
            for(std::size_t i=1;i<edge.points.size();++i) {
                const auto a=edge.points[i-1],b=edge.points[i];
                const bool vertical=std::abs(a.x-b.x)<.001f;
                check(vertical || std::abs(a.y-b.y)<.001f,"Diagonal research arrow");
                for(const auto& [id,node]:layout.nodes) {
                    const auto p=node.position;const float right=p.x+ResearchTreeLayout::cardWidth,bottom=p.y+ResearchTreeLayout::cardHeight;
                    const bool crosses=vertical?
                        a.x>p.x+.01f && a.x<right-.01f && std::max(a.y,b.y)>p.y+.01f && std::min(a.y,b.y)<bottom-.01f:
                        a.y>p.y+.01f && a.y<bottom-.01f && std::max(a.x,b.x)>p.x+.01f && std::min(a.x,b.x)<right-.01f;
                    check(!crosses,edge.source+" -> "+edge.target+" crosses "+id);
                }
            }
        }
    }
    const auto& science=researchTreeLayout(ResearchGroup::science);
    check(science.nodes.at("rocketengines1").row>=2,"Dependent tier 1 must start below the first row");
    check(science.nodes.at("nuclear2").row>science.nodes.at("materials2").row,"Cross-branch rank ignored");
    const auto& military=researchTreeLayout(ResearchGroup::military);
    check(military.nodes.at("atgm1").row>military.nodes.at("guidance1").row,"Tier 1 launcher starts above guidance");
    const auto& industry=researchTreeLayout(ResearchGroup::industry);
    check(!industry.exclusions.empty(),"Exclusive branches have no special connector");
    check(std::abs(industry.nodes.at("concentration1").column-industry.nodes.at("dispersion1").column)==1,"Exclusive branches separated across the tree");
    check(std::abs(science.nodes.at("rocketengines1").column-science.nodes.at("materials1").column)<=2 &&
          std::abs(science.nodes.at("rocketengines1").column-science.nodes.at("chemistry1").column)<=2,"Rocket prerequisites are too far apart");
    // A skip-level edge in one branch must also detour around its intermediate card.
    const std::vector<ResearchTechnology> skip{
        {"a","A","one","",ResearchGroup::science,{},1,1,1},
        {"b","B","one","",ResearchGroup::science,{"a"},1,1,2},
        {"c","C","one","",ResearchGroup::science,{"a","b"},1,1,3}};
    const auto skipped=layoutResearchTree(skip,ResearchGroup::science);
    const auto found=std::ranges::find_if(skipped.edges,[](const auto& e){return e.source=="a" && e.target=="c";});
    check(found!=skipped.edges.end() && found->points.size()>2,"Skip-level dependency crosses intermediate technology");
    const std::vector<ResearchTechnology> dense{
        {"a","A","a","",ResearchGroup::science,{},1,1,1},
        {"b","B","b","",ResearchGroup::science,{},1,1,1},
        {"c","C","c","",ResearchGroup::science,{"a","b"},1,1,1},
        {"d","D","d","",ResearchGroup::science,{"a","b"},1,1,1}};
    const auto crowded=layoutResearchTree(dense,ResearchGroup::science);
    auto sparse=dense;sparse[2].prerequisites={"a"};sparse[3].prerequisites={"a"};
    const auto quiet=layoutResearchTree(sparse,ResearchGroup::science);
    check(crowded.nodes.at("c").position.y>quiet.nodes.at("c").position.y,"Crowded arrow gap did not expand");
    std::cout<<"Research layout: all groups, dependency rows, orthogonal routes and card clearance passed\n";
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
