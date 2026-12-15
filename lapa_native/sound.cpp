#include "sound.h"
#include <algorithm>
#include <cmath>
#pragma comment(lib,"winmm.lib")
Sound::~Sound() {
    if(!device) return;
    waveOutReset(device);
    for(auto& b:blocks) waveOutUnprepareHeader(device,&b.header,sizeof(WAVEHDR));
    waveOutClose(device);
}
void Sound::update(bool enabled,float wind,bool fire,float crunch,float thud) {
    if(!enabled) {
        if(active&&device) waveOutReset(device);
        active=false;step=hit=0;return;
    }
    if(!device) {
        WAVEFORMATEX fmt{};fmt.wFormatTag=WAVE_FORMAT_PCM;fmt.nChannels=1;fmt.nSamplesPerSec=22050;
        fmt.wBitsPerSample=16;fmt.nBlockAlign=2;fmt.nAvgBytesPerSec=44100;
        if(waveOutOpen(&device,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR) {device=nullptr;return;}
        for(auto& b:blocks) {
            b.header.lpData=reinterpret_cast<LPSTR>(b.samples.data());b.header.dwBufferLength=DWORD(b.samples.size()*2);
            waveOutPrepareHeader(device,&b.header,sizeof(WAVEHDR));
        }
    }
    active=true;step=std::max(step,crunch*0.022f);hit=std::max(hit,thud*0.04f);
    for(auto& b:blocks) {
        if((b.header.dwFlags&WHDR_INQUEUE)!=0) continue;
        for(auto& sample:b.samples) {
            noise^=noise<<13;noise^=noise>>17;noise^=noise<<5;
            float n=float(noise>>8)/8388608.0f-1;
            low+=(n-low)*0.028f;phase+=0.045f;
            float v=low*(0.012f+std::min(std::fabs(wind)/150,1.0f)*0.012f);
            if(fire) v+=n*0.003f+(n>0.992f?0.012f:0);
            v+=n*step+std::sin(phase)*hit;
            step*=0.9975f;hit*=0.9982f;
            sample=short(std::clamp(v,-0.13f,0.13f)*32767);
        }
        waveOutWrite(device,&b.header,sizeof(WAVEHDR));
    }
}
