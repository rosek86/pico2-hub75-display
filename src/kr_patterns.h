// kr_patterns.h
#ifndef KR_PATTERNS_H
#define KR_PATTERNS_H

#include <stdint.h>
#include "kr_render_timing.h"   // for WIDTH / HEIGHT / PWM_BITS

// Simple 8-bit RGB pixel type used by the framebuffer
typedef struct {
  uint8_t r;
  uint8_t g;
  uint8_t b;
} rgb8_t;

// Fill entire framebuffer with a single color
void kr_pattern_solid(rgb8_t fb[HEIGHT][WIDTH], rgb8_t color);

// Horizontal RGB gradient (R changes with X, G with Y, B = function of X+Y)
void kr_pattern_gradient_rgb(rgb8_t fb[HEIGHT][WIDTH], uint32_t frame);

// Checkerboard pattern (animated by frame index)
void kr_pattern_checkerboard(rgb8_t fb[HEIGHT][WIDTH],
                             uint32_t frame,
                             int cell_size);

// Horizontal stripes (animated by frame index)
void kr_pattern_stripes_h(rgb8_t fb[HEIGHT][WIDTH],
                          uint32_t frame,
                          int stripe_height);

// Vertical stripes (animated by frame index)
void kr_pattern_stripes_v(rgb8_t fb[HEIGHT][WIDTH],
                          uint32_t frame,
                          int stripe_width);

// Color waves using sine functions (nice for testing PWM + gamma)
void kr_pattern_color_waves(rgb8_t fb[HEIGHT][WIDTH],
                            uint32_t frame);

// Simple gamma test: vertical bands of increasing brightness
// Each band uses a different logical level (0..max_level) mapped via gamma LUT.
void kr_pattern_gamma_bars(rgb8_t fb[HEIGHT][WIDTH]);

// Radial "bullseye" waves similar to: sin(t - sqrt((x-7.5)^2 + (y-6)^2))
// White / red rings on black background.
void kr_pattern_radial_waves(rgb8_t fb[HEIGHT][WIDTH],
                             uint32_t frame);

// 64x64 full-screen pixel-art "mushroom" made from a 16x16 sprite scaled x4.
void kr_pattern_big_mushroom64(rgb8_t fb[HEIGHT][WIDTH]);

#endif // KR_PATTERNS_H
