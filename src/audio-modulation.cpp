#include "audio-modulation.h"
#include <obs.h>
#include <util/platform.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "shared/hyperdsp_telemetry_v1.hpp"
static constexpr uint64_t freshness_ns=synapse::telemetry_fresh_ns;

bool framerot_audio_read(const char *source_uuid, const char *filter_name,
                         struct framerot_audio_frame *out)
{
    if (!out) return false;
    *out={};
    hyperdsp::FilterTelemetryFrame snapshot{};
    if (!synapse::read_transient_v1(source_uuid,filter_name,snapshot) ||
        snapshot.node.kind!=hyperdsp::TelemetryKind::BandTransient) return false;
    out->stamp=snapshot.stamp;
    std::copy(snapshot.node.peak.begin(),snapshot.node.peak.end(),out->contour);
    return true;
}

void framerot_audio_apply(int bands[3], int depth, const struct framerot_audio_frame *frame,
                          uint64_t now)
{
    if (!frame || !frame->stamp || frame->stamp>now || now-frame->stamp>freshness_ns) return;
    for (float v:frame->contour) if (!std::isfinite(v) || v< -1 || v>1) return;
    depth=std::clamp(depth,0,200);
    for (unsigned b=0;b<3;++b)
        bands[b]=std::clamp(bands[b]+int(std::lround(frame->contour[b]*depth)),-100,200);
}

#include "shared/audience_envelope_v1.hpp"
#include "shared/music_intent_v1.h"
bool framerot_timeline_read(int signal,struct framerot_timeline_frame *out)
{
    if(!out)return false;
    *out={};
    if(signal==1){
        synapse::AudienceEnvelopeV1 frame{};
        if(!synapse::read_audience_v1(frame))return false;
        *out={frame.timestamp_ns,frame.level,signal};
        return true;
    }
    if(signal<2||signal>=2+SYNAPSE_MUSIC_INTENT_FIELDS)return false;
    auto *module=obs_get_module("timeline");
    auto reader=module?reinterpret_cast<synapse_music_intent_reader_v1>(
        os_dlsym(obs_get_module_lib(module),"timeline_music_intent_v1")):nullptr;
    synapse_music_intent_v1 frame{};
    if(!reader||!reader(&frame,sizeof(frame))||!synapse_music_intent_valid(&frame,os_gettime_ns()))return false;
    *out={frame.timestamp_ns,frame.levels[signal-2],signal};
    return true;
}
void framerot_timeline_apply(int bands[3],int band,int depth,const struct framerot_timeline_frame *f,uint64_t now)
{
    if(!f||!f->stamp||f->stamp>now||f->signal<1||f->signal>=2+SYNAPSE_MUSIC_INTENT_FIELDS||
       band<0||band>2||!std::isfinite(f->level)||f->level<0||f->level>1)return;
    const auto age=now-f->stamp;
    if(f->signal==1?age>synapse::audience_fresh_ns:age>=100000000ULL)return;
    bands[band]=std::clamp(bands[band]+int(std::lround(f->level*std::clamp(depth,-200,200))),-100,200);
}
