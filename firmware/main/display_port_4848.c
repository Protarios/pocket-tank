/* Guition ESP32-4848S040. Pinout and ST7701 type 1 register values from
 * Guition's 4.0_LvglWidgets example and its Arduino_GFX panel header. */
#include "display_port.h"
#include "../../common/rgb4848.h"
#if defined(PT_4848_COPY_PAUSE) && defined(PT_4848_FLIP)
atomic_bool pt_rgb_copy_active;
#endif
#include <string.h>
#include <stdatomic.h>
#include "i2c_guard.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_panel_ops.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#ifndef PT_4848_BUFFER_LINES
#define PT_4848_BUFFER_LINES 16
#endif
enum { CS = 39, CLK = 48, DATA = 47, BL = 38, SIDE = 480 };
_Static_assert(PT_4848_BUFFER_LINES > 0 && SIDE % (2 * PT_4848_BUFFER_LINES) == 0,
               "Each frame must contain whole DMA buffer pairs");
static i2c_master_bus_handle_t bus;
static esp_lcd_panel_handle_t panel;
static uint8_t level = 255;
static bool awake;

#ifdef PT_4848_FLIP
static void *frames[2];
static unsigned back = 1;
static atomic_uint completed;
static unsigned submitted;
static bool pending;

static bool frame_complete(esp_lcd_panel_handle_t lcd,
                           const esp_lcd_rgb_panel_event_data_t *event, void *ctx) {
    (void)lcd; (void)event; (void)ctx;
    atomic_fetch_add(&completed, 1);
    return false;
}
#endif

i2c_master_bus_handle_t board_i2c_bus(void) { return bus; }
bool board_is_v2(void) { return false; }

/* Three-wire SPI, command/data flag followed by eight bits, MSB first. */
static void send9(unsigned value) {
    gpio_set_level(CS, 0);
    for (unsigned mask = 256; mask; mask >>= 1) {
        gpio_set_level(CLK, 0);
        gpio_set_level(DATA, !!(value & mask));
        esp_rom_delay_us(1);
        gpio_set_level(CLK, 1);
        esp_rom_delay_us(1);
    }
    gpio_set_level(CS, 1);
}

static void configure_panel(void) {
    const gpio_config_t pins = { .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = (1ULL << CS) | (1ULL << CLK) | (1ULL << DATA) };
    ESP_ERROR_CHECK(gpio_config(&pins));
    gpio_set_level(CS, 1);
    gpio_set_level(CLK, 1);
    send9(1);
    vTaskDelay(pdMS_TO_TICKS(150));
    static const struct { uint8_t cmd, len, data[16]; } init[] = {
        {0xFF, 5, {0x77, 0x01, 0x00, 0x00, 0x10}},
        {0xC0, 2, {0x3B, 0x00}},
        {0xC1, 2, {0x0D, 0x02}},
        {0xC2, 2, {0x31, 0x05}},
        {0xCD, 1, {0x00}},
        {0xB0, 16, {0x00, 0x11, 0x18, 0x0E, 0x11, 0x06, 0x07, 0x08, 0x07, 0x22, 0x04, 0x12, 0x0F, 0xAA, 0x31, 0x18}},
        {0xB1, 16, {0x00, 0x11, 0x19, 0x0E, 0x12, 0x07, 0x08, 0x08, 0x08, 0x22, 0x04, 0x11, 0x11, 0xA9, 0x32, 0x18}},
        {0xFF, 5, {0x77, 0x01, 0x00, 0x00, 0x11}},
        {0xB0, 1, {0x60}},
        {0xB1, 1, {0x32}},
        {0xB2, 1, {0x07}},
        {0xB3, 1, {0x80}},
        {0xB5, 1, {0x49}},
        {0xB7, 1, {0x85}},
        {0xB8, 1, {0x21}},
        {0xC1, 1, {0x78}},
        {0xC2, 1, {0x78}},
        {0xE0, 3, {0x00, 0x1B, 0x02}},
        {0xE1, 11, {0x08, 0xA0, 0x00, 0x00, 0x07, 0xA0, 0x00, 0x00, 0x00, 0x44, 0x44}},
        {0xE2, 12, {0x11, 0x11, 0x44, 0x44, 0xED, 0xA0, 0x00, 0x00, 0xEC, 0xA0, 0x00, 0x00}},
        {0xE3, 4, {0x00, 0x00, 0x11, 0x11}},
        {0xE4, 2, {0x44, 0x44}},
        {0xE5, 16, {0x0A, 0xE9, 0xD8, 0xA0, 0x0C, 0xEB, 0xD8, 0xA0, 0x0E, 0xED, 0xD8, 0xA0, 0x10, 0xEF, 0xD8, 0xA0}},
        {0xE6, 4, {0x00, 0x00, 0x11, 0x11}},
        {0xE7, 2, {0x44, 0x44}},
        {0xE8, 16, {0x09, 0xE8, 0xD8, 0xA0, 0x0B, 0xEA, 0xD8, 0xA0, 0x0D, 0xEC, 0xD8, 0xA0, 0x0F, 0xEE, 0xD8, 0xA0}},
        {0xEB, 7, {0x02, 0x00, 0xE4, 0xE4, 0x88, 0x00, 0x40}},
        {0xEC, 2, {0x3C, 0x00}},
        {0xED, 16, {0xAB, 0x89, 0x76, 0x54, 0x02, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x20, 0x45, 0x67, 0x98, 0xBA}},
        {0xFF, 5, {0x77, 0x01, 0x00, 0x00, 0x13}},
        {0xE5, 1, {0xE4}},
        {0xFF, 5, {0x77, 0x01, 0x00, 0x00, 0x00}},
        {0x3A, 1, {0x60}},
        {0x36, 1, {0}},
    };
    for (unsigned i = 0; i < sizeof(init)/sizeof(init[0]); ++i) {
        send9(init[i].cmd);
        for (int j = 0; j < init[i].len; ++j) send9(256 | init[i].data[j]);
    }
    vTaskDelay(pdMS_TO_TICKS(10));
    send9(0x11);
    vTaskDelay(pdMS_TO_TICKS(120));
    send9(0x29);
    send9(0x20);
}

