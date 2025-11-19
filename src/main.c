#include <stdio.h>
#include <stdint.h>
#include <math.h>

#include "pico/time.h"
#include "pico/stdlib.h"
#include "pico/multicore.h"

#include "hardware/pio.h"
#include "hardware/clocks.h"

#include "hub75_shift.pio.h"
#include "hub75_timing.pio.h"

#include "kr_render_timing.h"
#include "kr_patterns.h"
#include "kr_pixel_art.h"

#define R1  2
#define G1  3
#define B1  4
#define R2  5
#define G2  6
#define B2  7
#define A   8
#define B   9
#define C  10
#define D  11
#define E  12
#define OE 13   // active LOW
#define CLK 14  // PIO sideset
#define LAT 15  // latch

static rgb8_t fb_buffers[2][HEIGHT][WIDTH];
static rgb8_t (*fb_display)[WIDTH] = fb_buffers[0];
static rgb8_t (*fb_working)[WIDTH] = fb_buffers[1];

// static uint32_t on_ticks;
// static uint32_t off_ticks;
// static float global_brightness;
static void animate_framebuffer(uint32_t frame_index);

static uint8_t gamma_lut[256];
static float g_brightness = 1.0f;  // 0.0 .. 1.0

static void init_gamma_lut(float gamma, int pwm_bits) {
  int max_level = (1 << pwm_bits) - 1;

  for (int i = 0; i < 256; ++i) {
    float x = (float)i / 255.0f;
    float y = powf(x, gamma);
    int level = (int)lroundf(y * max_level);
    if (level < 0) level = 0;
    if (level > max_level) level = max_level;
    gamma_lut[i] = (uint8_t)level;
  }
}

static void core1_entry(void);

// Map one logical row address (0..31) to:
// - top row:    fb[row_addr][col]
// - bottom row: fb[row_addr + 32][col]
// and queue both pixel data (SM0) and timing (SM1).
static void hub75_queue_row_bitplane(PIO pio,
                            uint sm_shift,
                            uint sm_time,
                            int row_addr,
                            int bit,
                            uint32_t on_ticks,
                            uint32_t off_ticks) {
  if (row_addr < 0) row_addr = 0;
  if (row_addr >= SCAN) row_addr = SCAN - 1;
  if (bit < 0) bit = 0;
  if (bit >= PWM_BITS) bit = PWM_BITS - 1;

  int top_row    = row_addr;       // 0..31
  int bottom_row = row_addr + 32;  // 32..63

  for (int col = 0; col < WIDTH; ++col) {
    rgb8_t top_px    = fb_display[top_row][col];      // 0..255
    rgb8_t bottom_px = fb_display[bottom_row][col];   // 0..255

    // 0..255 → 0..63 via gamma LUT
    uint8_t top_r_lvl    = gamma_lut[top_px.r];
    uint8_t top_g_lvl    = gamma_lut[top_px.g];
    uint8_t top_b_lvl    = gamma_lut[top_px.b];

    uint8_t bottom_r_lvl = gamma_lut[bottom_px.r];
    uint8_t bottom_g_lvl = gamma_lut[bottom_px.g];
    uint8_t bottom_b_lvl = gamma_lut[bottom_px.b];

    uint32_t word = 0;

    // top half → R1,G1,B1
    if ((top_r_lvl    >> bit) & 1u) word |= (1u << 0);
    if ((top_g_lvl    >> bit) & 1u) word |= (1u << 1);
    if ((top_b_lvl    >> bit) & 1u) word |= (1u << 2);

    // bottom half → R2,G2,B2
    if ((bottom_r_lvl >> bit) & 1u) word |= (1u << 3);
    if ((bottom_g_lvl >> bit) & 1u) word |= (1u << 4);
    if ((bottom_b_lvl >> bit) & 1u) word |= (1u << 5);

    pio_sm_put_blocking(pio, sm_shift, word);
  }

  // Timing for this (row, bit-plane)
  pio_sm_put_blocking(pio, sm_time, (uint32_t)row_addr);
  pio_sm_put_blocking(pio, sm_time, on_ticks);
  pio_sm_put_blocking(pio, sm_time, off_ticks);
}

