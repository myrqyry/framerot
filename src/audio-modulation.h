#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
struct framerot_audio_frame {
    uint64_t stamp;
    float contour[3];
};
struct framerot_timeline_frame {
    uint64_t stamp;
    float level;
    int signal;
};
bool framerot_timeline_read(int signal,struct framerot_timeline_frame *out);
void framerot_timeline_apply(int bands[3],int band,int depth,const struct framerot_timeline_frame *frame,uint64_t now);
// Called off the graphics/audio paths. No provider ownership retained.
bool framerot_audio_read(const char *source_uuid, const char *filter_name,
                         struct framerot_audio_frame *out);
void framerot_audio_apply(int bands[3], int depth, const struct framerot_audio_frame *frame,
                          uint64_t now);
#ifdef __cplusplus
}
#endif
