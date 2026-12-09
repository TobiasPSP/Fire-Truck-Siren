#include "engine.h"
#include <vector>
#include <cstdio>
#include <cassert>
#include <cstdlib>

// Same acoustic engine and motor dynamics as the ESP32 firmware.
// 3.5 seconds of power, then unbroken coast down to standstill.
// Keep a short natural reflection tail after the rotor stops.
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::vector<int16_t> ring(Engine::RING);
    Engine e(ring.data());
    FILE* out = std::fopen(argv[1], "wb");
    if (!out) return 2;
    int16_t pcm[64];
    int ms = 0, tail = 0, peak = 0;
    int threshold = -1, stopped = -1;
    while (ms < 240000) {
        bool power = ms < 3500;
        e.render(power, false, pcm, 32);
        for (int i=0; i<32; ++i) {
            assert(pcm[i*2] == pcm[i*2+1]);
            peak = std::max(peak, std::abs(int(pcm[i*2])));
        }
        if (std::fwrite(pcm, 4, 32, out) != 32) return 3;
        ++ms;
        if(!power && threshold<0 && e.frequency()<=.06*model::TOP) threshold=ms;
        if(!power && stopped<0 && e.frequency()==0.) stopped=ms;
        if (!power && e.frequency() == 0) {
            if (++tail >= 1000) break;
        }
    }
    std::fclose(out);
    assert(tail >= 1000 && peak < 32767);
    // Approved v5.6 reference trajectory; allow small host rounding differences.
    assert(std::abs(threshold-81839)<=2 && std::abs(stopped-114091)<=2);
    std::printf("Natural coast: %.3f s including spin-up and tail; peak %d/32767\n", ms/1000., peak);
}