int main(void){
  // Overclock system clock to 250 MHz (adjust if unstable)
  set_sys_clock_khz(250000, true);

  stdio_init_all();

  // --- Initialize framebuffer with a simple RGB pattern ---
  animate_framebuffer(0);

    // e.g. gamma 2.2 commonly used for LEDs / displays
  init_gamma_lut(1.4f, PWM_BITS);

  const uint pins[] = { R1,G1,B1,R2,G2,B2, A,B,C,D,E, OE,CLK,LAT };
  for (int i = 0; i < (int)(sizeof(pins)/sizeof(pins[0])); ++i){
    gpio_init(pins[i]);
    gpio_set_dir(pins[i], true);
    gpio_put(pins[i], 0);
  }
  gpio_put(OE, 1); // panel off (active LOW)

  PIO pio = pio0;

  // ===================== SM0: data shifter (R1..B2 + CLK) =====================
  uint sm_shift = pio_claim_unused_sm(pio, true);
  uint off_shift = pio_add_program(pio, &hub75_shift_program);

  pio_sm_config c0 = hub75_shift_program_get_default_config(off_shift);

  sm_config_set_out_pins(&c0, R1, 6);
  sm_config_set_sideset_pins(&c0, CLK);

  for (int i = 0; i < 6; ++i) {
    pio_gpio_init(pio, R1 + i);
  }
  pio_gpio_init(pio, CLK);
  pio_sm_set_consecutive_pindirs(pio, sm_shift, R1, 6, true);
  pio_sm_set_consecutive_pindirs(pio, sm_shift, CLK, 1, true);

  // Keep SM0 PIO instruction clock at a safe frequency for the panel.
  // For example: 80 MHz instruction clock → 80 / 4 ≈ 20 MHz pixel clock.
  uint32_t clk_sys_hz = clock_get_hz(clk_sys);
  const float sm0_target_instr_hz = 80e6f;
  float sm0_clkdiv = (float)clk_sys_hz / sm0_target_instr_hz;
  if (sm0_clkdiv < 1.0f) sm0_clkdiv = 1.0f;  // do not go below 1

  sm_config_set_clkdiv(&c0, sm0_clkdiv);

  sm_config_set_out_shift(&c0, true, false, 32);

  pio_sm_init(pio, sm_shift, off_shift, &c0);

  // ===================== SM1: timing (A..E + LAT + OE) =======================
  uint sm_time = pio_claim_unused_sm(pio, true);
  uint off_time = pio_add_program(pio, &hub75_timing_program);

  pio_sm_config c1 = hub75_timing_program_get_default_config(off_time);

  // OUT pins: A..E (5)
  sm_config_set_out_pins(&c1, A, 5);
  // LAT as sideset
  sm_config_set_sideset_pins(&c1, LAT);
  // OE as SET pin
  sm_config_set_set_pins(&c1, OE, 1);

  // Switch pins to PIO and set directions
  for (int i = 0; i < 5; ++i) {
    pio_gpio_init(pio, A + i);
  }
  pio_gpio_init(pio, LAT);
  pio_gpio_init(pio, OE);

  pio_sm_set_consecutive_pindirs(pio, sm_time, A,   5, true);
  pio_sm_set_consecutive_pindirs(pio, sm_time, LAT, 1, true);
  pio_sm_set_consecutive_pindirs(pio, sm_time, OE,  1, true);

  // SM1 clock for brightness timing
  const float sm1_clkdiv = 1.0f;
  sm_config_set_clkdiv(&c1, sm1_clkdiv);
  sm_config_set_out_shift(&c1, true, false, 32); // explicit pulls

  pio_sm_init(pio, sm_time, off_time, &c1);

  kr_render_timing_init_t timing_init = {
    .clk = clock_get_hz(clk_sys),
    .sm1_clkdiv = sm1_clkdiv
  };
  kr_render_timing_init(&timing_init);

  // ===================== Global brightness timing ============================
  // Global brightness 0.0 .. 1.0 (duty inside each slot)
  // global_brightness = 0.05f;
  // kr_render_timing_brightness_ticks_t bticks =
  //   kr_render_timing_global_brightness_ticks(global_brightness);
  // on_ticks = bticks.on_ticks;
  // off_ticks = bticks.off_ticks;

  // ===================== Bootstrap pipeline =================================
  // Clear IRQ1 flag
  pio->irq = 1u << 1;

  // Now enable both state machines
  pio_sm_set_enabled(pio, sm_shift, true);
  pio_sm_set_enabled(pio, sm_time, true);

  // Preload first row (row_addr = 0) into both SMs
  uint32_t on0, off0;
  kr_render_timing_get_on_off(0, &on0, &off0);

  // Preload first row (row_addr = 0, bit = 0) into both SMs
  hub75_queue_row_bitplane(pio, sm_shift, sm_time,
                           0,     // row_addr
                           0,     // bit-plane
                           on0,
                           off0);

  multicore_launch_core1(core1_entry);

  int cur_row = 0;
  int cur_bit = 0;

  while (1) {
    // Wait for SM1 IRQ0: this happens at the START of visible window
    // for the *current* row (OE=0). During this window we must load
    // pixel data for the NEXT row into SM0.
    while (!(pio->irq & (1u << 1))) {
      tight_loop_contents();
    }
    pio->irq = 1u << 1;   // clear IRQ0

    int next_row = cur_row + 1;
    int next_bit = cur_bit;

    if (next_row >= SCAN) {
      next_row = 0;
      next_bit++;
      if (next_bit >= PWM_BITS) {
        next_bit = 0;

        if (multicore_fifo_rvalid()) {
          multicore_fifo_pop_blocking();

          // Swap buffers (pointer swap is zero-time)
          rgb8_t (*tmp)[WIDTH] = fb_display;
          fb_display = fb_working;
          fb_working = tmp;
        }
      }
    }

    // Queue NEXT row into both SMs
    uint32_t on_next, off_next;
    kr_render_timing_get_on_off(next_bit, &on_next, &off_next);

    // Queue NEXT (row, bit-plane) into both SMs
    hub75_queue_row_bitplane(pio, sm_shift, sm_time,
                             next_row,
                             next_bit,
                             on_next,
                             off_next);

    cur_row = next_row;
    cur_bit = next_bit;
  }

  return 0;
}

