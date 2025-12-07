/*
 * ESP32 Speed Cam - High Performance Version
 * Optimized for Microsecond Sensor Response & Fast LCD Updates
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_camera.h"
#include "esp_http_client.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_rom_sys.h" // Dùng cho delay micro giây chính xác

#include "connect_wifi.h"
#include "camera_pins.h"

// --- CONFIG ---
#define SERVER_URL     "http://192.168.2.3:5000/upload"
#define SENSOR_DISTANCE_CM 5.8f
#define SPEED_LIMIT_KMH    5.0f
#define TIMEOUT_US         3000000 
// LCD display time for result (ms)
#define LCD_DISPLAY_MS     800

// --- PIN MAP ---
#define SENSOR1_GPIO  14
#define SENSOR2_GPIO  15
#define BUZZER_GPIO    4   
#define BUZZER_ACTIVE_LOW 0 

#define I2C_MASTER_SDA_IO 13
#define I2C_MASTER_SCL_IO 12
#define I2C_MASTER_NUM    I2C_NUM_0

// [OPTIMIZATION 1] Tăng tốc độ I2C lên 400kHz (Fast Mode) để LCD mượt hơn
#define I2C_MASTER_FREQ_HZ 400000 

static const char *TAG = "SPEED_CAM_TURBO";
static uint8_t LCD_ADDR = 0x27;
static SemaphoreHandle_t lcd_mutex = NULL;
static QueueHandle_t sensor_evt_queue = NULL;

typedef struct {
    int gpio_num;
    int64_t time_us;
} sensor_event_t;

// forward declarations so sensor_task/ISR can call these
typedef struct {
    float speed;
} upload_params_t;

static void upload_task(void *pv);
void lcd_write_line(int row, const char *text);
void lcd_clear(void);
static inline void buzzer_on(void);
static inline void buzzer_off(void);

// Throttled LCD updater (avoid heavy prints)
static void lcd_update_display(float speed_kmh, bool over, bool force)
{
    static int64_t last = 0;
    int64_t now = esp_timer_get_time();
    if (!force && (now - last) < (int64_t)LCD_DISPLAY_MS * 1000) return;
    last = now;

    char buf[17];
    if (over) lcd_write_line(0, "!! QUA TOC DO !!");
    else      lcd_write_line(0, "  AN TOAN");
    snprintf(buf, sizeof(buf), "%.1f km/h", speed_kmh);
    lcd_write_line(1, buf);
}

// ISR: push event into queue
static void IRAM_ATTR sensor_isr_handler(void *arg)
{
    uint32_t gpio_num = (uint32_t) arg;
    sensor_event_t evt = { .gpio_num = (int)gpio_num, .time_us = esp_timer_get_time() };
    BaseType_t hpw = pdFALSE;
    if (sensor_evt_queue) xQueueSendFromISR(sensor_evt_queue, &evt, &hpw);
    if (hpw) portYIELD_FROM_ISR();
}

// Task to process sensor events (runs outside ISR, won't miss edges)
static void sensor_task(void *pv)
{
    sensor_event_t evt;
    int state = 0;
    int64_t t1 = 0;

    for (;;) {
        if (xQueueReceive(sensor_evt_queue, &evt, portMAX_DELAY) == pdTRUE) {
            if (evt.gpio_num == SENSOR1_GPIO) {
                // S1 falling -> start
                t1 = evt.time_us;
                state = 1;
                // quick visual feedback
                lcd_write_line(0, "Trigger S1       ");
            } else if (evt.gpio_num == SENSOR2_GPIO) {
                if (state == 1 && t1 != 0) {
                    int64_t delta_us = evt.time_us - t1;
                    if (delta_us > 0) {
                        float delta_s = delta_us / 1000000.0f;
                        float speed_kmh = (SENSOR_DISTANCE_CM / 100.0f) / delta_s * 3.6f;
                        if (speed_kmh < 300.0f) {
                            bool over = (speed_kmh > SPEED_LIMIT_KMH);
                            lcd_update_display(speed_kmh, over, true);
                            if (over) {
                                // short buzzer
                                buzzer_on(); vTaskDelay(80/portTICK_PERIOD_MS); buzzer_off();
                                upload_params_t *p = malloc(sizeof(upload_params_t));
                                if (p) {
                                    p->speed = speed_kmh;
                                    xTaskCreate(upload_task, "upload", 16384, p, 5, NULL);
                                }
                            }
                            // keep result visible for a short time, then reset display
                            vTaskDelay(LCD_DISPLAY_MS / portTICK_PERIOD_MS);
                            lcd_clear();
                            lcd_write_line(0, "Ready to scan");
                        }
                    }
                }
                state = 0;
                t1 = 0;
            }
        }
    }
}

static inline void buzzer_on(void) {
    gpio_set_level(BUZZER_GPIO, BUZZER_ACTIVE_LOW ? 0 : 1);
}
static inline void buzzer_off(void) {
    gpio_set_level(BUZZER_GPIO, BUZZER_ACTIVE_LOW ? 1 : 0);
}

// ================= LCD DRIVER (TURBO MODE) =================

esp_err_t i2c_master_init(void) {
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_MASTER_FREQ_HZ,
    };
    i2c_param_config(I2C_MASTER_NUM, &conf);
    return i2c_driver_install(I2C_MASTER_NUM, conf.mode, 0, 0, 0);
}

// Hàm gửi I2C tối ưu, bỏ retry rườm rà để tăng tốc độ hiển thị
void lcd_send_nibble(uint8_t nibble, uint8_t mode) {
    uint8_t data = (nibble & 0xF0) | mode | 0x08; // Backlight ON
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (LCD_ADDR << 1) | I2C_MASTER_WRITE, true);
    i2c_master_write_byte(cmd, data | 0x04, true); // EN High
    i2c_master_write_byte(cmd, data & ~0x04, true); // EN Low
    i2c_master_stop(cmd);
    i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, 10 / portTICK_PERIOD_MS);
    i2c_cmd_link_delete(cmd);
    
    // [OPTIMIZATION 2] Giảm delay vật lý từ 500us -> 50us (đủ cho xung Enable)
    esp_rom_delay_us(50); 
}

void lcd_send_byte(uint8_t byte, uint8_t mode) {
    lcd_send_nibble(byte & 0xF0, mode);
    lcd_send_nibble((byte << 4) & 0xF0, mode);
}

void lcd_clear() {
    if (lcd_mutex) xSemaphoreTake(lcd_mutex, portMAX_DELAY);
    lcd_send_byte(0x01, 0);
    // Lệnh Clear cần tối thiểu 1.52ms theo datasheet, giảm xuống 2ms là an toàn
    esp_rom_delay_us(2000); 
    if (lcd_mutex) xSemaphoreGive(lcd_mutex);
}

void lcd_set_cursor(int row, int col) {
    uint8_t addr = (row == 0) ? 0x80 : 0xC0;
    addr += col;
    lcd_send_byte(addr, 0);
}

void lcd_send_string(char *str) {
    while (*str) lcd_send_byte(*str++, 1);
}

void lcd_write_line(int row, const char *text) {
    char buf[17];
    memset(buf, ' ', 16); 
    buf[16] = '\0';
    int len = strlen(text);
    if (len > 16) len = 16;
    memcpy(buf, text, len);
    
    if (lcd_mutex) xSemaphoreTake(lcd_mutex, portMAX_DELAY);
    lcd_set_cursor(row, 0);
    lcd_send_string(buf);
    if (lcd_mutex) xSemaphoreGive(lcd_mutex);
}

void lcd_init_robust() {
    vTaskDelay(50 / portTICK_PERIOD_MS); // Wait for boot
    lcd_send_nibble(0x30, 0); esp_rom_delay_us(4500);
    lcd_send_nibble(0x30, 0); esp_rom_delay_us(150);
    lcd_send_nibble(0x30, 0); 
    lcd_send_nibble(0x20, 0); 

    lcd_send_byte(0x28, 0); // 4-bit, 2 lines
    lcd_send_byte(0x08, 0); // Off
    lcd_send_byte(0x01, 0); // Clear
    esp_rom_delay_us(2000);
    lcd_send_byte(0x06, 0); // Entry mode
    lcd_send_byte(0x0C, 0); // On, no cursor
}

// ================= CAMERA CONFIG (VGA HIGH RES) =================
static esp_err_t init_camera(void) {
    camera_config_t config;
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer = LEDC_TIMER_0;
    config.pin_d0 = CAM_PIN_D0;
    config.pin_d1 = CAM_PIN_D1;
    config.pin_d2 = CAM_PIN_D2;
    config.pin_d3 = CAM_PIN_D3;
    config.pin_d4 = CAM_PIN_D4;
    config.pin_d5 = CAM_PIN_D5;
    config.pin_d6 = CAM_PIN_D6;
    config.pin_d7 = CAM_PIN_D7;
    config.pin_xclk = CAM_PIN_XCLK;
    config.pin_pclk = CAM_PIN_PCLK;
    config.pin_vsync = CAM_PIN_VSYNC;
    config.pin_href = CAM_PIN_HREF;
    config.pin_sccb_sda = CAM_PIN_SIOD;
    config.pin_sccb_scl = CAM_PIN_SIOC;
    config.pin_pwdn = CAM_PIN_PWDN;
    config.pin_reset = CAM_PIN_RESET;
    
    config.xclk_freq_hz = 20000000; 
    config.pixel_format = PIXFORMAT_JPEG;
    config.frame_size = FRAMESIZE_VGA; 
    config.jpeg_quality = 10; // High Quality
    config.fb_count = 1;
    config.fb_location = CAMERA_FB_IN_PSRAM; 
    config.grab_mode = CAMERA_GRAB_LATEST;

    return esp_camera_init(&config);
}

// ================= UPLOAD LOGIC =================
esp_err_t send_photo_speed(float speed, char *out_filename, size_t out_len) {
    camera_fb_t *fb = NULL;
    esp_camera_fb_return(esp_camera_fb_get()); // Clear old buffer

    for(int i=0; i<3; i++){
        fb = esp_camera_fb_get();
        if(fb) break;
        vTaskDelay(20 / portTICK_PERIOD_MS); // Fast retry
    }

    if (!fb) return ESP_FAIL;
    
    esp_http_client_config_t config = { 
        .url = SERVER_URL, 
        .timeout_ms = 15000 // Giảm timeout để fail nhanh hơn nếu mạng lag
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);

    char boundary[] = "ESP32Bound";
    char content_type[64];
    snprintf(content_type, sizeof(content_type), "multipart/form-data; boundary=%s", boundary);
    esp_http_client_set_header(client, "Content-Type", content_type);

    char body_start[256], body_end[64];
    int start_len = snprintf(body_start, sizeof(body_start),
        "--%s\r\nContent-Disposition: form-data; name=\"speed\"\r\n\r\n%.2f\r\n"
        "--%s\r\nContent-Disposition: form-data; name=\"imageFile\"; filename=\"cap.jpg\"\r\nContent-Type: image/jpeg\r\n\r\n",
        boundary, speed, boundary);
    int end_len = snprintf(body_end, sizeof(body_end), "\r\n--%s--\r\n", boundary);

    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_err_t err = esp_http_client_open(client, start_len + fb->len + end_len);
    
    if (err == ESP_OK) {
        esp_http_client_write(client, body_start, start_len);
        esp_http_client_write(client, (const char *)fb->buf, fb->len);
        esp_http_client_write(client, body_end, end_len);

        int status = -1;
        if (esp_http_client_fetch_headers(client) >= 0) {
            status = esp_http_client_get_status_code(client);
        }
        
        char resp_buf[128];
        int rlen = esp_http_client_read(client, resp_buf, sizeof(resp_buf)-1);
        if (rlen > 0) {
            resp_buf[rlen] = 0;
            strncpy(out_filename, "Server OK", out_len); 
        }
        
        err = (status == 200) ? ESP_OK : ESP_FAIL;
    }

    esp_http_client_cleanup(client);
    esp_camera_fb_return(fb);
    return err;
}

static void upload_task(void *pv) {
    upload_params_t *p = (upload_params_t *)pv;
    char saved_name[64] = {0};
    
    // Buzzer ngắn gọn báo hiệu chụp
    buzzer_on(); vTaskDelay(50/portTICK_PERIOD_MS); buzzer_off();

    esp_err_t upl = send_photo_speed(p->speed, saved_name, sizeof(saved_name));
    if (upl == ESP_OK) {
        ESP_LOGI(TAG, "Upload SUCCESS");
        lcd_write_line(0, "Uploaded OK");
        if (saved_name[0] != 0) lcd_write_line(1, saved_name);
    } else {
        ESP_LOGE(TAG, "Upload FAILED");
        lcd_write_line(0, "Upload Err");
    }
    
    free(p);
    vTaskDelete(NULL);
}

// ================= MAIN APP =================
void app_main(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase()); 
        ret = nvs_flash_init();
    }
    
    i2c_master_init();
    lcd_mutex = xSemaphoreCreateMutex();
    lcd_init_robust();
    
    lcd_set_cursor(0, 0); lcd_send_string("WiFi Connecting");
    connect_wifi(); 

    if (init_camera() != ESP_OK) {
        lcd_clear();
        lcd_write_line(0, "Cam Init Err");
        vTaskDelay(portMAX_DELAY); 
    }

    // Input Sensors
    gpio_set_direction(SENSOR1_GPIO, GPIO_MODE_INPUT);
    gpio_set_direction(SENSOR2_GPIO, GPIO_MODE_INPUT);
    gpio_set_pull_mode(SENSOR1_GPIO, GPIO_PULLUP_ONLY);
    gpio_set_pull_mode(SENSOR2_GPIO, GPIO_PULLUP_ONLY);
    
    gpio_set_direction(BUZZER_GPIO, GPIO_MODE_OUTPUT);
    buzzer_off();

    lcd_clear();
    lcd_write_line(0, "Ready to scan");
    
    // Create queue and install ISR to capture sensor edges quickly
    sensor_evt_queue = xQueueCreate(16, sizeof(sensor_event_t));
    if (sensor_evt_queue == NULL) {
        lcd_write_line(0, "Queue Err");
        vTaskDelay(portMAX_DELAY);
    }

    // Install ISR service (default flags)
    gpio_install_isr_service(0);
    gpio_set_intr_type(SENSOR1_GPIO, GPIO_INTR_NEGEDGE);
    gpio_set_intr_type(SENSOR2_GPIO, GPIO_INTR_NEGEDGE);
    gpio_isr_handler_add(SENSOR1_GPIO, sensor_isr_handler, (void*)SENSOR1_GPIO);
    gpio_isr_handler_add(SENSOR2_GPIO, sensor_isr_handler, (void*)SENSOR2_GPIO);

    // Start sensor processing task
    xTaskCreate(sensor_task, "sensor_task", 4096, NULL, 10, NULL);

    // Keep app_main alive
    vTaskDelay(portMAX_DELAY);
}