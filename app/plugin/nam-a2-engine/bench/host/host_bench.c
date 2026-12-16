/*
 * Wall-clock benchmark for the NAM A2 engines of one target, on any host.
 *
 *   host_bench capture.namb [block...]        (default blocks: 16 32 48 64)
 *
 * The capture's .namb file says which model runs. For each block size it
 * processes 10 s of a test signal 7 times and reports the best run: time per
 * sample, and the share of one core a 48 kHz stream uses.
 *
 * It measures time, not cycles, so it runs anywhere and compares engines on
 * one machine; bench/cortex-a76 and bench/cortex-m7 count cycles on those
 * parts.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "nam_a2full.h"
#include "nam_a2lite.h"
#include "namb_reader.h"

enum { RATE = 48000, SECONDS = 10, RUNS = 7 };

static nam_a2lite_weights_t lite_weights;
static nam_a2lite_state_t lite_state;
static nam_a2lite_t lite;
static nam_a2full_weights_t full_weights;
static nam_a2full_state_t full_state;
static nam_a2full_t full;

static float test_signal[RATE * SECONDS];

static double now(void)
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s capture.namb [block...]\n", argv[0]);
        return 2;
    }
    FILE* f = fopen(argv[1], "rb");
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    void* data = malloc((size_t)size);
    if (!data || fread(data, 1, (size_t)size, f) != (size_t)size) {
        fprintf(stderr, "%s: read error\n", argv[1]);
        return 1;
    }
    fclose(f);

    namb_model_t m;
    namb_status_t st = namb_parse(data, (size_t)size, &m);
    if (st != NAMB_OK) {
        fprintf(stderr, "%s: %s\n", argv[1], namb_status_str(st));
        return 1;
    }
    const int is_lite = namb_check_a2lite(&m) == NAMB_OK;
    if (!is_lite && namb_check_a2full(&m) != NAMB_OK) {
        fprintf(stderr, "%s: not an A2-Lite or A2-Full capture\n", argv[1]);
        return 1;
    }
    const int max_frames = is_lite ? NAM_A2LITE_MAX_BUFFER_SIZE : NAM_A2FULL_MAX_BUFFER_SIZE;
    if (is_lite) {
        nam_a2lite_load_weights(&lite_weights, m.weights, (int)m.weight_count);
        nam_a2lite_init(&lite, &lite_weights, &lite_state);
    } else {
        nam_a2full_load_weights(&full_weights, m.weights, (int)m.weight_count);
        nam_a2full_init(&full, &full_weights, &full_state);
    }
    free(data);

    for (long i = 0; i < RATE * SECONDS; i++)
        test_signal[i] = 0.5f * sinf(i * 0.0131f) * (0.6f + 0.4f * sinf(i * 0.00007f)) + 0.1f * sinf(i * 0.37f);

    static const char* default_blocks[] = {"16", "32", "48", "64"};
    const char** blocks = argc > 2 ? (const char**)argv + 2 : default_blocks;
    const int num_blocks = argc > 2 ? argc - 2 : 4;

    printf("%s, %d s of audio, best of %d\n", is_lite ? "A2-Lite" : "A2-Full", SECONDS, RUNS);
    for (int b = 0; b < num_blocks; b++) {
        const int block = atoi(blocks[b]);
        if (block < 1 || block > max_frames) {
            printf("  block %4d: larger than this build's MAX_BUFFER_SIZE of %d\n", block, max_frames);
            continue;
        }
        const long n = (long)RATE * SECONDS / block * block;
        float out[4096];
        double best = 1e30, sum = 0.0;
        if (is_lite) {
            nam_a2lite_reset(&lite);
            nam_a2lite_prewarm(&lite);
        } else {
            nam_a2full_reset(&full);
            nam_a2full_prewarm(&full);
        }
        for (int run = 0; run < RUNS; run++) {
            const double t0 = now();
            for (long s = 0; s < n; s += block) {
                const float* in[1] = {test_signal + s};
                float* o[1] = {out};
                if (is_lite)
                    nam_a2lite_process(&lite, in, o, block);
                else
                    nam_a2full_process(&full, in, o, block);
                sum += out[0];
            }
            const double t = now() - t0;
            if (t < best)
                best = t;
        }
        printf("  block %4d: %7.1f ns/sample  %6.3f%% of one core  (checksum %.6g)\n", block, best / (double)n * 1e9,
               100.0 * best / SECONDS, sum);
    }
    return 0;
}