static void core1_entry(void) {
  uint32_t frame = 0;
  uint64_t last  = time_us_64();

  while (1) {
    uint64_t now = time_us_64();

    if (now - last < 16666) {   // ~60 Hz animation update
      continue;
    }

    last = now;

    // Update framebuffer contents
    animate_framebuffer(frame);

    // Notify core0: "new frame + new brightness"
    multicore_fifo_push_blocking(1);

    frame++;
  }
}


static void animate_framebuffer(uint32_t frame_index)
{
  static float brightness = 1.0f;
  static int   dir        = -1;

  // Simple breathing effect for global brightness
  brightness += dir * 0.01f;
  if (brightness > 1.0f) { brightness = 1.0f;  dir = -1; }
  if (brightness < 0.1f) { brightness = 0.1f;  dir = +1; }

  // Apply global brightness to timing model
  // kr_render_timing_set_brightness(brightness);

  // Example: choose pattern here
  // kr_pattern_solid(fb_working, (rgb8_t){255, 255, 255});
  // kr_pattern_gradient_rgb(fb_working, frame_index);
  // kr_pattern_checkerboard(fb_working, frame_index, 4);
  // kr_pattern_stripes_h(fb_working, frame_index, 4);
  // kr_pattern_stripes_v(fb_working, frame_index, 4);
  // kr_pattern_color_waves(fb_working, frame_index);
  // kr_pattern_gamma_bars(fb_working);
  // kr_pattern_radial_waves(fb_working, frame_index);
  // kr_pattern_big_mushroom64(fb_working);

  const rgb8_t (*buffer)[64];
  const rgb8_t (*kr_pixel_art_sets[])[64] = {
    kr_pixel_art_ship,
    kr_pixel_art_biomecha,
    kr_pixel_art_mario,
    kr_pixel_art_luigi,
      // kr_pixel_art_forest,
      // kr_pixel_art_ragnarok,
      // kr_pixel_art_shaman,
    kr_pixel_art_unicorn1,
    kr_pixel_art_unicorn2,
    kr_pixel_art_mermaid1,
    // kr_pixel_art_mermaid2,
  };

  static int art_index = 0;
  static uint64_t last = 0;

  if (last == 0) {
    last = time_us_64();
  }
  uint64_t now = time_us_64();

  if (now - last >= 5 * 1e6) {
    last = now;
    art_index = (art_index + 1) % (sizeof(kr_pixel_art_sets) / sizeof(kr_pixel_art_sets[0]));
  }

  buffer = kr_pixel_art_sets[art_index];

  for (int y = 0; y < HEIGHT; ++y) {
    for (int x = 0; x < WIDTH; ++x) {
      fb_working[y][x] = buffer[y][x];
    }
  }
}
