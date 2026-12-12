#include <obs-module.h>
#include <atomic>
#include "shared/audience_envelope_v1.hpp"
#include "shared/music_intent_v1.h"
OBS_DECLARE_MODULE()
static std::atomic<int> mode{0};
MODULE_EXPORT void fixture_timeline_mode(int v){mode=v;}
MODULE_EXPORT bool timeline_audience_envelope_v1(synapse::AudienceEnvelopeV1 *out,uint32_t size){
    if(!out||size!=sizeof(*out)||mode==3)return false;
    *out={};out->session=1;out->timestamp_ns=os_gettime_ns()-(mode==1?800000000ULL:0);
    out->level=mode==2?NAN:.5f;return true;
}
MODULE_EXPORT bool timeline_music_intent_v1(synapse_music_intent_v1 *out,uint32_t size){
    if(!out||size!=sizeof(*out)||mode==3)return false;
    *out={};out->version=1;out->size=sizeof(*out);out->timestamp_ns=os_gettime_ns()-(mode==1?110000000ULL:0);
    out->levels[SYNAPSE_ACCENT_HIT]=mode==2?NAN:.75f;return true;
}
bool obs_module_load(){return true;}
