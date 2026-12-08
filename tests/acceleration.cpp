#include "engine.h"
#include <vector>
#include <cstdio>
#include <cstdlib>
int main(int argc,char**argv){
    std::vector<int16_t> buf(Engine::RING);Engine e(buf.data(),argc>2?atof(argv[2]):0);
    FILE *out=fopen(argv[1],"wb");int16_t pcm[64];
    for(int i=0;i<8*model::FS;i+=32){e.render(true,false,pcm,32);fwrite(pcm,2,64,out);}
    fclose(out);printf("final %.6f Hz\n",e.frequency());
}
