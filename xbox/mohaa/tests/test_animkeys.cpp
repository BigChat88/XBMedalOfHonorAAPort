// Checks skeletor_xbox_keys.h: every frame of every channel must come back within the
// tolerance, whatever the motion, and channels that don't move must take one key.
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "../../../third_party/openmohaa/code/skeletor/skeletor_xbox_keys.h"

static int failures;

static float rnd(void) { return rand() / (float)RAND_MAX * 2.0f - 1.0f; }

#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

// Reduces a channel, samples every frame back and compares. Returns the keys kept.
static int check(const char *name, std::vector<skanXboxKey_t> in, bool rot, float tol)
{
    std::vector<skanXboxKey_t> keys = in;
    const int n = XboxKeys_Reduce(keys.data(), (int)in.size(), rot, tol);
    float worst = 0;

    CHECK(n >= 1 && n <= (int)in.size(), "%s: %d keys", name, n);
    CHECK(keys[0].nFrameNum == 0, "%s: first key", name);
    for (int k = 1; k < n; k++)
        CHECK(keys[k].nFrameNum > keys[k - 1].nFrameNum, "%s: key order at %d", name, k);

    for (int f = 0; f < (int)in.size(); f++) {
        float want[3] = {(float)in[f].v[0], (float)in[f].v[1], (float)in[f].v[2]}, got[3];
        XboxKeys_Sample(keys.data(), n, f, got);
        if (rot) {
            float a[4], b[4];
            XboxKeys_ToQuat(want, a);
            XboxKeys_ToQuat(got, b);
            for (int k = 0; k < 4; k++)
                worst = fmaxf(worst, fabsf(a[k] - b[k]) * 32767.0f);
        } else {
            for (int k = 0; k < 3; k++)
                worst = fmaxf(worst, fabsf(want[k] - got[k]));
        }
    }
    CHECK(worst <= tol * 1.001f + 0.01f, "%s: error %g over %g", name, worst, tol);
    // past the end: the last frame, within the tolerance
    float end[3];
    XboxKeys_Sample(keys.data(), n, 30000, end);
    CHECK(fabsf(end[0] - in.back().v[0]) <= tol, "%s: past the end", name);
    return n;
}

static skanXboxKey_t rotKey(int f, float x, float y, float z, float w)
{
    const float l = sqrtf(x * x + y * y + z * z + w * w), s = (w < 0 ? -32767.0f : 32767.0f) / l;
    skanXboxKey_t k = {(short)f, {XboxKeys_Round(x * s), XboxKeys_Round(y * s), XboxKeys_Round(z * s)}};
    return k;
}

int main(void)
{
    const float rotTol = XBOX_KEYS_ROT_TOLERANCE * 32767.0f;
    const int   sizes[] = {1, 2, 3, 5, 31, 32, 33, 34, 100, 1000, 5000};
    long        frames = 0, keys = 0;

    srand(1);
    for (int n : sizes) {
        std::vector<skanXboxKey_t> still, noise, swing, snap, flip, line;
        for (int f = 0; f < n; f++) {
            const float t = f * 0.05f;
            still.push_back(rotKey(f, 0.1f, -0.2f, 0.3f, 0.9f));
            noise.push_back(rotKey(f, rnd(), rnd(), rnd(), rnd()));
            swing.push_back(rotKey(f, 0.3f * sinf(t), 0.2f * cosf(t * 0.7f), 0.1f, 1.0f));
            snap.push_back(f < n / 2 ? rotKey(f, 0, 0, 0, 1) : rotKey(f, 0.7f, 0, 0, 0.7f));
            // a full turn: w goes through 0 and the stored sign flips
            flip.push_back(rotKey(f, sinf(t), 0.1f * sinf(t), 0, cosf(t)));
            skanXboxKey_t k = {(short)f, {(short)(f * 5), (short)(-f * 2), 7}};
            line.push_back(k);
        }
        CHECK(check("still", still, true, rotTol) == 1, "still takes one key");
        check("noise", noise, true, rotTol);
        frames += n;
        keys += check("swing", swing, true, rotTol);
        check("snap", snap, true, rotTol);
        check("flip", flip, true, rotTol);
        check("line", line, false, 1.0f);
        for (float tol : {0.0f, 0.3f, 3.0f, 500.0f})
            check("position noise", noise, false, tol);
    }

    // random walks, many shapes
    for (int i = 0; i < 2000; i++) {
        std::vector<skanXboxKey_t> walk;
        float x = rnd(), y = rnd(), z = rnd(), w = rnd(), step = powf(10.0f, rnd() * 2 - 2);
        const int n = 1 + rand() % 200;
        for (int f = 0; f < n; f++) {
            walk.push_back(rotKey(f, x, y, z, w));
            if (rand() % 3) { x += rnd() * step; y += rnd() * step; z += rnd() * step; w += rnd() * step; }
        }
        check("walk", walk, true, rotTol);
    }

    // no keys at all must not read anything
    float out[3];
    XboxKeys_Sample(NULL, 0, 5, out);
    CHECK(out[0] == 0 && out[1] == 0 && out[2] == 0, "empty channel");

    printf("%s: %d failures; swinging bone: %ld frames -> %ld keys\n", failures ? "FAIL" : "OK", failures, frames, keys);
    return failures != 0;
}
