// kr_patterns.c
#include "kr_patterns.h"
#include <math.h>

// Helper: clamp integer to 0..255
static inline uint8_t clamp_u8(int v) {
  if (v < 0)   return 0;
  if (v > 255) return 255;
  return (uint8_t)v;
}

// Helper: wrap value into 0..(m-1)
static inline int wrap_int(int v, int m) {
  if (m <= 0) return 0;
  v %= m;
  if (v < 0) v += m;
  return v;
}

void kr_pattern_solid(rgb8_t fb[HEIGHT][WIDTH], rgb8_t color) {
  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {
      fb[y][x] = color;
    }
  }
}

void kr_pattern_gradient_rgb(rgb8_t fb[HEIGHT][WIDTH], uint32_t frame) {
  // Slow horizontal movement of the gradient
  int shift = (frame / 4) % WIDTH;

  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {
      int xx = wrap_int(x + shift, WIDTH);

      // R varies with X, G with Y, B with (X+Y)
      uint8_t r = (uint8_t)((xx * 255) / (WIDTH  - 1));
      uint8_t g = (uint8_t)((y  * 255) / (HEIGHT - 1));
      uint8_t b = (uint8_t)(((xx + y) * 255) / (WIDTH + HEIGHT - 2));

      fb[y][x].r = r;
      fb[y][x].g = g;
      fb[y][x].b = b;
    }
  }
}

void kr_pattern_checkerboard(rgb8_t fb[HEIGHT][WIDTH],
                             uint32_t frame,
                             int cell_size) {
  if (cell_size <= 0) cell_size = 4;
  // Make the board slowly slide diagonally
  int offset = (int)(frame / 6);

  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {
      int cx = (x + offset) / cell_size;
      int cy = (y + offset) / cell_size;
      int checker = (cx + cy) & 1;

      if (checker == 0) {
        fb[y][x].r = 255;
        fb[y][x].g = 255;
        fb[y][x].b = 255;
      } else {
        fb[y][x].r = 0;
        fb[y][x].g = 0;
        fb[y][x].b = 0;
      }
    }
  }
}

void kr_pattern_stripes_h(rgb8_t fb[HEIGHT][WIDTH],
                          uint32_t frame,
                          int stripe_height) {
  if (stripe_height <= 0) stripe_height = 4;
  int offset = (int)(frame / 6);

  for (int y = 0; y < HEIGHT; ++y) {
    int band = ((y + offset) / stripe_height) & 3; // 4 repeating bands

    for (int x = 0; x < WIDTH; ++x) {
      rgb8_t c = {0, 0, 0};

      switch (band) {
        case 0: c.r = 255; break;           // red
        case 1: c.g = 255; break;           // green
        case 2: c.b = 255; break;           // blue
        case 3: c.r = c.g = c.b = 255; break; // white
      }

      fb[y][x] = c;
    }
  }
}

void kr_pattern_stripes_v(rgb8_t fb[HEIGHT][WIDTH],
                          uint32_t frame,
                          int stripe_width) {
  if (stripe_width <= 0) stripe_width = 4;
  int offset = (int)(frame / 6);

  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {
      int band = ((x + offset) / stripe_width) & 3;

      rgb8_t c = {0, 0, 0};

      switch (band) {
        case 0: c.r = 255; break;
        case 1: c.g = 255; break;
        case 2: c.b = 255; break;
        case 3: c.r = c.g = c.b = 255; break;
      }

      fb[y][x] = c;
    }
  }
}

void kr_pattern_color_waves(rgb8_t fb[HEIGHT][WIDTH],
                            uint32_t frame) {
  // Time parameter for smooth animation
  float t = (float)frame * 0.05f;

  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {
      float fx = (float)x / (float)WIDTH;
      float fy = (float)y / (float)HEIGHT;

      // 3 phase-shifted sine waves for R,G,B
      float v_r = 0.5f + 0.5f * sinf(6.28318f * (fx * 2.0f + t));
      float v_g = 0.5f + 0.5f * sinf(6.28318f * (fy * 2.0f + t + 0.33f));
      float v_b = 0.5f + 0.5f * sinf(6.28318f * ((fx + fy) * 1.5f + t + 0.66f));

      fb[y][x].r = (uint8_t)lroundf(v_r * 255.0f);
      fb[y][x].g = (uint8_t)lroundf(v_g * 255.0f);
      fb[y][x].b = (uint8_t)lroundf(v_b * 255.0f);
    }
  }
}

void kr_pattern_gamma_bars(rgb8_t fb[HEIGHT][WIDTH]) {
  // We want to see logical brightness steps from 0..(2^PWM_BITS-1)
  const int levels = (1 << PWM_BITS);   // e.g. 64 for PWM_BITS=6
  if (levels <= 0) return;

  // Each vertical band corresponds to one logical level
  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {
      int band = x * levels / WIDTH;   // 0..levels-1

      // Here we simply map band → 0..255 linearly.
      // Your gamma LUT in the main render pipeline will convert this.
      int v = (band * 255) / (levels - 1);

      fb[y][x].r = (uint8_t)v;
      fb[y][x].g = (uint8_t)v;
      fb[y][x].b = (uint8_t)v;
    }
  }
}

void kr_pattern_radial_waves(rgb8_t fb[HEIGHT][WIDTH],
                             uint32_t frame)
{
  // Time parameter (controls wave speed)
  float t = (float)frame * 0.05f;

  // Center of the panel in pixel coordinates
  float cx = (float)(WIDTH  - 1) * 0.5f;
  float cy = (float)(HEIGHT - 1) * 0.5f;

  // Compute maximum radius (corner distance) for scaling
  float max_dx = cx;
  float max_dy = cy;
  float max_r  = sqrtf(max_dx * max_dx + max_dy * max_dy);  // ~45 for 64x64

  // We want about 4 full waves from center to corner.
  // That means 4 * 2π phase change over [0..max_r].
  const float TWO_PI = 6.2831853f;
  float wave_count = 2.0f;              // target number of rings
  float k = (wave_count * TWO_PI) / max_r;

  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {

      float dx = (float)x - cx;
      float dy = (float)y - cy;
      float r  = sqrtf(dx * dx + dy * dy);

      // 1) Base sinus with scaled radius → ~4 rings across the panel
      float v = sinf(t - r * k);   // v in [-1, 1]

      // 2) Remap to 0..1
      float u = (v + 1.0f) * 0.5f;
      u = powf(u, 0.7f);  // widen the red region
      if (u < 0.f) u = 0.f;
      if (u > 1.f) u = 1.f;

      // 3) Optional smoothing curve (makes transitions softer)
      // u = u*u*(3.0f - 2.0f*u);

      // 4) Interpolate: white (u=0) → red (u=1)
      rgb8_t c;
      float r_chan = 255.0f;            // keep red at full
      float gb_chan = 255.0f * (1.0f - u); // fade G,B from 255 → 0

      c.r = (uint8_t)r_chan;           // always strong red
      c.g = (uint8_t)gb_chan;
      c.b = (uint8_t)gb_chan;

      fb[y][x] = c;
    }
  }
}
