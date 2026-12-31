/*
 * skeletor_xbox_keys.h -- key frames of the skeletal animations on the Xbox (OGX MOHAA).
 *
 * The files store a value per channel and frame. Most channels never move, and the
 * others are smooth, so only the frames that can't be rebuilt from their neighbours
 * are kept: a frame between two keys is interpolated. A frame is dropped only if what
 * the decoder gives for it stays within a tolerance of the value it had, so the error
 * doesn't add up along an animation.
 *
 * No engine dependencies: xbox/mohaa/tests/test_animkeys.cpp builds it on a PC.
 */
#pragma once

#include <math.h>

typedef struct {
    short nFrameNum;
    short v[3]; // rotation: quaternion x, y, z * 32767 (w >= 0); position: value / scale
} skanXboxKey_t;

// Longest run of frames between two keys that move (bounds the cost of packing)
#define XBOX_KEYS_MAX_SPAN 32
// Largest difference in any component of a quaternion (about 0.03 degrees)
#define XBOX_KEYS_ROT_TOLERANCE 0.0003f
// Largest difference in any axis of a position, in game units
#define XBOX_KEYS_POS_TOLERANCE 0.01f

static inline short XboxKeys_Round(float v)
{
    v = v > 32767.0f ? 32767.0f : (v < -32767.0f ? -32767.0f : v);
    return (short)(v + (v >= 0 ? 0.5f : -0.5f));
}

// The three stored components at a frame between (or at) keys a and b
static inline void XboxKeys_Lerp(const skanXboxKey_t *a, const skanXboxKey_t *b, int frame, float *out)
{
    const float t = (float)(frame - a->nFrameNum) / (float)(b->nFrameNum - a->nFrameNum);

    out[0] = a->v[0] + (b->v[0] - a->v[0]) * t;
    out[1] = a->v[1] + (b->v[1] - a->v[1]) * t;
    out[2] = a->v[2] + (b->v[2] - a->v[2]) * t;
}

// The three stored components at any frame; past the last key, the last key
static inline void XboxKeys_Sample(const skanXboxKey_t *keys, int numKeys, int frame, float *out)
{
    int lo = 0, hi = numKeys;

    if (numKeys <= 0) {
        out[0] = out[1] = out[2] = 0.0f;
        return;
    }

    // the first key at or after the frame
    while (lo < hi) {
        const int mid = (lo + hi) >> 1;
        if (keys[mid].nFrameNum >= frame) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    if (lo == numKeys) {
        lo--;
    } else if (lo > 0 && keys[lo].nFrameNum != frame) {
        XboxKeys_Lerp(&keys[lo - 1], &keys[lo], frame, out);
        return;
    }
    out[0] = keys[lo].v[0];
    out[1] = keys[lo].v[1];
    out[2] = keys[lo].v[2];
}

static inline void XboxKeys_ToQuat(const float *v, float *quat)
{
    float ww;

    quat[0] = v[0] * (1.0f / 32767.0f);
    quat[1] = v[1] * (1.0f / 32767.0f);
    quat[2] = v[2] * (1.0f / 32767.0f);
    ww      = 1.0f - quat[0] * quat[0] - quat[1] * quat[1] - quat[2] * quat[2];
    quat[3] = ww > 0.0f ? sqrtf(ww) : 0.0f;
}

// Whether two stored values are close enough to use one for the other. For a rotation
// w counts too: when it is near 0, a small change in x, y, z is a big one in w.
static inline bool XboxKeys_Close(const float *a, const float *b, bool isRotation, float tolerance)
{
    float qa[4], qb[4];
    int   k;

    for (k = 0; k < 3; k++) {
        if (fabsf(a[k] - b[k]) > tolerance) {
            return false;
        }
    }
    if (!isRotation) {
        return true;
    }
    XboxKeys_ToQuat(a, qa);
    XboxKeys_ToQuat(b, qb);
    return fabsf(qa[3] - qb[3]) * 32767.0f <= tolerance;
}

/*
==============
XboxKeys_Reduce

Keeps in place the frames of `keys` (one per frame, in order) that are needed.
Returns how many are left. The tolerance is in stored units.
==============
*/
static inline int XboxKeys_Reduce(skanXboxKey_t *keys, int numFrames, bool isRotation, float tolerance)
{
    int start, end, next, i, out;

    if (numFrames <= 1) {
        return numFrames;
    }

    // a channel that doesn't move: one key
    for (i = 1; i < numFrames; i++) {
        const float a[3] = {(float)keys[0].v[0], (float)keys[0].v[1], (float)keys[0].v[2]};
        const float b[3] = {(float)keys[i].v[0], (float)keys[i].v[1], (float)keys[i].v[2]};
        if (!XboxKeys_Close(a, b, isRotation, tolerance)) {
            break;
        }
    }
    if (i == numFrames) {
        return 1;
    }

    // the longest run from each key whose frames can all be interpolated. Written over
    // the frames already read: a key is never placed past the frame it comes from.
    out   = 1;
    start = 0;
    while (start < numFrames - 1) {
        const skanXboxKey_t first = keys[start];

        end = start + 1;
        for (next = start + 2; next < numFrames && next - start <= XBOX_KEYS_MAX_SPAN; next++) {
            for (i = start + 1; i < next; i++) {
                const float want[3] = {(float)keys[i].v[0], (float)keys[i].v[1], (float)keys[i].v[2]};
                float       got[3];

                XboxKeys_Lerp(&first, &keys[next], i, got);
                if (!XboxKeys_Close(want, got, isRotation, tolerance)) {
                    break;
                }
            }
            if (i < next) {
                break;
            }
            end = next;
        }
        keys[out++] = keys[end];
        start       = end;
    }
    return out;
}