static void dim(void) {
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, awake ? level : 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

static void start_rgb(void *ready) {
    const esp_lcd_rgb_panel_config_t cfg = {
        .clk_src = LCD_CLK_SRC_DEFAULT, .data_width = 16, .bits_per_pixel = 16,
        .timings = { .pclk_hz = 10000000, .h_res = SIDE, .v_res = SIDE,
            .hsync_front_porch = 10, .hsync_pulse_width = 8, .hsync_back_porch = 50,
            .vsync_front_porch = 10, .vsync_pulse_width = 8, .vsync_back_porch = 20,
            .flags.pclk_active_neg = 0 },
        .de_gpio_num = 18, .vsync_gpio_num = 17, .hsync_gpio_num = 16,
        .pclk_gpio_num = 21, .disp_gpio_num = -1,
        /* The renderer normally stores RGB565 high byte first. Route the
         * two byte lanes accordingly, without another PSRAM copy. */
#if PT_FB_SWAP
        .data_gpio_nums = {46,9,10,11,12,13,14,0, 4,5,6,7,15,8,20,3},
#else
        .data_gpio_nums = {4,5,6,7,15, 8,20,3,46,9,10, 11,12,13,14,0},
#endif
        /* Stage scanout through two internal DMA buffers while rendering
         * and inference compete for PSRAM. */
#ifdef PT_4848_FLIP
        .num_fbs = 2,
#endif
        .bounce_buffer_size_px = SIDE * PT_4848_BUFFER_LINES,
        .flags.fb_in_psram = true, .dma_burst_size = 64
    };
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&cfg, &panel));
#ifdef PT_4848_FLIP
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(panel, 2, &frames[0], &frames[1]));
    const esp_lcd_rgb_panel_event_callbacks_t callbacks = { .on_frame_buf_complete = frame_complete };
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(panel, &callbacks, NULL));
#endif
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    xSemaphoreGive((SemaphoreHandle_t)ready);
    vTaskDelete(NULL);
}

bool display_port_init(void) {
    const i2c_master_bus_config_t i2c = { .i2c_port = 0, .sda_io_num = 19, .scl_io_num = 45,
        .clk_source = I2C_CLK_SRC_DEFAULT, .flags.enable_internal_pullup = true, .glitch_ignore_cnt = 7 };
    i2c_guard_boot_clear(19, 45);
    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c, &bus));
    const ledc_timer_config_t timer = { .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_0,
        .freq_hz = 5000, .duty_resolution = LEDC_TIMER_8_BIT, .clk_cfg = LEDC_AUTO_CLK };
    const ledc_channel_config_t light = { .gpio_num = BL, .channel = LEDC_CHANNEL_0,
        .speed_mode = LEDC_LOW_SPEED_MODE, .timer_sel = LEDC_TIMER_0 };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ESP_ERROR_CHECK(ledc_channel_config(&light));
    configure_panel();
    /* ESP-IDF allocates the LCD and GDMA interrupts on the calling core.
     * Make the buffer refill preempt inference on CPU1, so that worker
     * cannot stream flash weights concurrently with the refill. */
    SemaphoreHandle_t ready = xSemaphoreCreateBinary();
    ESP_ERROR_CHECK(ready ? ESP_OK : ESP_ERR_NO_MEM);
    BaseType_t ok = xTaskCreatePinnedToCore(start_rgb, "rgb-init", 4096,
                                           ready, 6, NULL, 1);
    ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    xSemaphoreTake(ready, portMAX_DELAY);
    vSemaphoreDelete(ready);
    display_port_wake();
    return true;
}

