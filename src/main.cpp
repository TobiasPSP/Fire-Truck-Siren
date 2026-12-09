#include <Arduino.h>
#include <driver/i2s.h>
#include <esp_heap_caps.h>
#include "engine.h"
#include "motor_control.h"
#include "horn_engine.h"
#include "wail_engine.h"
#include "status_oled.h"
#include "priority_mix.h"
#include <new>
// Hardware map: active-high buttons with internal pulldowns, active-high
// LEDs that source current, separate low-side MOSFET trigger. The GPIO
// constants are the authoritative mapping shared by the build guide.
constexpr int POWER_PIN=39, BRAKE_PIN=40, HORN_PIN=2;
constexpr int WAIL_PIN=3, LAMP_BUTTON_PIN=4, LAMP_OUT_PIN=5;
constexpr int LED_PINS[5]={6,7,8,9,10};
constexpr int BCLK_PIN=35, LRCLK_PIN=37, DATA_PIN=33;
// 32 kHz x signed 16-bit dual mono. 256 frames span 8 ms; choose a
// larger DMA block than the 32-sample synthesis control interval to
// amortize driver calls while retaining responsive physical controls.
constexpr int FRAMES=256;
uint32_t maxRenderUs=0, slowBlocks=0, reportAt=0;
uint32_t blocks=0, maxSirenUs=0, maxHornUs=0, maxWailUs=0;
Engine *engine=nullptr;
MotorControl motorControl;
HornEngine horn;
WailEngine wail;
WailToggle wailToggle;
LampToggle lampToggle;
StatusOLED oled;
StatusLEDs leds;
PriorityMix priorityMix;
// Non-blocking debounce: remember the last raw transition and publish a
// new stable level only after 10 ms without change. No delay() in the
// normal button path, because it competes with the DMA refill deadline.
struct Button {
    int pin; bool stable=false,candidate=false; uint32_t changed=0;
    explicit Button(int p):pin(p){}
    bool read(){
        bool raw=digitalRead(pin)==HIGH; uint32_t now=millis();
        if(raw!=candidate){candidate=raw;changed=now;}
        if(now-changed>=10)stable=candidate;
        return stable;
    }
};
Button power{POWER_PIN},brake{BRAKE_PIN},hornButton{HORN_PIN};
Button wailButton{WAIL_PIN},lampButton{LAMP_BUTTON_PIN};
uint8_t previousStatus=255;
void outputs(uint8_t mask){
    // Only write GPIOs when the status bitmask changes. LED blink phases
    // are separate from the steady OLED status, but the lamp bit is identical.
    if(mask==previousStatus)return;
    for(int i=0;i<5;i++)digitalWrite(LED_PINS[i],(mask&(1u<<i))?HIGH:LOW);
    digitalWrite(LAMP_OUT_PIN,(mask&16)?HIGH:LOW);previousStatus=mask;
}
void fatal(const char *msg){Serial.println(msg);while(true)delay(1000);}
void setup(){
    // Safe outputs from first instruction in setup; external gate pulldown required.
    digitalWrite(LAMP_OUT_PIN,LOW);pinMode(LAMP_OUT_PIN,OUTPUT);
    for(int pin:LED_PINS){digitalWrite(pin,LOW);pinMode(pin,OUTPUT);}
    Serial.begin(115200);
    pinMode(POWER_PIN,INPUT_PULLDOWN);pinMode(BRAKE_PIN,INPUT_PULLDOWN);pinMode(HORN_PIN,INPUT_PULLDOWN);
    pinMode(WAIL_PIN,INPUT_PULLDOWN);pinMode(LAMP_BUTTON_PIN,INPUT_PULLDOWN);
    // Prefer internal RAM for the frequently accessed delay history. Allocate
    // once before audio starts, with PSRAM as a fallback if available; avoid
    // heap allocation and fragmentation within the rendering loop.
    int16_t *ring=(int16_t*)heap_caps_malloc(Engine::RING*sizeof(int16_t),MALLOC_CAP_8BIT|MALLOC_CAP_INTERNAL);
    if(!ring)ring=(int16_t*)heap_caps_malloc(Engine::RING*sizeof(int16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!ring)fatal("Delay memory allocation failed");
    engine=new(std::nothrow) Engine(ring);if(!engine)fatal("Engine allocation failed");
#ifdef Q2_CAPTURE
    Serial.println("Q2 capture: send c");
    return;
#endif
    // Initialize and probe optional peripherals before starting I2S, so
    // startup bus transactions cannot delay a running audio stream.
    const bool displayOK=oled.begin();
    Serial.println(displayOK?"SSD1306 initialized":"SSD1306 not detected; audio remains enabled");
    i2s_config_t cfg={};
    cfg.mode=(i2s_mode_t)(I2S_MODE_MASTER|I2S_MODE_TX);
    cfg.sample_rate=model::FS;cfg.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format=I2S_CHANNEL_FMT_RIGHT_LEFT;
    cfg.communication_format=I2S_COMM_FORMAT_STAND_I2S;
    // Six DMA buffers provide scheduling headroom. DMA plays previously queued
    // samples while the CPU calculates the next block. Auto-clear underrun
    // descriptors to avoid replaying stale samples if a deadline is missed.
    // The 8 ms per-block render budget is still important for sustained audio.
    cfg.intr_alloc_flags=0;cfg.dma_buf_count=6;cfg.dma_buf_len=FRAMES;
    cfg.use_apll=false;cfg.tx_desc_auto_clear=true;cfg.fixed_mclk=0;
    // The MAX98357A needs standard I2S data, bit clock and word select,
    // but no separate master clock; both output channels carry the same mono
    // signal. Diagnostic tone verifies this transport independently of DSP.
    i2s_pin_config_t pins={};pins.mck_io_num=I2S_PIN_NO_CHANGE;pins.bck_io_num=BCLK_PIN;
    pins.ws_io_num=LRCLK_PIN;pins.data_out_num=DATA_PIN;pins.data_in_num=I2S_PIN_NO_CHANGE;
    if(i2s_driver_install(I2S_NUM_0,&cfg,0,nullptr)!=ESP_OK)fatal("I2S install failed");
    if(i2s_set_pin(I2S_NUM_0,&pins)!=ESP_OK)fatal("I2S pin setup failed");
    i2s_zero_dma_buffer(I2S_NUM_0);
    Serial.printf("Q2 + horn + wail v55: CPU %u MHz, block budget %u us, delay RAM %u bytes\n",getCpuFrequencyMhz(),FRAMES*1000000/model::FS,Engine::RING*sizeof(int16_t));
}
void loop(){
#ifdef Q2_CAPTURE
    if(!Serial.available()){delay(10);return;}
    if(Serial.read()!='c')return;
    // Render a deterministic 12-second sequence, without I2S timing pressure.
    // This captures the actual PCM bytes generated by the ESP32.
    static bool captured=false;
    if(captured){Serial.println("Reset device for another capture");return;}
    captured=true;
    Serial.println("Q2PCM32000_12S");
    int16_t capture[FRAMES*2];
    for(int i=0;i<12*model::FS;){
        int n=std::min(FRAMES,12*model::FS-i);
        // Split capture exactly on event boundaries, even when they fall within
        // a DMA-sized block. Host tests use the same boundaries, enabling a
        // sample-by-sample comparison instead of a subjective listening test.
        for(int edge:{8000,8256,240000,240256,272000,272256,352000,352256,16000,32000,48000,64000,96000,112000,128000,160000,192000,208000,224000,288000,320000})if(i<edge&&i+n>edge)n=edge-i;
        bool pow=i>=32000&&i<192000, br=i>=288000&&i<320000;
        bool active=motorControl.update(pow,br,engine->frequency());
        engine->render(motorControl.powerEnabled(pow),active,capture,n);
        bool hornOn=(i>=16000&&i<32000)||(i>=64000&&i<96000)||(i>=112000&&i<128000)||(i>=160000&&i<208000);
        auto gains=PriorityMix::targets(engine->frequency()/model::TOP,hornOn);
        priorityMix.motor(capture,n,gains.motor);
        horn.mix(hornOn,capture,n);
        bool w=(i>=8000&&i<240000)||(i>=272000&&i<352000);
        priorityMix.wail(wail,w,capture,n,gains.wail);
        size_t sent=0;while(sent<size_t(n*4)){size_t k=Serial.write((const uint8_t*)capture+sent,n*4-sent);sent+=k;if(!k)delay(1);}i+=n;
        delay(1);
    }
    Serial.flush();return;
#endif

    // One consistent snapshot of debounced controls per audio block.
    // MotorControl resolves brake/power priority before synthesis; toggles
    // are independent so horn and wail can operate simultaneously.
    bool p=power.read(),b=brake.read(),h=hornButton.read();
    bool w=wailToggle.update(wailButton.read()),lamp=lampToggle.update(lampButton.read());
    bool activeBrake=motorControl.update(p,b,engine->frequency());
    // LEDs show actual function state, not momentary toggle-button levels.
    const bool motorOn=motorControl.powerEnabled(p)&&!activeBrake;
    const bool moving=engine->frequency()>0;
    const uint8_t status=statusMask(moving,activeBrake,h,w,lamp);
    outputs(leds.update(millis(),motorOn,moving,activeBrake,h,w,lamp));
    // No dynamic allocation in the steady-state audio path. Render the
    // mechanical voice into interleaved stereo PCM, then mix the other voices
    // in place; PriorityMix owns one reusable scratch block for ducking wail.
    int16_t pcm[FRAMES*2];
    uint32_t started=micros();
#ifdef Q2_TEST_TONE
    // Exact 1 kHz square-free sine table, same PCM transport.
    static const int16_t sine[32]={0,799,1567,2276,2896,3406,3784,4017,4096,4017,3784,3406,2896,2276,1567,799,0,-799,-1567,-2276,-2896,-3406,-3784,-4017,-4096,-4017,-3784,-3406,-2896,-2276,-1567,-799};
    for(int i=0;i<FRAMES;i++){pcm[2*i]=pcm[2*i+1]=p?sine[i%32]:0;}
#else
    engine->render(motorControl.powerEnabled(p),activeBrake,pcm,FRAMES);
    // Gain depends on the virtual rotor's normalized frequency, not just
    // whether the motor button is held. During coast-down and braking the
    // wail therefore returns naturally. Horn priority never boosts the wail.
    auto gains=PriorityMix::targets(engine->frequency()/model::TOP,h);
    priorityMix.motor(pcm,FRAMES,gains.motor);
    uint32_t sirenEnd=micros();
    horn.mix(h,pcm,FRAMES);
    uint32_t hornEnd=micros();
    priorityMix.wail(wail,w,pcm,FRAMES,gains.wail);
    uint32_t wailEnd=micros();
    maxWailUs=std::max(maxWailUs,wailEnd-hornEnd);
    maxSirenUs=std::max(maxSirenUs,sirenEnd-started);
    maxHornUs=std::max(maxHornUs,hornEnd-sirenEnd);
#endif
    // Measure worst-case block time, not just averages: an occasional long
    // render can exhaust DMA headroom even if average throughput looks good.
    // The per-voice timings help locate a bottleneck without guessing.
    uint32_t elapsed=micros()-started;
    if(elapsed>maxRenderUs)maxRenderUs=elapsed;
    if(elapsed>FRAMES*1000000/model::FS)++slowBlocks;
    ++blocks;
    // Queue audio before touching the OLED or serial port. I2S write provides
    // backpressure and paces the loop to actual playback rather than a timer.
    size_t written=0;
    if(i2s_write(I2S_NUM_0,pcm,sizeof(pcm),&written,portMAX_DELAY)!=ESP_OK||written!=sizeof(pcm))fatal("I2S write failed");
    // Transfer one dirty OLED chunk only after queuing audio. Skip when DSP runs long.
    if(elapsed<6000)oled.service(status);
    // Sparse non-blocking telemetry: only send when the serial buffer can
    // hold the complete message. Dropping diagnostics is preferable to
    // blocking the audio thread. Reset measurement windows independently.
    if(millis()-reportAt>=2000){
        char msg[128];int n=snprintf(msg,sizeof(msg),"R=%lu Q=%lu H=%lu W=%lu S=%lu/%lu L=%u M=%u D=%u\n",(unsigned long)maxRenderUs,(unsigned long)maxSirenUs,(unsigned long)maxHornUs,(unsigned long)maxWailUs,(unsigned long)slowBlocks,(unsigned long)blocks,unsigned(w),unsigned(lamp),unsigned(oled.available()));
        if(n>0&&n<int(sizeof(msg))&&Serial.availableForWrite()>=n){Serial.write((const uint8_t*)msg,n);}
        reportAt=millis();maxRenderUs=0;slowBlocks=0;blocks=0;maxSirenUs=0;maxHornUs=0;maxWailUs=0;
    }
}
