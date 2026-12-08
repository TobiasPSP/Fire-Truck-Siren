#include "engine.h"
#include <vector>
#include <cstdio>
#include <cassert>
int main(int argc,char**argv){
    std::vector<int16_t> buf(Engine::RING);Engine e(buf.data()); 
    FILE* out=fopen(argc>1?argv[1]:"capture.raw","wb");assert(out);
    int16_t pcm[512]; 
    for(int i=0;i<12*model::FS;){
        int n=std::min(256,12*model::FS-i);
        for(int edge:{32000,192000,288000,320000})if(i<edge&&i+n>edge)n=edge-i;
        e.render(i>=32000&&i<192000,i>=288000&&i<320000,pcm,n);
        fwrite(pcm,sizeof(int16_t),n*2,out);i+=n;
    }
    fclose(out);
}
