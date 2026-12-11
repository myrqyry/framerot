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
