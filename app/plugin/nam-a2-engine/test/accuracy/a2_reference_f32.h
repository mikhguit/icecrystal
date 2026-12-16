/*
 * The reference model (reference/a2_reference.c) compiled in float32. Its
 * distance from the double-precision reference is what float32 rounding
 * costs for a capture and signal: the yardstick of the accuracy test.
 *
 * The API of a2_reference.h, with the prefix a2_ref32_.
 */
#ifndef A2_REFERENCE_F32_H
#define A2_REFERENCE_F32_H

typedef struct a2_ref a2_ref32_t;

a2_ref32_t* a2_ref32_create(int channels, const float* weights, int num_weights);
void a2_ref32_destroy(a2_ref32_t* m);
void a2_ref32_reset(a2_ref32_t* m);
void a2_ref32_prewarm(a2_ref32_t* m);
void a2_ref32_process(a2_ref32_t* m, const float* input, double* output, int num_frames);

#endif
