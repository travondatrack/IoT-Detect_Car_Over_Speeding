/*
 * ESP32-CAM Speed Trap -> Local Bridge -> Ngrok
 * Platform: ESP-IDF
 * Status: HIGH QUALITY IMAGE (SVGA), FAST UPLOAD (No LCD), STABLE
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h" 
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
#define WIFI_SSID      "test1"      
#define WIFI_PASS      "12345678"         
// Server Local
#define SERVER_URL     "http://192.168.137.1:5000/local_upload" 

// Thông số vật lý
#define SENSOR_DISTANCE_CM    20.0f  
#define WHEEL_CIRCUMFERENCE_M 0.18f  
#define MAGNETS_PER_WHEEL     1      
#define SPEED_LIMIT_KMH       5.0f   

// ================= PIN MAP (ESP32-CAM) =================
#define SHARED_SENSOR_PIN  14 
#define TRAP_SENSOR2_PIN   15 
#define BUTTON_MODE_PIN    2  
#define BUZZER_GPIO        4
#define I2C_SDA            13
#define I2C_SCL            12

// Pin Camera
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
static SemaphoreHandle_t lcd_mutex = NULL;
static QueueHandle_t sensor_evt_queue = NULL;

typedef enum { MODE_TRAP = 0, MODE_SPEEDOMETER } app_mode_t;
volatile app_mode_t current_mode = MODE_TRAP;

volatile uint32_t pulse_count = 0;

typedef struct {
    int gpio_num;
    int64_t time_us;
} sensor_event_t;

typedef struct {
    float speed;
} upload_params_t;

static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0

// ================= NGUYÊN MẪU HÀM =================
void lcd_write_line(int row, const char *text);
void lcd_clear(void);
static inline void buzzer_beep(int ms);
static void upload_task(void *pv);
static void save_mode_to_nvs(app_mode_t mode);
static void load_mode_from_nvs(void);

// ================= HÀM LƯU TRỮ NVS =================
void save_mode_to_nvs(app_mode_t mode) {
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &my_handle);
    if (err == ESP_OK) {
        nvs_set_i32(my_handle, "mode", (int32_t)mode);
        nvs_commit(my_handle);
        nvs_close(my_handle);
        ESP_LOGI(TAG, "Mode %d saved to NVS", mode);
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
            ESP_LOGI(TAG, "Mode loaded from NVS: %d", current_mode);
        }
        nvs_close(my_handle);
    }
}

// ================= PHẦN 1: WIFI & CAMERA =================
static void event_handler(void* arg, esp_event_base_t event_base,
                          int32_t event_id, void* event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Connected! IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

void wifi_init_sta(void) {
    s_wifi_event_group = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL, &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL, &instance_got_ip));
    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
}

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
    
    // --- FIX ẢNH MỜ VÀ NÂNG CAO CHẤT LƯỢNG ---
    config.pixel_format = PIXFORMAT_JPEG;
    
    // Đổi từ VGA (640x480) lên SVGA (800x600) để ảnh nét hơn
    config.frame_size = FRAMESIZE_SVGA; 
    
    // Giảm số này để tăng chất lượng ảnh (10 là rất nét, thấp hơn có thể chậm)
    config.jpeg_quality = 10; 
    
    // Dùng 2 bộ đệm để tránh Timeout
    config.fb_count = 2; 
    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.grab_mode = CAMERA_GRAB_LATEST;
    
    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) return err;

    sensor_t *s = esp_camera_sensor_get();
    if (s != NULL) {
        s->set_vflip(s, 1);   // Lật ảnh lại cho đúng chiều
        s->set_hmirror(s, 0); 
    }
    return ESP_OK;
}

// ================= PHẦN 2: DRIVER LCD & BUZZER =================
static inline void buzzer_beep(int ms) {
    gpio_set_level(BUZZER_GPIO, 1);
    vTaskDelay(ms / portTICK_PERIOD_MS);
    gpio_set_level(BUZZER_GPIO, 0);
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

// ================= PHẦN 3: HTTP UPLOAD =================
esp_err_t send_photo_speed(float speed) {
    camera_fb_t *fb = NULL;
    
    // Clear buffer cũ
    esp_camera_fb_return(esp_camera_fb_get()); 
    
    // Lấy ảnh mới
    fb = esp_camera_fb_get();
    if (!fb) {
        ESP_LOGE(TAG, "Camera Capture Failed (Timeout or Busy)");
        return ESP_FAIL;
    }
    
    esp_http_client_config_t config = { 
        .url = SERVER_URL, 
        .timeout_ms = 10000,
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
        if (esp_http_client_fetch_headers(client) >= 0) {
            int status = esp_http_client_get_status_code(client);
            if (status == 200 || status == 201) err = ESP_OK;
            else err = ESP_FAIL;
        }
    }
    esp_http_client_cleanup(client);
    esp_camera_fb_return(fb);
    return err;
}

static void upload_task(void *pv) {
    upload_params_t *p = (upload_params_t *)pv;
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE, pdFALSE, portMAX_DELAY);
    if (bits & WIFI_CONNECTED_BIT) {
        // Gửi ảnh (Không hiện LCD để tăng tốc)
        if (send_photo_speed(p->speed) == ESP_OK) {
            buzzer_beep(50); // Chỉ Bíp 1 cái báo thành công
        } else {
            buzzer_beep(50); vTaskDelay(50/portTICK_PERIOD_MS); buzzer_beep(50); // Bíp 2 cái báo lỗi
        }
    }
    free(p); 
    vTaskDelete(NULL);
}

// ================= PHẦN 4: NGẮT & LOGIC CHÍNH =================

// Ngắt nút bấm: Bỏ qua debounce ở đây, xử lý ở Logic Task
static void IRAM_ATTR button_isr_handler(void *arg) {
    // Không làm gì cả, để polling xử lý cho ổn định
}

static void IRAM_ATTR sensor_isr_handler(void *arg) {
    uint32_t gpio_num = (uint32_t) arg;
    int64_t now = esp_timer_get_time();

    if (current_mode == MODE_SPEEDOMETER) {
        if (gpio_num == SHARED_SENSOR_PIN) pulse_count++;
    } 
    else {
        sensor_event_t evt = { .gpio_num = (int)gpio_num, .time_us = now };
        BaseType_t hpw = pdFALSE;
        if (sensor_evt_queue) xQueueSendFromISR(sensor_evt_queue, &evt, &hpw);
        if (hpw) portYIELD_FROM_ISR();
    }
}

static void logic_task(void *pv) {
    sensor_event_t evt;
    int trap_state = 0;
    int64_t t1 = 0;
    int64_t last_calc_time = esp_timer_get_time();
    app_mode_t last_mode = current_mode;
    
    static int64_t btn_press_start_time = 0;
    static bool btn_is_being_held = false;

    lcd_clear();
    if (current_mode == MODE_TRAP) lcd_write_line(0, "Mode: TRAP");
    else lcd_write_line(0, "Mode: METER");
    lcd_write_line(1, "Ready...");

    xQueueReset(sensor_evt_queue);

    for (;;) {
        // --- LOGIC XỬ LÝ NÚT BẤM (POLLING 2 GIÂY) ---
        // Nút nối đất -> Mức 0 là đang nhấn
        if (gpio_get_level(BUTTON_MODE_PIN) == 0) {
            if (btn_press_start_time == 0) {
                btn_press_start_time = esp_timer_get_time();
            } else {
                int64_t hold_time = esp_timer_get_time() - btn_press_start_time;
                if (hold_time > 2000000 && !btn_is_being_held) { // > 2 giây
                    btn_is_being_held = true; 
                    
                    if (current_mode == MODE_TRAP) current_mode = MODE_SPEEDOMETER;
                    else current_mode = MODE_TRAP;
                    
                    save_mode_to_nvs(current_mode); // Lưu lại chế độ mới
                    buzzer_beep(200); 
                }
            }
        } else {
            btn_press_start_time = 0;
            btn_is_being_held = false;
        }

        // --- CẬP NHẬT MÀN HÌNH ---
        if (last_mode != current_mode) {
            lcd_clear();
            if (current_mode == MODE_TRAP) lcd_write_line(0, "Mode: TRAP");
            else lcd_write_line(0, "Mode: METER");
            last_mode = current_mode;
            trap_state = 0;
            pulse_count = 0;
            vTaskDelay(500 / portTICK_PERIOD_MS);
            xQueueReset(sensor_evt_queue);
            continue;
        }

        // --- XỬ LÝ CẢM BIẾN ---
        // Timeout = 0 để không chặn vòng lặp polling nút bấm
        if (xQueueReceive(sensor_evt_queue, &evt, 0) == pdTRUE) {
            if (current_mode == MODE_TRAP) {
                if (evt.gpio_num == SHARED_SENSOR_PIN) { 
                    t1 = evt.time_us;
                    trap_state = 1;
                    lcd_write_line(1, "Capture >>      ");
                } 
                else if (evt.gpio_num == TRAP_SENSOR2_PIN) { 
                    if (trap_state == 1 && t1 != 0) {
                        int64_t delta_us = evt.time_us - t1;
                        if (delta_us > 0) {
                            float delta_s = delta_us / 1000000.0f;
                            float speed = (SENSOR_DISTANCE_CM / 100.0f) / delta_s * 3.6f;
                            
                            char buf[17];
                            snprintf(buf, sizeof(buf), "V: %.2f km/h", speed);
                            lcd_write_line(1, buf);

                            if (speed > SPEED_LIMIT_KMH) {
                                buzzer_beep(100);
                                upload_params_t *p = malloc(sizeof(upload_params_t));
                                if (p) {
                                    p->speed = speed;
                                    xTaskCreate(upload_task, "up", 8192, p, 5, NULL);
                                }
                            }
                            vTaskDelay(2000 / portTICK_PERIOD_MS);
                            lcd_write_line(1, "Ready...        ");
                        }
                    }
                    trap_state = 0;
                }
            }
        }

        if (current_mode == MODE_SPEEDOMETER) {
            int64_t now = esp_timer_get_time();
            if (now - last_calc_time > 1000000) { 
                uint32_t pulses = pulse_count;
                pulse_count = 0;
                last_calc_time = now;
                float rpm = (float)pulses / MAGNETS_PER_WHEEL * 60.0f;
                float speed = rpm * WHEEL_CIRCUMFERENCE_M * 0.06f; 
                char buf1[17], buf2[17];
                snprintf(buf1, sizeof(buf1), "RPM: %.0f", rpm);
                snprintf(buf2, sizeof(buf2), "V: %.1f km/h", speed);
                lcd_write_line(0, buf1);
                lcd_write_line(1, buf2);
            }
        }
        
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }
}

// ================= APP MAIN =================

void app_main(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

    load_mode_from_nvs();

    i2c_master_init();
    lcd_mutex = xSemaphoreCreateMutex();
    lcd_init_robust();
    lcd_write_line(0, "System Boot...");

    wifi_init_sta();
    if (init_camera() != ESP_OK) {
        lcd_write_line(1, "Cam Err!");
        vTaskDelay(2000 / portTICK_PERIOD_MS);
    }

    gpio_config_t io_conf = {};
    
    // Nút bấm: Input, Pull-up, KHÔNG NGẮT
    io_conf.pin_bit_mask = (1ULL << BUTTON_MODE_PIN);
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE;
    io_conf.intr_type = GPIO_INTR_DISABLE; 
    gpio_config(&io_conf);

    io_conf.pin_bit_mask = (1ULL << SHARED_SENSOR_PIN) | (1ULL << TRAP_SENSOR2_PIN);
    io_conf.intr_type = GPIO_INTR_NEGEDGE; 
    gpio_config(&io_conf);

    gpio_set_direction(BUZZER_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(BUZZER_GPIO, 0);

    sensor_evt_queue = xQueueCreate(10, sizeof(sensor_event_t));
    vTaskDelay(200 / portTICK_PERIOD_MS);
    gpio_install_isr_service(0);
    
    gpio_isr_handler_add(SHARED_SENSOR_PIN, sensor_isr_handler, (void*)SHARED_SENSOR_PIN);
    gpio_isr_handler_add(TRAP_SENSOR2_PIN, sensor_isr_handler, (void*)TRAP_SENSOR2_PIN);

    xTaskCreate(logic_task, "main_logic", 4096, NULL, 5, NULL);
    
    ESP_LOGI(TAG, "System Started");
}