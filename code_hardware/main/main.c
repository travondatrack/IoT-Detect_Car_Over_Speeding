/*
 * ESP32-CAM Speed Trap - ULTIMATE FULL VERSION (METER FIXED)
 * - Features: Anti-Noise, Safe Flush, Full Functionality
 * - FIX: Meter mode - công thức interval-based ĐÚNG
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h" 
#include "freertos/timers.h"
#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_camera.h"
#include "esp_http_client.h"
#include "nvs_flash.h"
#include "nvs.h" 
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_rom_sys.h" 

// ================= CẤU HÌNH NGƯỜI DÙNG =================
#define WIFI_SSID       "test1"      
#define WIFI_PASS       "12345678"        
#define SERVER_URL      "http://192.168.137.1:5000/local_upload" 

#define CAPTURE_DELAY_MS        100   

// --- THÔNG SỐ VẬT LÝ ---
#define SENSOR_DISTANCE_CM     10.5f  
#define WHEEL_CIRCUMFERENCE_CM 62.8f  
#define MAGNETS_PER_WHEEL      1      
#define SPEED_LIMIT_KMH        7.0f   

// ================= SƠ ĐỒ CHÂN =================
#define SHARED_SENSOR_PIN  15  
#define TRAP_SENSOR2_PIN   14  
#define BUTTON_MODE_PIN    2   
#define BUZZER_GPIO        4   
#define I2C_SDA            13
#define I2C_SCL            12

// Pin Camera (Ai-Thinker Model)
#define CAM_PIN_PWDN    32
#define CAM_PIN_RESET   -1
#define CAM_PIN_XCLK    0
#define CAM_PIN_SIOD    26
#define CAM_PIN_SIOC    27
#define CAM_PIN_D7      35
#define CAM_PIN_D6      34
#define CAM_PIN_D5      39
#define CAM_PIN_D4      36
#define CAM_PIN_D3      21
#define CAM_PIN_D2      19
#define CAM_PIN_D1      18
#define CAM_PIN_D0      5
#define CAM_PIN_VSYNC   25
#define CAM_PIN_HREF    23
#define CAM_PIN_PCLK    22

// I2C Config
#define LCD_ADDR 0x27
#define I2C_MASTER_NUM I2C_NUM_0
#define I2C_FREQ_HZ 400000

// ================= BIẾN TOÀN CỤC =================
static const char *TAG = "SPEED_CAM";
static const char *LOGIC_TAG = "LOGIC";
static SemaphoreHandle_t lcd_mutex = NULL;
static QueueHandle_t sensor_evt_queue = NULL;
static QueueHandle_t violation_queue = NULL;
static TimerHandle_t buzzer_timer = NULL;

typedef enum { MODE_TRAP = 0, MODE_SPEEDOMETER } app_mode_t;
volatile app_mode_t current_mode = MODE_TRAP; 

typedef enum {
    TRAP_IDLE = 0,       
    TRAP_S1_PASSED,      
} trap_fsm_state_t;

volatile uint32_t pulse_count = 0;
static volatile int64_t last_meter_pulse_time = 0;
static volatile int64_t meter_pulse_interval_us = 0;

// === THÊM BIẾN EMA FILTER ===
static volatile int64_t meter_pulse_interval_filtered_us = 0;

#define SENSOR_DEBOUNCE_US 30000
static volatile int64_t last_sensor1_trigger = 0;
static volatile int64_t last_sensor2_trigger = 0;
static volatile int64_t last_capture_time = 0;
static volatile int64_t last_violation_time = 0;

typedef struct {
    int gpio_num;
    int64_t time_us;
} sensor_event_t;

typedef struct {
    float speed;
} upload_params_t;

#define MAX_VIOLATION_BUFFER 10
typedef struct {
    camera_fb_t *fb; 
    float speed;
    int64_t timestamp;
} violation_record_t;

static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0
static volatile bool capture_busy = false;

typedef struct {
    char line0[17];
    char line1[17];
    bool dirty;
} lcd_state_t;

static lcd_state_t lcd_state = {
    .line0 = "                ",
    .line1 = "                ",
    .dirty = false
};

// Forward Declaration
void lcd_clear();
void lcd_write_line_direct(int row, const char *text);
void lcd_update_if_changed(int row, const char *text);
void lcd_init_robust();
esp_err_t i2c_master_init(void);
static void upload_task(void *pv);
static void buzzer_timer_callback(TimerHandle_t xTimer);

// ================= HÀM DỌN DẸP TÀI NGUYÊN (HARD FLUSH) =================
void flush_system_resources() {
    gpio_intr_disable(SHARED_SENSOR_PIN);
    gpio_intr_disable(TRAP_SENSOR2_PIN);

    ESP_LOGW(LOGIC_TAG, "!!! HARD FLUSHING SYSTEM RESOURCES !!!");
    
    if (sensor_evt_queue) xQueueReset(sensor_evt_queue);

    violation_record_t *record = NULL;
    if (violation_queue) {
        while (xQueueReceive(violation_queue, &record, 0) == pdTRUE) {
            if (record) {
                if (record->fb) esp_camera_fb_return(record->fb);
                free(record);
            }
        }
        xQueueReset(violation_queue);
    }

    pulse_count = 0;
    meter_pulse_interval_us = 0;
    meter_pulse_interval_filtered_us = 0; // Reset EMA
    int64_t now = esp_timer_get_time();
    last_sensor1_trigger = now;
    last_sensor2_trigger = now;
    last_meter_pulse_time = now;
    last_violation_time = 0;
    
    gpio_intr_enable(SHARED_SENSOR_PIN);
    gpio_intr_enable(TRAP_SENSOR2_PIN);
    
    ESP_LOGI(LOGIC_TAG, "System Cleaned.");
}

// ================= NVS STORAGE =================
void save_mode_to_nvs(app_mode_t mode) {
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &my_handle);
    if (err == ESP_OK) {
        nvs_set_i32(my_handle, "mode", (int32_t)mode);
        nvs_commit(my_handle);
        nvs_close(my_handle);
        ESP_LOGI(TAG, "[NVS] Saved mode=%d", (int)mode);
    }
}

void load_mode_from_nvs() {
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &my_handle);
    if (err == ESP_OK) {
        int32_t mode_val = 0;
        err = nvs_get_i32(my_handle, "mode", &mode_val);
        if (err == ESP_OK) {
            current_mode = (app_mode_t)mode_val;
            ESP_LOGI(TAG, "[NVS] Loaded mode=%d", (int)current_mode);
        }
        nvs_close(my_handle);
    }
}

// ================= CAMERA INIT =================
static esp_err_t init_camera() {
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
    
    config.frame_size = FRAMESIZE_SVGA; 
    config.jpeg_quality = 10; 
    config.fb_count = 2; 
    config.grab_mode = CAMERA_GRAB_LATEST; 

    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) return err;
    
    sensor_t *s = esp_camera_sensor_get();
    if (s) {
        s->set_vflip(s, 1); 
        s->set_hmirror(s, 1);
        s->set_exposure_ctrl(s, 0);
        s->set_aec2(s, 0);
        s->set_aec_value(s, 50); 
        s->set_gain_ctrl(s, 0);
        s->set_agc_gain(s, 10); 
        s->set_brightness(s, 1);   
        s->set_contrast(s, 2);     
        s->set_saturation(s, 1);
        s->set_sharpness(s, 2);   
        ESP_LOGW(TAG, "Camera: Anti-Blur Mode Configured");
    }
    return ESP_OK; 
}

// ================= WIFI =================
static void event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(LOGIC_TAG, "IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

void wifi_init_sta(void) {
    s_wifi_event_group = xEventGroupCreate();
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL, NULL);

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    esp_wifi_start();
}

// ================= DRIVERS =================
static void buzzer_timer_callback(TimerHandle_t xTimer) {
    gpio_set_level(BUZZER_GPIO, 0);
}

static inline void buzzer_beep_async(int ms) {
    gpio_set_level(BUZZER_GPIO, 1);
    xTimerChangePeriod(buzzer_timer, pdMS_TO_TICKS(ms), 0);
    xTimerStart(buzzer_timer, 0);
}

esp_err_t i2c_master_init(void) {
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_SDA,
        .scl_io_num = I2C_SCL,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_FREQ_HZ,
    };
    i2c_param_config(I2C_MASTER_NUM, &conf);
    return i2c_driver_install(I2C_MASTER_NUM, conf.mode, 0, 0, 0);
}

void lcd_send_nibble(uint8_t nibble, uint8_t mode) {
    uint8_t data = (nibble & 0xF0) | mode | 0x08; 
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (LCD_ADDR << 1) | I2C_MASTER_WRITE, true);
    i2c_master_write_byte(cmd, data | 0x04, true);
    i2c_master_write_byte(cmd, data & ~0x04, true);
    i2c_master_stop(cmd);
    i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, 50 / portTICK_PERIOD_MS);
    i2c_cmd_link_delete(cmd);
    esp_rom_delay_us(50); 
}

void lcd_send_byte(uint8_t byte, uint8_t mode) {
    lcd_send_nibble(byte & 0xF0, mode);
    lcd_send_nibble((byte << 4) & 0xF0, mode);
}

void lcd_clear() {
    if (lcd_mutex) xSemaphoreTake(lcd_mutex, portMAX_DELAY);
    lcd_send_byte(0x01, 0);
    esp_rom_delay_us(2000); 
    if (lcd_mutex) xSemaphoreGive(lcd_mutex);
    
    memset(lcd_state.line0, ' ', 16);
    memset(lcd_state.line1, ' ', 16);
    lcd_state.dirty = false;
}

void lcd_set_cursor(int row, int col) {
    uint8_t addr = (row == 0) ? 0x80 : 0xC0;
    addr += col;
    lcd_send_byte(addr, 0);
}

void lcd_send_string(char *str) {
    while (*str) lcd_send_byte(*str++, 1);
}

void lcd_write_line_direct(int row, const char *text) {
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

void lcd_update_if_changed(int row, const char *text) {
    char *target = (row == 0) ? lcd_state.line0 : lcd_state.line1;
    char buf[17];
    memset(buf, ' ', 16);
    buf[16] = '\0';
    int len = strlen(text);
    if (len > 16) len = 16;
    memcpy(buf, text, len);
    
    if (strncmp(target, buf, 16) != 0) {
        memcpy(target, buf, 16);
        lcd_state.dirty = true;
    }
}

void lcd_init_robust() {
    vTaskDelay(50 / portTICK_PERIOD_MS);
    lcd_send_nibble(0x30, 0); esp_rom_delay_us(4500);
    lcd_send_nibble(0x30, 0); esp_rom_delay_us(150);
    lcd_send_nibble(0x30, 0); 
    lcd_send_nibble(0x20, 0); 
    lcd_send_byte(0x28, 0);
    lcd_send_byte(0x08, 0);
    lcd_send_byte(0x01, 0);
    esp_rom_delay_us(2000);
    lcd_send_byte(0x06, 0);
    lcd_send_byte(0x0C, 0);
}

// ================= HTTP UPLOAD =================
esp_err_t send_photo_speed(float speed) {
    camera_fb_t *fb = esp_camera_fb_get(); 
    if (!fb) return ESP_FAIL;
    
    esp_http_client_config_t config = { .url = SERVER_URL, .timeout_ms = 10000 };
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
        if (esp_http_client_fetch_headers(client) >= 0) {
            int status = esp_http_client_get_status_code(client);
            if (status == 200 || status == 201) err = ESP_OK;
            else err = ESP_FAIL;
        }
    }
    esp_http_client_cleanup(client);
    esp_camera_fb_return(fb); 
    last_capture_time = esp_timer_get_time();
    return err;
}

static void upload_task(void *pv) {
    upload_params_t *p = (upload_params_t *)pv;
    if (send_photo_speed(p->speed) == ESP_OK) {
        ESP_LOGI(LOGIC_TAG, "SPEED: %.2f km/h - UPLOAD: OK", p->speed); 
        buzzer_beep_async(50);
    } else {
        ESP_LOGI(LOGIC_TAG, "SPEED: %.2f km/h - UPLOAD: FAIL", p->speed); 
    }
    free(p);
    capture_busy = false;
    vTaskDelete(NULL);
}

// ================= BATCH UPLOAD =================
static void batch_upload_task(void *pv) {
    violation_record_t *record = NULL;
    
    while (1) {
        if (current_mode == MODE_TRAP) {
            int queue_count = uxQueueMessagesWaiting(violation_queue);
            
            if (queue_count > 0) {
                int64_t now = esp_timer_get_time();
                int64_t time_since_last = now - last_violation_time;
                
                if (time_since_last > 1500000 || queue_count > 8) {
                    while (xQueueReceive(violation_queue, &record, 0) == pdTRUE) {
                        if (record && record->fb) {
                            esp_http_client_config_t config = { .url = SERVER_URL, .timeout_ms = 5000 };
                            esp_http_client_handle_t client = esp_http_client_init(&config);
                            
                            char boundary[] = "ESP32Bound";
                            char content_type[64];
                            snprintf(content_type, sizeof(content_type), "multipart/form-data; boundary=%s", boundary);
                            esp_http_client_set_header(client, "Content-Type", content_type);
                            
                            char body_start[256], body_end[64];
                            int start_len = snprintf(body_start, sizeof(body_start),
                                "--%s\r\nContent-Disposition: form-data; name=\"speed\"\r\n\r\n%.2f\r\n"
                                "--%s\r\nContent-Disposition: form-data; name=\"imageFile\"; filename=\"cap.jpg\"\r\nContent-Type: image/jpeg\r\n\r\n",
                                boundary, record->speed, boundary);
                            int end_len = snprintf(body_end, sizeof(body_end), "\r\n--%s--\r\n", boundary);
                            
                            esp_http_client_set_method(client, HTTP_METHOD_POST);
                            if (esp_http_client_open(client, start_len + record->fb->len + end_len) == ESP_OK) {
                                esp_http_client_write(client, body_start, start_len);
                                esp_http_client_write(client, (const char *)record->fb->buf, record->fb->len);
                                esp_http_client_write(client, body_end, end_len);
                                esp_http_client_fetch_headers(client);
                            }
                            esp_http_client_cleanup(client);
                            esp_camera_fb_return(record->fb);
                            free(record);
                            vTaskDelay(100 / portTICK_PERIOD_MS);
                        }
                    }
                }
            }
        } else {
            while (xQueueReceive(violation_queue, &record, 0) == pdTRUE) {
                if (record->fb) esp_camera_fb_return(record->fb);
                free(record);
            }
        }
        vTaskDelay(200 / portTICK_PERIOD_MS);
    }
}

// ================= LCD FLUSH TASK =================
static void lcd_flush_task(void *pv) {
    while (1) {
        if (lcd_state.dirty) {
            if (xSemaphoreTake(lcd_mutex, 10 / portTICK_PERIOD_MS)) {
                lcd_set_cursor(0, 0);
                lcd_send_string(lcd_state.line0);
                lcd_set_cursor(1, 0);
                lcd_send_string(lcd_state.line1);
                lcd_state.dirty = false;
                xSemaphoreGive(lcd_mutex);
            }
        }
        vTaskDelay(50 / portTICK_PERIOD_MS); 
    }
}

// ================= INTERRUPT (EMA FILTER ADDED) =================
static void IRAM_ATTR sensor_isr_handler(void *arg) {
    uint32_t gpio_num = (uint32_t) arg;
    int64_t now = esp_timer_get_time();

    if (current_mode == MODE_SPEEDOMETER) {
        if (gpio_num != SHARED_SENSOR_PIN) return; 

        int64_t interval = now - last_sensor1_trigger;
        if (interval < SENSOR_DEBOUNCE_US) return;
        
        // === EMA FILTER: Alpha = 0.25 ===
        if (interval > 5000 && interval < 5000000) {
            if (meter_pulse_interval_filtered_us == 0) {
                meter_pulse_interval_filtered_us = interval;
            } else {
                meter_pulse_interval_filtered_us = 
                    (interval + meter_pulse_interval_filtered_us * 3) / 4;
            }
            meter_pulse_interval_us = interval;
            pulse_count++;
        }
        last_sensor1_trigger = now;
        last_meter_pulse_time = now;
        return;
    }
    
    if (gpio_num == SHARED_SENSOR_PIN) {
        if ((now - last_sensor1_trigger) < SENSOR_DEBOUNCE_US) return;
        last_sensor1_trigger = now;
    } 
    else if (gpio_num == TRAP_SENSOR2_PIN) {
        if ((now - last_sensor2_trigger) < SENSOR_DEBOUNCE_US) return;
        last_sensor2_trigger = now;
    }
    
    sensor_event_t evt = { .gpio_num = (int)gpio_num, .time_us = now };
    BaseType_t hpw = pdFALSE;
    if (sensor_evt_queue) xQueueSendFromISR(sensor_evt_queue, &evt, &hpw);
    if (hpw) portYIELD_FROM_ISR();
}

// ================= LOGIC TASK (METER FIX) =================
static void logic_task(void *pv) {
    sensor_event_t evt;
    trap_fsm_state_t fsm_state = TRAP_IDLE;
    int64_t t_sensor1 = 0;
    int64_t fsm_last_transition = esp_timer_get_time();
    int64_t last_calc_time = esp_timer_get_time();
    app_mode_t last_mode = MODE_SPEEDOMETER; 
    
    int hold_counter = 0;
    bool has_switched = false;
    const int HOLD_ON_THRESHOLD = 25;
    const int HOLD_OFF_THRESHOLD = 8;
    const int HOLD_COUNTER_MAX = 35;

    // === GIẢM HYSTERESIS ===
    float last_displayed_speed = -1.0f;
    float last_displayed_rpm = -1.0f;

    last_mode = current_mode; 
    lcd_clear();
    if (current_mode == MODE_TRAP) {
        lcd_write_line_direct(0, "Mode: TRAP");
        lcd_write_line_direct(1, "Ready...");
        ESP_LOGI(LOGIC_TAG, "[BOOT] Khởi động ở chế độ TRAP");
    } else {
        lcd_write_line_direct(0, "RPM: 0");
        lcd_write_line_direct(1, "V: 0.0 km/h");
        ESP_LOGI(LOGIC_TAG, "[BOOT] Khởi động ở chế độ METER");
    }
    xQueueReset(sensor_evt_queue);
    
    while (1) {
        int64_t now = esp_timer_get_time();
        int button_pressed = (gpio_get_level(BUTTON_MODE_PIN) == 1);

        // --- BUTTON POLLING (GIỮ NGUYÊN) ---
        if (button_pressed) {
            if (hold_counter < HOLD_COUNTER_MAX) hold_counter++;
            if (hold_counter >= HOLD_ON_THRESHOLD && !has_switched) {
                current_mode = (current_mode == MODE_TRAP) ? MODE_SPEEDOMETER : MODE_TRAP;
                save_mode_to_nvs(current_mode);
                buzzer_beep_async(50);
                has_switched = true;
                last_mode = -1; 
            }
        } else {
            if (hold_counter > 0) hold_counter--;
            if (hold_counter < HOLD_OFF_THRESHOLD && has_switched) {
                has_switched = false;
            }
        }

        // --- MODE CHANGE HANDLING (GIỮ NGUYÊN) ---
        if (last_mode != current_mode) {
            flush_system_resources();
            lcd_clear(); 
            if (current_mode == MODE_TRAP) {
                lcd_update_if_changed(0, "Mode: TRAP");
                lcd_update_if_changed(1, "Ready...");
                ESP_LOGI(LOGIC_TAG, "[MODE] Đã chuyển sang TRAP");
            } else {
                lcd_update_if_changed(0, "RPM: 0");
                lcd_update_if_changed(1, "V: 0.0 km/h");
                ESP_LOGI(LOGIC_TAG, "[MODE] Đã chuyển sang METER");
            }
            last_mode = current_mode;
            fsm_state = TRAP_IDLE;
            t_sensor1 = 0;
            last_calc_time = now;
            fsm_last_transition = now;
            last_displayed_speed = -1.0f;
            last_displayed_rpm = -1.0f;
            vTaskDelay(50 / portTICK_PERIOD_MS);
            continue;
        }

        // --- LOGIC MODE TRAP (GIỮ NGUYÊN) ---
        if (current_mode == MODE_TRAP) {
            #define FSM_TIMEOUT_US 2000000
            if (fsm_state != TRAP_IDLE && (now - fsm_last_transition) > FSM_TIMEOUT_US) {
                fsm_state = TRAP_IDLE;
                fsm_last_transition = now;
            }

            if (xQueueReceive(sensor_evt_queue, &evt, 0) == pdTRUE) {
                trap_fsm_state_t old_state = fsm_state;
                switch (fsm_state) {
                    case TRAP_IDLE:
                        if (evt.gpio_num == SHARED_SENSOR_PIN) {
                            t_sensor1 = evt.time_us;
                            fsm_state = TRAP_S1_PASSED;
                            ESP_LOGI(LOGIC_TAG, "[TRAP] Sensor 1 kích hoạt (t1=%lld)", t_sensor1);
                        } 
                        break;
                    case TRAP_S1_PASSED:
                        if (evt.gpio_num == TRAP_SENSOR2_PIN) {
                            int64_t delta_us = evt.time_us - t_sensor1;
                            ESP_LOGI(LOGIC_TAG, "[TRAP] Sensor 2 kích hoạt (delta_us=%lld)", delta_us);
                            if (delta_us > 1000000) { 
                                fsm_state = TRAP_IDLE; 
                                ESP_LOGW(LOGIC_TAG, "[TRAP] Bỏ qua: Quãng thời gian quá lớn (%lld us)", delta_us);
                                break; 
                            }
                            if (delta_us > 5000) {
                                float speed = ((SENSOR_DISTANCE_CM / 100.0f) / (delta_us/1e6)) * 3.6f;
                                char speed_buf[17];
                                snprintf(speed_buf, sizeof(speed_buf), "V: %.2f km/h", speed);
                                ESP_LOGI(LOGIC_TAG, "[TRAP] Tốc độ đo được: %.2f km/h", speed);
                                if (speed > SPEED_LIMIT_KMH) {
                                    camera_fb_t *fb = esp_camera_fb_get();
                                    if (fb) {
                                        violation_record_t *record = malloc(sizeof(violation_record_t));
                                        if (record) {
                                            record->fb = fb;
                                            record->speed = speed;
                                            record->timestamp = now;
                                            if (xQueueSend(violation_queue, &record, 0) != pdTRUE) {
                                                esp_camera_fb_return(fb); free(record);
                                            } else { last_violation_time = now; }
                                        } else { esp_camera_fb_return(fb); }
                                    }
                                    lcd_update_if_changed(1, "VIOLATION !!!");
                                    buzzer_beep_async(100);
                                    vTaskDelay(100 / portTICK_PERIOD_MS);
                                    lcd_update_if_changed(1, speed_buf);
                                    ESP_LOGW(LOGIC_TAG, "[TRAP] VI PHẠM! Tốc độ: %.2f km/h (Gửi ảnh)", speed);
                                } else {
                                    lcd_update_if_changed(1, speed_buf);
                                }
                                vTaskDelay(200 / portTICK_PERIOD_MS);
                                lcd_update_if_changed(1, "Ready...");
                            }
                            fsm_state = TRAP_IDLE;
                        }
                        else if (evt.gpio_num == SHARED_SENSOR_PIN) {
                            t_sensor1 = evt.time_us; 
                        }
                        break;
                }
                if (old_state != fsm_state) fsm_last_transition = now;
            }
        }
        
        // ===== METER MODE (FIX UPDATE RATE + HYSTERESIS) =====
        else if (current_mode == MODE_SPEEDOMETER) {
            // ← GIẢM TỪ 300ms XUỐNG 100ms
            if (now - last_calc_time > 100000) {
                last_calc_time = now;
                float speed = 0.0f, rpm = 0.0f;
                int64_t time_since_last_pulse = now - last_meter_pulse_time;
                // Timeout 2s (không đổi)
                if (meter_pulse_interval_filtered_us > 0 && time_since_last_pulse < 2000000) {
                    // === CÔNG THỨC ĐÚNG ===
                    speed = (WHEEL_CIRCUMFERENCE_CM * 36000.0f) / meter_pulse_interval_filtered_us;
                    rpm = 60000000.0f / meter_pulse_interval_filtered_us;
                    // Clamp (không đổi)
                    if (rpm > 600.0f) rpm = 600.0f;
                    if (rpm < 0.0f) rpm = 0.0f;
                    if (speed > 20.0f) speed = 20.0f;
                    if (speed < 0.0f) speed = 0.0f;
                } else {
                    rpm = 0.0f;
                    speed = 0.0f;
                    meter_pulse_interval_filtered_us = 0;
                }
                // === GIẢM HYSTERESIS: 4 RPM + 0.2 km/h ===
                bool need_update_rpm = false;
                bool need_update_speed = false;
                if (fabsf(rpm - last_displayed_rpm) >= 4.0f || 
                    (last_displayed_rpm > 0.0f && rpm == 0.0f) ||
                    (last_displayed_rpm == 0.0f && rpm > 0.0f)) {
                    need_update_rpm = true;
                }
                if (fabsf(speed - last_displayed_speed) >= 0.2f || 
                    (last_displayed_speed > 0.0f && speed == 0.0f) ||
                    (last_displayed_speed == 0.0f && speed > 0.0f)) {
                    need_update_speed = true;
                }
                if (need_update_rpm) {
                    char buf1[17];
                    snprintf(buf1, sizeof(buf1), "RPM: %.0f", rpm);
                    lcd_update_if_changed(0, buf1);
                    last_displayed_rpm = rpm;
                    ESP_LOGI(LOGIC_TAG, "[METER] RPM cập nhật: %.0f", rpm);
                }
                if (need_update_speed) {
                    char buf2[17];
                    if (speed >= SPEED_LIMIT_KMH) {
                        snprintf(buf2, sizeof(buf2), "V:%.1f VUOT!", speed);
                        buzzer_beep_async(100);
                        ESP_LOGW(LOGIC_TAG, "[METER] VƯỢT TỐC ĐỘ! (%.2f km/h)", speed);
                    } else {
                        snprintf(buf2, sizeof(buf2), "V: %.1f km/h", speed);
                        ESP_LOGI(LOGIC_TAG, "[METER] Tốc độ cập nhật: %.2f km/h", speed);
                    }
                    lcd_update_if_changed(1, buf2);
                    last_displayed_speed = speed;
                }
            }
        }
        vTaskDelay(10 / portTICK_PERIOD_MS); 
    }
}

// ================= APP MAIN =================
void app_main(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES) { nvs_flash_erase(); nvs_flash_init(); }

    esp_log_level_set("*", ESP_LOG_NONE);
    esp_log_level_set(LOGIC_TAG, ESP_LOG_INFO);

    load_mode_from_nvs();
    i2c_master_init();
    lcd_mutex = xSemaphoreCreateMutex();
    lcd_init_robust();
    lcd_write_line_direct(0, "System Booting...");

    wifi_init_sta();
    init_camera();

    buzzer_timer = xTimerCreate("buzz", pdMS_TO_TICKS(100), pdFALSE, NULL, buzzer_timer_callback);

    gpio_reset_pin(BUTTON_MODE_PIN);
    gpio_set_direction(BUTTON_MODE_PIN, GPIO_MODE_INPUT);
    gpio_set_pull_mode(BUTTON_MODE_PIN, GPIO_PULLUP_ONLY);

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << SHARED_SENSOR_PIN) | (1ULL << TRAP_SENSOR2_PIN),
        .mode = GPIO_MODE_INPUT, .pull_up_en = 1, .intr_type = GPIO_INTR_NEGEDGE
    };
    gpio_config(&io_conf);
    gpio_set_direction(BUZZER_GPIO, GPIO_MODE_OUTPUT);

    sensor_evt_queue = xQueueCreate(20, sizeof(sensor_event_t));
    violation_queue = xQueueCreate(MAX_VIOLATION_BUFFER, sizeof(violation_record_t*));

    gpio_install_isr_service(0);
    gpio_isr_handler_add(SHARED_SENSOR_PIN, sensor_isr_handler, (void*)SHARED_SENSOR_PIN);
    gpio_isr_handler_add(TRAP_SENSOR2_PIN, sensor_isr_handler, (void*)TRAP_SENSOR2_PIN);

    xTaskCreatePinnedToCore(lcd_flush_task, "lcd", 2048, NULL, 3, NULL, 1);
    xTaskCreatePinnedToCore(logic_task, "logic", 4096, NULL, 10, NULL, 0);
    xTaskCreate(batch_upload_task, "upload", 8192, NULL, 5, NULL);
    
    ESP_LOGI(TAG, "System Ready.");
}
