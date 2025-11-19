#ifndef KR_RENDER_TIMING_H
#define KR_RENDER_TIMING_H

#include <stdint.h>

#define WIDTH     64
#define HEIGHT    64
#define SCAN      32          // 1/32 scan
#define PWM_BITS  6           // 6 bit-planes → 64 brightness levels per channel

typedef struct {
  uint32_t clk;        // system clock frequency (clock_get_hz(clk_sys))
  float    sm1_clkdiv; // clkdiv used for SM1 (timing PIO)
} kr_render_timing_init_t;

// Initialize timing model for one full frame.
// Returns 0 for now (can be extended to return effective FPS).
uint32_t kr_render_timing_init(const kr_render_timing_init_t *init);

// Set global brightness 0.0 .. 1.0.
// This scales ON-time of each bit-plane and compensates OFF-time so that
// total frame time remains constant.
void kr_render_timing_set_brightness(float brightness);

// Get ON/OFF ticks for a given PWM bit-plane (0..PWM_BITS-1) for the *current*
// global brightness setting.
void kr_render_timing_get_on_off(int bit,
                                 uint32_t *on_ticks,
                                 uint32_t *off_ticks);

#endif // KR_RENDER_TIMING_H
