#include "../src/shared/hyperdsp_telemetry_v1.hpp"
#include <obs.h>
#include <util/platform.h>
#include <graphics/graphics.h>
#include <array>
#include <atomic>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

static const char *name(void*) {return "Audio route fixture";}
static void *dummy(obs_data_t*,obs_source_t*) {return reinterpret_cast<void*>(1);}
static void destroy(void*) {}
static std::atomic<int> fixture_kind{5}; // 5 = band transient, 4 = broad transient
static std::atomic<bool> fixture_stale{false};
static void fixture_read(void*,calldata_t *d) {
    auto *f=static_cast<hyperdsp::FilterTelemetryFrame*>(calldata_ptr(d,"frame"));
    if(!f || f->version!=1 || f->size!=sizeof(*f)) return;
    f->stamp=os_gettime_ns()-(fixture_stale?600000000ULL:0);
    f->node.kind=static_cast<hyperdsp::TelemetryKind>(fixture_kind.load());
    f->node.peak={.75f,-.5f,1.f};
    if(fixture_kind==6) {
        f->node.kind=hyperdsp::TelemetryKind::BandTransient;
        f->node.peak[0]=NAN;
    }
    calldata_set_bool(d,"available",true);
}
static void *fixture_create(obs_data_t*,obs_source_t *source) {
    proc_handler_add(obs_source_get_proc_handler(source),
      "void hyperdsp_filter_telemetry_v1(in ptr frame, out bool available)",fixture_read,nullptr);
    return reinterpret_cast<void*>(1);
}
static uint32_t dimension(void*) {return 64;}
static void *video_create(obs_data_t*,obs_source_t*) {
    std::array<uint32_t,64*64> pixels;
    pixels.fill(0xff876543);
    const uint8_t *data=reinterpret_cast<const uint8_t*>(pixels.data());
    obs_enter_graphics();
    auto *tex=gs_texture_create(64,64,GS_RGBA,1,&data,0);
    obs_leave_graphics();
    return tex;
}
static void video_destroy(void *p) {
    obs_enter_graphics();gs_texture_destroy(static_cast<gs_texture_t*>(p));obs_leave_graphics();
}
static void video_render(void *p,gs_effect_t*) {obs_source_draw(static_cast<gs_texture_t*>(p),0,0,64,64,false);}
static bool module(const char *bin,const char *data) {
    obs_module_t *m=nullptr;
    return obs_open_module(&m,bin,data)==MODULE_SUCCESS && obs_init_module(m);
}
struct Status {bool available; std::array<int,3> bands;};
static Status status(obs_source_t *f) {
    calldata_t d;calldata_init(&d);
    bool ready=proc_handler_call(obs_source_get_proc_handler(f),"framerot_audio_status_v1",&d);
    Status s{ready&&calldata_bool(&d,"available"),
        {int(calldata_int(&d,"low")),int(calldata_int(&d,"mid")),int(calldata_int(&d,"high"))}};
    calldata_free(&d);return s;
}
int main(int argc,char **argv) {
    if((argc!=3&&argc!=4&&argc!=5)||!obs_startup("en-US",nullptr,nullptr))return 2;
    const bool real=argc==5;
    obs_audio_info ai{};ai.samples_per_sec=48000;ai.speakers=SPEAKERS_STEREO;
    if(!obs_reset_audio(&ai))return 3;
    obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;
    vi.base_width=vi.base_height=vi.output_width=vi.output_height=64;
    vi.output_format=VIDEO_FORMAT_RGBA;vi.scale_type=OBS_SCALE_DISABLE;
    if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS)return 4;
    if(!module(argv[1],argv[2]) || (real&&!module(argv[3],argv[4])))return 5;
    obs_source_info audio{};audio.id="route_audio";audio.type=OBS_SOURCE_TYPE_INPUT;
    audio.output_flags=OBS_SOURCE_AUDIO;audio.get_name=name;audio.create=dummy;audio.destroy=destroy;
    obs_register_source(&audio);
    obs_source_info video{};video.id="route_video";video.type=OBS_SOURCE_TYPE_INPUT;
    video.output_flags=OBS_SOURCE_VIDEO;video.get_name=name;video.create=video_create;video.destroy=video_destroy;
    video.get_width=dimension;video.get_height=dimension;video.video_render=video_render;
    obs_register_source(&video);
    if(!real) {
        obs_source_info f{};f.id="hyperdsp_transient_filter";f.type=OBS_SOURCE_TYPE_FILTER;
        f.output_flags=OBS_SOURCE_AUDIO;f.get_name=name;f.create=fixture_create;f.destroy=destroy;
        obs_register_source(&f);
    }
    auto *a=obs_source_create("route_audio","route audio",nullptr,nullptr);
    auto *v=obs_source_create("route_video","route video",nullptr,nullptr);
    auto *hs=obs_data_create();obs_data_set_int(hs,"mode",2);
    auto *h=obs_source_create_private("hyperdsp_transient_filter","Transient",hs);
    obs_source_filter_add(a,h);
    auto *fs=obs_data_create();obs_data_set_int(fs,"mode",9);
    obs_data_set_bool(fs,"layer_compressed",true);
    obs_data_set_int(fs,"frequency_low",150);obs_data_set_int(fs,"frequency_mid",-80);
    obs_data_set_int(fs,"frequency_high",20);
    obs_data_set_int(fs,"audio_depth",100);
    obs_data_set_string(fs,"audio_source",obs_source_get_uuid(a));
    obs_data_set_string(fs,"audio_filter","Transient");
    auto *f=obs_source_create_private("framerot_filter","Mosh",fs);
    obs_source_filter_add(v,f);
    obs_set_output_source(0,v);obs_set_output_source(1,a);
    const std::array<int,3> manual{150,-80,20};
    const std::array<int,3> expected{200,-100,120};
    uint64_t samples=0;
    auto render=[&](bool feed) {
        if(feed && real) {
            std::array<float,480> l{},r{};
            // Pulse each band in succession, including both onsets and decay.
            for(unsigned j=0;j<480;++j) {
                const unsigned block=unsigned(samples/480);
                const double hz=block%90<30?80:block%90<60?1000:6000;
                const double amp=block%15<6?.65:0.;
                l[j]=r[j]=float(amp*std::sin(6.28318530718*hz*(samples+j)/48000));
            }
            obs_source_audio d{};d.data[0]=(uint8_t*)l.data();d.data[1]=(uint8_t*)r.data();
            d.frames=480;d.speakers=SPEAKERS_STEREO;d.format=AUDIO_FORMAT_FLOAT_PLANAR;
            d.samples_per_sec=48000;d.timestamp=os_gettime_ns();obs_source_output_audio(a,&d);samples+=480;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
        obs_enter_graphics();
        auto *target=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
        if(gs_texrender_begin_with_color_space(target,64,64,GS_CS_SRGB)) {
            gs_projection_push();gs_ortho(0,64,0,64,-100,100);
            obs_source_video_render(v);gs_projection_pop();gs_texrender_end(target);
        }
        gs_texrender_destroy(target);obs_leave_graphics();
        return status(f);
    };
    auto until=[&](bool feed,auto predicate,int count=100) {
        for(int i=0;i<count;++i)if(predicate(render(feed)))return true;
        return false;
    };
    auto modulated=[&](Status s) {
        return s.available && (real?s.bands!=manual:s.bands==expected);
    };
    auto fallback=[&](Status s){return !s.available && s.bands==manual;};
    // Validate the saved UUID resolves to a visible input and a selectable
    // filter, not merely a manually constructed configuration.
    auto *props=obs_source_properties(f);
    auto *sources=obs_properties_get(props,"audio_source");
    auto *filters=obs_properties_get(props,"audio_filter");
    bool source_listed=false,filter_listed=false;
    for(size_t i=0;sources&&i<obs_property_list_item_count(sources);++i)
        source_listed|=std::strcmp(obs_property_list_item_string(sources,i),obs_source_get_uuid(a))==0;
    for(size_t i=0;filters&&i<obs_property_list_item_count(filters);++i)
        filter_listed|=std::strcmp(obs_property_list_item_string(filters,i),"Transient")==0;
    obs_properties_destroy(props);
    if(argc==4){
        // Missing provider, then late module load without recreating the filter.
        obs_data_set_int(fs,"audio_depth",0);
        obs_data_set_int(fs,"timeline_signal",1);
        obs_data_set_int(fs,"timeline_band",1);
        obs_data_set_int(fs,"timeline_depth",100);
        obs_source_update(f,fs);
        if(!until(false,fallback))return 30;
        if(!module(argv[3],argv[2]))return 31;
        auto *peer=obs_get_module("timeline");
        if(!peer)return 32;
        auto setMode=reinterpret_cast<void(*)(int)>(os_dlsym(obs_get_module_lib(peer),"fixture_timeline_mode"));
        if(!setMode)return 33;
        auto check=[&](std::array<int,3> want){
            return until(false,[&](Status s){return s.bands==want;});
        };
        if(!check({150,-30,20}))return 34;
        // Separate the inputs: Timeline works without an audio UUID, and
        // a simultaneous HyperDSP route remains active when Timeline expires.
        obs_data_set_string(fs,"audio_source","");obs_source_update(f,fs);
        if(!check({150,-30,20}))return 39;
        obs_data_set_string(fs,"audio_source",obs_source_get_uuid(a));
        obs_data_set_int(fs,"audio_depth",100);obs_source_update(f,fs);
        if(!check({200,-50,120}))return 40;
        setMode(1);if(!check(expected))return 41;setMode(0);
        obs_data_set_int(fs,"audio_depth",0);obs_source_update(f,fs);

        obs_data_set_int(fs,"timeline_signal",3); // Accent hit
        obs_data_set_int(fs,"timeline_band",2);
        obs_data_set_int(fs,"timeline_depth",-100);obs_source_update(f,fs);
        if(!check({150,-80,-55}))return 35;
        for(int mode:{1,2,3}){
            setMode(mode);if(!check(manual))return 36;
            setMode(0);if(!check({150,-80,-55}))return 37;
        }
        obs_data_set_int(fs,"timeline_depth",0);obs_source_update(f,fs);
        if(!check(manual))return 42;
        obs_data_set_int(fs,"timeline_depth",100);
        obs_data_set_int(fs,"timeline_signal",999);obs_source_update(f,fs);
        if(!check(manual))return 43;
        obs_data_set_int(fs,"timeline_signal",1);
        obs_data_set_int(fs,"timeline_band",0);obs_data_set_int(fs,"timeline_depth",200);obs_source_update(f,fs);
        if(!check({200,-80,20}))return 44;
        obs_data_set_int(fs,"timeline_signal",0);obs_source_update(f,fs);
        if(!check(manual))return 38;
        auto *saved=obs_source_get_settings(f);
        const bool unchanged=obs_data_get_int(saved,"frequency_low")==150&&
            obs_data_get_int(saved,"frequency_mid")==-80&&obs_data_get_int(saved,"frequency_high")==20;
        obs_data_release(saved);
        if(!unchanged)return 45;
        std::printf("TIMELINE_ROUTE late load, audience, accent, stale, invalid, absent, disabled PASS\n");
        obs_set_output_source(0,nullptr);obs_set_output_source(1,nullptr);
        obs_source_filter_remove(v,f);obs_source_filter_remove(a,h);
        obs_source_release(f);obs_source_release(h);obs_source_release(v);obs_source_release(a);
        obs_data_release(hs);obs_data_release(fs);obs_shutdown();return 0;
    }
    bool routed=until(true,modulated,200);
    std::array<bool,3> changed{};
    if(real) {
        // Exercise distinct bass, mid and treble bursts with the real DSP.
        for(int i=0;i<100;++i) {
            auto s=render(true);
            if(s.available)for(int b=0;b<3;++b)changed[b]|=s.bands[b]!=manual[b];
        }
    } else changed={routed,routed,routed};
    bool stale=false,wrong_kind=true,invalid=true;
    if(!real) {
        fixture_stale=true;stale=until(false,fallback);fixture_stale=false;
        routed=until(true,modulated)&&routed;
        fixture_kind=4;wrong_kind=until(false,fallback);fixture_kind=5;
        routed=until(true,modulated)&&routed;
        fixture_kind=6;invalid=until(false,fallback);fixture_kind=5;
    } else {
        // Require an actual period without audio before checking fallback.
        for(int i=0;i<55;++i)render(false);
        stale=until(false,fallback);
        obs_data_set_int(hs,"mode",1);obs_source_update(h,hs);
        for(int i=0;i<15;++i)render(true);
        wrong_kind=until(true,fallback);
        obs_data_set_int(hs,"mode",2);obs_source_update(h,hs);
    }
    bool recovered=until(true,modulated,200);
    obs_source_set_enabled(h,false);
    bool disabled=until(false,fallback);
    obs_source_set_enabled(h,true);
    recovered=until(true,modulated,200)&&recovered;
    obs_source_filter_remove(a,h);
    bool removed=until(false,fallback);
    obs_source_filter_add(a,h);
    recovered=until(true,modulated,200)&&recovered;
    obs_data_set_int(fs,"audio_depth",0);obs_source_update(f,fs);
    bool zero=until(true,fallback);
    auto *saved=obs_source_get_settings(f);
    bool unchanged=obs_data_get_int(saved,"frequency_low")==150 &&
        obs_data_get_int(saved,"frequency_mid")==-80 && obs_data_get_int(saved,"frequency_high")==20;
    obs_data_release(saved);
    std::printf("AUDIO_ROUTE provider=%s routed=%d bands=%d/%d/%d stale=%d wrong_kind=%d invalid=%s recovery=%d disabled=%d removed=%d zero_depth=%d manual_unchanged=%d source_list=%d filter_list=%d\n",
        real?"HyperDSP":"fixture",routed,changed[0],changed[1],changed[2],stale,wrong_kind,
        real?"not_injected":invalid?"pass":"fail",recovered,disabled,removed,zero,unchanged,source_listed,filter_listed);
    obs_set_output_source(0,nullptr);obs_set_output_source(1,nullptr);
    obs_source_filter_remove(v,f);obs_source_filter_remove(a,h);
    obs_source_release(f);obs_source_release(h);obs_source_release(v);obs_source_release(a);
    obs_data_release(fs);obs_data_release(hs);obs_wait_for_destroy_queue();obs_shutdown();
    return routed&&changed[0]&&changed[1]&&changed[2]&&stale&&wrong_kind&&invalid&&recovered&&disabled&&removed&&zero&&unchanged&&source_listed&&filter_listed?0:1;
}
