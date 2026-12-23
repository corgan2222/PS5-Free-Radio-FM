/* What is done to the sound before it goes out: more bass, a room's echo, more than full volume. */
#pragma once
struct fx_set {
    int bass, reverb;       /* 0 to 100 each */
    float boost;            /* 1: as it is; more is held below clipping */
};
/* n frames of 48 kHz stereo in int16's range, in place. All off: the samples stay as they are. */
void fx_run(float *st, int n, const struct fx_set *s);
