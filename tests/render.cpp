#include "engine.h"
#include <cstdio>
#include <vector>
#include <cassert>
#include <chrono>
int main(int argc,char**argv){
    std::vector<int16_t> buf(Engine::RING);Engine e(buf.data()); 
    FILE* out=fopen(argc>1?argv[1]:"render.raw","wb");assert(out);
    int peak=0;unsigned clips=0;double worst=0,total=0;
    // Render EXACT stereo int16 PCM buffer produced by the board.
    constexpr int frames=256;int16_t pcm[frames*2];
    for(int i=0;i<55*model::FS;){
        bool p=(i>=model::FS&&i<9*model::FS)||(i>=16*model::FS&&i<22.5*model::FS);
        int n=std::min(frames,55*model::FS-i);
        for(int edge:{32000,288000,512000,720000})if(i<edge&&i+n>edge)n=edge-i;
        auto start=std::chrono::steady_clock::now();e.render(p,false,pcm,n);
        double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
        worst=std::max(worst,us);total+=us;
        for(int j=0;j<n;j++){assert(pcm[2*j]==pcm[2*j+1]);peak=std::max(peak,std::abs(int(pcm[2*j])));clips+=std::abs(int(pcm[2*j]))>=32767;}
        fwrite(pcm,sizeof(int16_t),n*2,out);i+=n;
    }
    fclose(out);printf("PCM peak %d, clips %u, host render %.3f s, max %.1f us\n",peak,clips,total/1e6,worst);
    Engine brake(buf.data());
    for(int i=0;i<8*model::FS;i+=frames)brake.render(true,false,pcm,frames);
    double f=brake.frequency();for(int i=0;i<model::FS;i+=frames)brake.render(true,true,pcm,frames);
    printf("brake %.3f -> %.3f Hz in 1s\n",f,brake.frequency());
    assert(brake.frequency()<f*.1);
}
