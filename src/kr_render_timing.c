#include "kr_render_timing.h"

#include <stdint.h>
#include <math.h>

// Target full-frame FPS (for timing model). You can later make this configurable.
static float    g_fps        = 100.0f;
static uint32_t g_clk_hz     = 0;
static float    g_sm1_hz     = 0.0f;

// Base timings for brightness = 1.0 (per bit-plane).
static uint32_t base_on_ticks[PWM_BITS];
static uint32_t base_total_ticks[PWM_BITS];  // on + off for brightness = 1.0

// Current timings after applying global brightness.
static uint32_t cur_on_ticks[PWM_BITS];
static uint32_t cur_off_ticks[PWM_BITS];

// Current global brightness (0.0 .. 1.0).
static float    g_brightness = 1.0f;

uint32_t kr_render_timing_init(const kr_render_timing_init_t *init) {
  g_clk_hz = init->clk;
  g_sm1_hz = (float)g_clk_hz / init->sm1_clkdiv;

  const int   sum_weights  = (1 << PWM_BITS) - 1; // e.g. 1+2+4+8 = 15 for PWM_BITS=4
  const float t_unit_s     = 1.0f / (g_fps * SCAN * (float)sum_weights);
  const float base_ticks_f = t_unit_s * g_sm1_hz;

  // Compute base ON time per bit-plane for brightness = 1.0
  for (int b = 0; b < PWM_BITS; ++b) {
    float on_f = base_ticks_f * (float)(1 << b);  // weighted: 1×,2×,4×,8×,...
    if (on_f < 20.0f) {
      // Avoid too short windows for small bit-planes
      on_f = 20.0f;
    }
    base_on_ticks[b] = (uint32_t)lroundf(on_f);
  }

  // You can choose a fixed base OFF time per bit-plane (small blanking).
  // Here we keep the same small OFF for all bit-planes.
  const uint32_t base_off = 20;

  for (int b = 0; b < PWM_BITS; ++b) {
    base_total_ticks[b] = base_on_ticks[b] + base_off;
  }

  // Start at full brightness
  kr_render_timing_set_brightness(1.0f);

  // For now we simply return 0. You could compute and return effective FPS here.
  return 0;
}

void kr_render_timing_set_brightness(float brightness) {
  if (brightness < 0.0f) brightness = 0.0f;
  if (brightness > 1.0f) brightness = 1.0f;
  g_brightness = brightness;

  for (int b = 0; b < PWM_BITS; ++b) {
    float on_f = (float)base_on_ticks[b] * g_brightness;

    // If brightness > 0, keep a minimal ON time so LSB does not vanish completely.
    if (g_brightness > 0.0f && on_f < 10.0f) {
      on_f = 10.0f;
    }

    // If brightness == 0, turn everything off.
    if (g_brightness == 0.0f) {
      on_f = 0.0f;
    }

    float off_f = (float)base_total_ticks[b] - on_f;
    if (off_f < 0.0f) {
      off_f = 0.0f;
    }

    cur_on_ticks[b]  = (uint32_t)lroundf(on_f);
    cur_off_ticks[b] = (uint32_t)lroundf(off_f);
  }
}

void kr_render_timing_get_on_off(int bit,
                                 uint32_t *on_ticks,
                                 uint32_t *off_ticks) {
  if (bit < 0) bit = 0;
  if (bit >= PWM_BITS) bit = PWM_BITS - 1;

  if (on_ticks)  *on_ticks  = cur_on_ticks[bit];
  if (off_ticks) *off_ticks = cur_off_ticks[bit];
}
