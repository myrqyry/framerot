#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <cstring>
#include <obs.h>
#include <util/platform.h>
// Synapse compatibility adapter for the existing HyperDSP telemetry v1 ABI.
// Keep these definitions identical; no dependency on the provider binary
// at link time, no C++ objects with ownership cross the procedure boundary.
namespace hyperdsp {
enum class TelemetryKind : uint32_t {None,Dynamics,DynamicEq,Multiband,Transient,BandTransient};
struct NodeTelemetry {
    TelemetryKind kind=TelemetryKind::None;
    uint32_t mode=0;
    std::array<float,3> peak{},gain_db{};
    float frequency=0,q=0,low_hz=0,high_hz=0;
};
struct FilterTelemetryFrame {
    uint32_t version=1,size=sizeof(FilterTelemetryFrame);
    uint64_t stamp=0,epoch=0;
    unsigned rate=0;
    NodeTelemetry node{};
};
}
static_assert(sizeof(hyperdsp::FilterTelemetryFrame)==80);
static_assert(offsetof(hyperdsp::FilterTelemetryFrame,node)==28);

// Call from a control/worker context, never the audio or graphics callback.
// No provider ownership survives this function; the caller owns the snapshot.
namespace synapse {
inline constexpr uint64_t telemetry_fresh_ns=500000000ULL;
inline bool read_transient_v1(const char *source_uuid,const char *filter_name,
                             hyperdsp::FilterTelemetryFrame &snapshot)
{
    snapshot={};
    if(!source_uuid||!*source_uuid||!filter_name||!*filter_name)return false;
    auto *parent=obs_get_source_by_uuid(source_uuid);
    if(!parent)return false;
    if(obs_source_removed(parent)){obs_source_release(parent);return false;}
    auto *filter=obs_source_get_filter_by_name(parent,filter_name);
    obs_source_release(parent);
    if(!filter)return false;
    bool ok=false;
    hyperdsp::FilterTelemetryFrame frame{};
    const char *id=obs_source_get_unversioned_id(filter);
    if(id&&!obs_source_removed(filter)&&obs_source_enabled(filter)&&
       std::strcmp(id,"hyperdsp_transient_filter")==0) {
        calldata_t d;uint8_t storage[256];
        calldata_init_fixed(&d,storage,sizeof(storage));
        calldata_set_ptr(&d,"frame",&frame);
        ok=proc_handler_call(obs_source_get_proc_handler(filter),"hyperdsp_filter_telemetry_v1",&d)
           &&calldata_bool(&d,"available");
        calldata_free(&d);
    }
    obs_source_release(filter);
    const auto now=os_gettime_ns();
    if(!ok||frame.version!=1||frame.size!=sizeof(frame)||
       !frame.stamp||frame.stamp>now||now-frame.stamp>telemetry_fresh_ns)return false;
    if(frame.node.kind!=hyperdsp::TelemetryKind::Transient&&
       frame.node.kind!=hyperdsp::TelemetryKind::BandTransient)return false;
    for(float v:frame.node.peak)if(!std::isfinite(v)||v< -1||v>1)return false;
    snapshot=frame;
    return true;
}
}
