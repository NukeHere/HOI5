#pragma once
#include <SFML/Window/Context.hpp>
#include <SFML/OpenGL.hpp>
#ifdef near
#undef near
#undef far
#endif
#include "../debug_profiler.hpp"
#include <array>
#include <fstream>
namespace hoi5::visual {
// Timestamp pairs are read only after GL reports availability. The F3 overlay
// therefore distinguishes GPU execution from CPU submission and presentation.
class GpuProfiler {
    using Gen=void(APIENTRY*)(GLsizei,GLuint*);
    using Counter=void(APIENTRY*)(GLuint,GLenum);
    using Available=void(APIENTRY*)(GLuint,GLenum,GLint*);
    using Result=void(APIENTRY*)(GLuint,GLenum,unsigned long long*);
    Gen generate{},remove{};Counter counter{};Available available{};Result result{};
    struct Slot {GLuint query[2]{};bool pending=false;};std::array<Slot,8> slots{};
    int active=-1;unsigned cursor{};std::ofstream log;
public:
    GpuProfiler(){
        generate=reinterpret_cast<Gen>(sf::Context::getFunction("glGenQueries"));remove=reinterpret_cast<Gen>(sf::Context::getFunction("glDeleteQueries"));
        counter=reinterpret_cast<Counter>(sf::Context::getFunction("glQueryCounter"));available=reinterpret_cast<Available>(sf::Context::getFunction("glGetQueryObjectiv"));result=reinterpret_cast<Result>(sf::Context::getFunction("glGetQueryObjectui64v"));
        if(const auto* path=std::getenv("HOI5_GPU_PROFILE"))log.open(path);
        if(generate&&remove&&counter&&available&&result)for(auto& slot:slots)generate(2,slot.query);else counter=nullptr;
    }
    ~GpuProfiler(){if(counter)for(auto& slot:slots)remove(2,slot.query);}
    void begin(hoi5::DebugProfiler& profiler,bool enabled){
        if(!counter)return;
        for(auto& slot:slots)if(slot.pending){GLint ready=0;available(slot.query[1],0x8867,&ready);if(ready){unsigned long long a=0,b=0;result(slot.query[0],0x8866,&a);result(slot.query[1],0x8866,&b);const double ms=double(b-a)*1e-6;profiler.recordMilliseconds("gpu_frame",ms);if(log.is_open()){log<<ms<<'\n';log.flush();}slot.pending=false;}}
        active=-1;if(!(enabled||log.is_open()))return;auto& slot=slots[cursor++%slots.size()];if(slot.pending)return;active=int((cursor-1)%slots.size());counter(slot.query[0],0x8e28);
    }
    void end(){if(active<0)return;counter(slots[active].query[1],0x8e28);slots[active].pending=true;active=-1;}
};
}