void display_port_flush(const uint16_t *fb) {
    if (!awake) return;
#ifdef PT_4848_FLIP
    /* IDF 5.4 latches the next source before calling frame_complete.
     * One callback may already be in flight on CPU1 at submission.
     * Keep the old source untouched through a second boundary. */
    TickType_t start = xTaskGetTickCount();
    while (pending && atomic_load(&completed) - submitted < 2u) {
        if (xTaskGetTickCount() - start >= pdMS_TO_TICKS(120)) return;
        vTaskDelay(1);
    }
#ifdef PT_4848_COPY_PAUSE
    atomic_store(&pt_rgb_copy_active, true);
#endif
    memcpy(frames[back], fb, SIDE * SIDE * sizeof(*fb));
#ifdef PT_4848_COPY_PAUSE
    atomic_store(&pt_rgb_copy_active, false);
#endif
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, 0, SIDE, SIDE, frames[back]));
    submitted = atomic_load(&completed);
    pending = true;
    back ^= 1;
#else
    esp_lcd_panel_draw_bitmap(panel, 0, 0, SIDE, SIDE, fb);
#endif
}
void display_port_sleep(void) { awake = false; dim(); }
void display_port_wake(void) { awake = true; dim(); }
void display_port_set_brightness(uint8_t v) { level = v; if (awake) dim(); }
uint8_t display_port_brightness(void) { return level; }
bool display_port_panel_up(void) { return panel != NULL; }
const char *board_port_hw(void) { return "s3rgb4848"; }
bool display_port_panel_power_check(void) { return false; }
uint32_t display_port_panel_heals(void) { return 0; }
int  display_port_boot_reg90(void) { return -1; }
bool display_port_board_back(void) { return false; }
void display_port_panel_rail_test_off(void) {}
void display_port_set_quarter(int q) {
    static int previous = -1;
    q &= 3;
    if (!panel || previous == q) return;
    esp_lcd_panel_swap_xy(panel, q & 1);
    esp_lcd_panel_mirror(panel, q == 1 || q == 2, q == 2 || q == 3);
    previous = q;
}
void display_port_set_inverted(bool inverted) { display_port_set_quarter(inverted ? 2 : 0); }
bool display_port_quarters(void) { return true; }
void display_port_side_tune(int madctl, int gx, int gy) { (void)madctl; (void)gx; (void)gy; }
void display_port_side_info(int *madctl, int *gx, int *gy, bool *on) { *madctl = 0; *gx = *gy = 0; *on = false; }
void display_port_probe(bool on) { (void)on; }
bool board_is_round(void) { return false; }
bool board_is_175(void) { return false; }
void display_port_deep_sleep_pins(bool tp_awake_high) { (void)tp_awake_high; }
void display_port_deep_standby(void) { }
void display_port_deep_sleep_bus(void) { }
bool board_has_expander(void) { return false; }
uint8_t board_es7210_addr(void) { return 0; }
bool board_is_watch(void) { return false; }
bool board_is_square(void) { return false; }
bool board_port_probed(void) { return true; }
void display_port_set_madctl(uint8_t v) { (void)v; }
uint8_t display_port_madctl(void) { return 0; }
int  board_pwr_sense_pin(void) { return -1; }
void display_port_frame_origin(int *px, int *py) { *px = 0; *py = 0; }
void display_port_set_view(int view) { (void)view; }
int  display_port_view(void) { return DISPLAY_VIEW_FIT; }
void display_port_panel_to_tank(int px, int py, float *tx, float *ty) { *tx = (float)px; *ty = (float)py; }

void display_port_flush_prof(int64_t *wait_us, int64_t *send_us) { *wait_us = *send_us = 0; }
bool display_port_flush_async(const uint16_t *fb, void (*done)(const uint16_t *, void *), void *arg) { (void)fb; (void)done; (void)arg; return false; }
void display_port_flush_wait(const uint16_t *fb) { (void)fb; }
void display_port_flush_async_prof(int64_t *task_us, int *frames, int64_t *copy_us) { *task_us = 0; *frames = 0; *copy_us = 0; }
void board_sd_select(bool on) { (void)on; }
