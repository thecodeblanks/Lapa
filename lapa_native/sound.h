#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <array>
#include <cstdint>
// Quiet procedural mono audio, four buffers recycled by the overlay thread. No files or audio thread.
class Sound {
public:
    ~Sound();
    void update(bool enabled,float wind,bool fire,float crunch,float thud);
    int queued() const {int n=0;for(const auto& b:blocks) if(b.header.dwFlags&WHDR_INQUEUE) ++n;return n;}
private:
    struct Block { WAVEHDR header{}; std::array<short,2205> samples{}; };
    HWAVEOUT device=nullptr;
    std::array<Block,4> blocks;
    uint32_t noise=0x243f6a88;
    float low=0,step=0,hit=0,phase=0;
    bool active=false;
};
