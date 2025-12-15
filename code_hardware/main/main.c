/*
 * ESP32-CAM Speed Trap - EXTREME ANTI-BLUR
 * - Shutter Speed: VERY FAST (AEC = 50) -> Freeze Motion
 * - ISO/Gain: MAX (AGC = 30) -> Brightness compensation
 * - Capture Delay: 100ms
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
#define SERVER_URL     "http://192.168.137.1:5000/local_upload" 

// --- [QUAN TRỌNG] ĐỘ TRỄ CHỤP ẢNH ---
// Nếu ảnh chụp sớm quá (xe chưa tới): TĂNG lên (120, 150)
// Nếu ảnh chụp muộn quá (xe qua rồi): GIẢM xuống (50, 80)
#define CAPTURE_DELAY_MS       100   

// --- THÔNG SỐ VẬT LÝ ---
#define SENSOR_DISTANCE_CM     10.5f  
#define WHEEL_CIRCUMFERENCE_CM 20.0f  
#define MAGNETS_PER_WHEEL      1      
#define SPEED_LIMIT_KMH        7.0f  

// ================= SƠ ĐỒ CHÂN =================
#define SHARED_SENSOR_PIN  15 
#define TRAP_SENSOR2_PIN   14 
#define BUTTON_MODE_PIN    2   // GPIO2 - Có LED flash, nhưng dùng được làm input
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
static SemaphoreHandle_t lcd_mutex = NULL;
static QueueHandle_t sensor_evt_queue = NULL;

typedef enum { MODE_TRAP = 0, MODE_SPEEDOMETER } app_mode_t;
volatile app_mode_t current_mode = MODE_TRAP; 

volatile uint32_t pulse_count = 0;

// Debounce 20ms
#define SENSOR_DEBOUNCE_US 20000   
static volatile int64_t last_sensor1_trigger = 0;
static volatile int64_t last_sensor2_trigger = 0;
static volatile int64_t last_capture_time = 0;

typedef struct {
    int gpio_num;
    int64_t time_us;
} sensor_event_t;

typedef struct {
    float speed;
} upload_params_t;

static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0
static volatile bool capture_busy = false;

// Forward declaration
void lcd_clear();
void lcd_write_line(int row, const char *text);
void lcd_init_robust();
static inline void buzzer_beep(int ms);
esp_err_t i2c_master_init(void);
static void upload_task(void *pv);

// ================= NVS STORAGE =================
void save_mode_to_nvs(app_mode_t mode) {
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &my_handle);
    if (err == ESP_OK) {
        nvs_set_i32(my_handle, "mode", (int32_t)mode);
        nvs_commit(my_handle);
        nvs_close(my_handle);
    }
}

void load_mode_from_nvs() {
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &my_handle);
    if (err == ESP_OK) {
        int32_t mode_val = 0;
        err = nvs_get_i32(my_handle, "mode", &mode_val);
        if (err == ESP_OK) current_mode = (app_mode_t)mode_val;
        nvs_close(my_handle);
    }
}

// ================= CAMERA (EXTREME SPORT MODE) =================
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
    
    // SVGA (800x600)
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

        // --- CẤU HÌNH "THỂ THAO" (BẮT CHUYỂN ĐỘNG CỰC NHANH) ---
        
        // 1. Tắt phơi sáng tự động
        s->set_exposure_ctrl(s, 0);
        s->set_aec2(s, 0);

        // 2. GIẢM THỜI GIAN PHƠI SÁNG XUỐNG CỰC THẤP
        // Giá trị 50: Màn trập đóng rất nhanh -> Đóng băng chuyển động
        s->set_aec_value(s, 50); 

        // 3. TĂNG ĐỘ NHẠY SÁNG (GAIN) LÊN TỐI ĐA
        // Để bù lại việc thời gian phơi sáng quá ngắn (ảnh sẽ bớt tối)
        // Lưu ý: Ảnh sẽ có hạt (nhiễu), nhưng sẽ nét, không bị nhòe.
        s->set_gain_ctrl(s, 0);
        s->set_agc_gain(s, 30); // Max Gain = 30

        // Tăng độ tương phản để dễ đọc chữ
        s->set_brightness(s, 1);  
        s->set_contrast(s, 2);    
        s->set_saturation(s, 1);
        s->set_sharpness(s, 2);   // Tăng độ nét nhân tạo

        ESP_LOGW(TAG, "Camera: EXTREME Anti-Blur Mode (AEC=50, GAIN=30)");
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

// ================= HTTP UPLOAD =================
esp_err_t send_photo_speed(float speed) {
    camera_fb_t *fb = NULL;
    ESP_LOGI(TAG, "[SNAP] Triggered! V=%.2f", speed);
    
    // Lấy ảnh từ buffer ngay lập tức (ảnh đã được xử lý Grayscale + Sharpness ở tầng driver)
    fb = esp_camera_fb_get(); 
    if (!fb) {
        ESP_LOGE(TAG, "Cam Fail");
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
    last_capture_time = esp_timer_get_time();
    return err;
}

static void upload_task(void *pv) {
    upload_params_t *p = (upload_params_t *)pv;
    if (send_photo_speed(p->speed) == ESP_OK) {
        ESP_LOGI(TAG, "UPLOAD OK"); 
        buzzer_beep(50);
    } else {
        ESP_LOGE(TAG, "UPLOAD FAIL"); 
    }
    free(p);
    capture_busy = false;
    vTaskDelete(NULL);
}

// ================= INTERRUPT =================
static void IRAM_ATTR sensor_isr_handler(void *arg) {
    uint32_t gpio_num = (uint32_t) arg;
    int64_t now = esp_timer_get_time();

    // === MODE SPEEDOMETER: Chỉ xử lý tín hiệu từ SHARED_SENSOR_PIN (mạch meter) ===
    if (current_mode == MODE_SPEEDOMETER) {
        // Bỏ qua hoàn toàn tín hiệu từ TRAP_SENSOR2_PIN khi ở mode meter
        if (gpio_num == TRAP_SENSOR2_PIN) return;
        
        // Chỉ xử lý SHARED_SENSOR_PIN cho pulse count
        if (gpio_num == SHARED_SENSOR_PIN) {
            if ((now - last_sensor1_trigger) < SENSOR_DEBOUNCE_US) return;
            last_sensor1_trigger = now;
            pulse_count++;
        }
        return;
    }
    
    // === MODE TRAP: Chỉ xử lý tín hiệu từ 2 sensor (SHARED_SENSOR_PIN và TRAP_SENSOR2_PIN) ===
    // Debounce cho sensor 1
    if (gpio_num == SHARED_SENSOR_PIN) {
        if ((now - last_sensor1_trigger) < SENSOR_DEBOUNCE_US) return;
        last_sensor1_trigger = now;
    } 
    // Debounce cho sensor 2
    else if (gpio_num == TRAP_SENSOR2_PIN) {
        if ((now - last_sensor2_trigger) < SENSOR_DEBOUNCE_US) return;
        last_sensor2_trigger = now;
    }
    
    // Kiểm tra camera đang bận hoặc thời gian giữa 2 lần chụp
    if (capture_busy) return;
    if ((now - last_capture_time) < 1000000) return;

    // Gửi event vào queue để xử lý trong logic_task
    sensor_event_t evt = { .gpio_num = (int)gpio_num, .time_us = now };
    BaseType_t hpw = pdFALSE;
    if (sensor_evt_queue) xQueueSendFromISR(sensor_evt_queue, &evt, &hpw);
    if (hpw) portYIELD_FROM_ISR();
}

// ================= LOGIC TASK =================
static void logic_task(void *pv) {
    sensor_event_t evt;
    // Các biến cho chế độ TRAP hai chiều
    int trap_state = 0;          // 0: chờ, 1: đã nhận sensor1, 2: đã nhận sensor2
    int64_t first_sensor_time = 0;
    int first_sensor_num = 0;
    int64_t last_calc_time = esp_timer_get_time();
    app_mode_t last_mode = MODE_SPEEDOMETER; 
    
    static int64_t btn_press_start_time = 0;
    static bool btn_is_being_held = false;

    lcd_clear();
    lcd_write_line(0, "Mode: TRAP (BW)");
    lcd_write_line(1, "Ready...");
    current_mode = MODE_TRAP; 
    last_mode = MODE_TRAP; 
    xQueueReset(sensor_evt_queue);

    for (;;) {
        // --- BUTTON ---
        if (gpio_get_level(BUTTON_MODE_PIN) == 0) { 
            if (btn_press_start_time == 0) {
                btn_press_start_time = esp_timer_get_time();
            } else {
                int64_t hold_time = esp_timer_get_time() - btn_press_start_time;
                if (hold_time > 3000000 && !btn_is_being_held) { 
                    btn_is_being_held = true; 
                    if (current_mode == MODE_TRAP) current_mode = MODE_SPEEDOMETER;
                    else current_mode = MODE_TRAP;
                    save_mode_to_nvs(current_mode);
                    buzzer_beep(200); 
                }
            }
        } else {
            btn_press_start_time = 0;
            btn_is_being_held = false;
        }

        // --- UPDATE DISPLAY ---
        if (last_mode != current_mode) {
            lcd_clear(); 
            if (current_mode == MODE_TRAP) {
                 lcd_write_line(0, "Mode: TRAP (BW)");
                 lcd_write_line(1, "Ready...");
            } else {
                 lcd_write_line(0, "RPM: 0");
                 lcd_write_line(1, "V: 0.0 km/h");
            }
            last_mode = current_mode;
            trap_state = 0;
            first_sensor_time = 0;
            first_sensor_num = 0;
            pulse_count = 0;
            last_calc_time = esp_timer_get_time();  // Reset thời gian tính toán
            
            // Reset debounce timestamps để tránh xung đột
            last_sensor1_trigger = 0;
            last_sensor2_trigger = 0;
            
            vTaskDelay(200 / portTICK_PERIOD_MS);
            xQueueReset(sensor_evt_queue);  // Xóa tất cả event cũ trong queue
            continue;
        }

        // --- TRAP LOGIC (Hai chiều) ---
        if (current_mode == MODE_TRAP) {
            if (xQueueReceive(sensor_evt_queue, &evt, 0) == pdTRUE) {
                // Nếu đang ở trạng thái chờ (trap_state = 0)
                if (trap_state == 0) {
                    // Lưu thông tin sensor đầu tiên
                    first_sensor_time = evt.time_us;
                    first_sensor_num = evt.gpio_num;
                    trap_state = 1;  // Chuyển sang trạng thái chờ sensor thứ hai
                }
                // Nếu đã có sensor đầu tiên (trap_state = 1)
                else if (trap_state == 1) {
                    // Chỉ xử lý nếu sensor thứ hai KHÁC sensor đầu tiên
                    if (evt.gpio_num != first_sensor_num) {
                        int64_t delta_us = evt.time_us - first_sensor_time;
                        
                        // Kiểm tra thời gian hợp lệ (giữa 5ms và 1s)
                        if (delta_us > 5000 && delta_us < 1000000) {
                            float delta_s = delta_us / 1000000.0f;
                            float speed = ((SENSOR_DISTANCE_CM / 100.0f) / delta_s) * 3.6f;
                            
                            char speed_buf[17];
                            char velocity[5];
                            
                            snprintf(direction, sizeof(velocity), "v = ");
                            
                            snprintf(speed_buf, sizeof(speed_buf), "%s:%.2f km/h", direction, speed);

                            if (speed > SPEED_LIMIT_KMH) {
                                // [DELAY] Chờ xe di chuyển vào khung hình
                                vTaskDelay(CAPTURE_DELAY_MS / portTICK_PERIOD_MS);

                                if (!capture_busy) {
                                    capture_busy = true;
                                    upload_params_t *p = malloc(sizeof(upload_params_t));
                                    if (p) {
                                        p->speed = speed;
                                        xTaskCreate(upload_task, "up", 8192, p, 20, NULL);
                                    } else {
                                        capture_busy = false;
                                    }
                                }
                                
                                lcd_write_line(1, "VIOLATION !!!"); 
                                buzzer_beep(100); 
                                lcd_write_line(1, speed_buf);
                            } else {
                                lcd_write_line(1, speed_buf); 
                            }
                            
                            vTaskDelay(200 / portTICK_PERIOD_MS); 
                            lcd_write_line(1, "Ready...        ");
                        }
                        
                        // Reset về trạng thái chờ dù có hợp lệ hay không
                        trap_state = 0;
                        first_sensor_time = 0;
                        first_sensor_num = 0;
                    } else {
                        // Nếu cùng một sensor, cập nhật lại thời gian mới
                        first_sensor_time = evt.time_us;
                    }
                }
                
                // Timeout: nếu quá 2 giây không nhận được sensor thứ hai thì reset
                int64_t now = esp_timer_get_time();
                if (trap_state == 1 && (now - first_sensor_time) > 2000000) {
                    trap_state = 0;
                    first_sensor_time = 0;
                    first_sensor_num = 0;
                }
            }
        }

        // --- METER LOGIC ---
        if (current_mode == MODE_SPEEDOMETER) {
            int64_t now = esp_timer_get_time();
            if (now - last_calc_time > 1000000) { 
                uint32_t pulses = pulse_count;
                pulse_count = 0;
                last_calc_time = now;
                
                float rpm = (float)pulses / MAGNETS_PER_WHEEL * 60.0f;
                float speed = rpm * (WHEEL_CIRCUMFERENCE_CM / 100.0f) * 0.06f; 
                
                char buf1[17], buf2[17];
                snprintf(buf1, sizeof(buf1), "RPM: %.0f", rpm);
                
                // Kiểm tra vượt tốc độ
                if (speed >= SPEED_LIMIT_KMH) {
                    snprintf(buf2, sizeof(buf2), "V:%.1f VUOT!", speed);
                    lcd_write_line(0, buf1);
                    lcd_write_line(1, buf2);
                    buzzer_beep(100); // Báo buzzer khi vượt tốc
                } else {
                    snprintf(buf2, sizeof(buf2), "V: %.1f km/h", speed);
                    lcd_write_line(0, buf1);
                    lcd_write_line(1, buf2);
                }
            }
            // Không cần xử lý queue ở mode meter vì đã xử lý trực tiếp trong ISR
        }
        
        vTaskDelay(20 / portTICK_PERIOD_MS); 
    }
}

// ================= APP MAIN =================
void app_main(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

    current_mode = MODE_TRAP; 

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
    
    // Config Button GPIO 3
    io_conf.pin_bit_mask = (1ULL << BUTTON_MODE_PIN);
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE; 
    io_conf.intr_type = GPIO_INTR_DISABLE; 
    gpio_config(&io_conf);

    // Config Sensors
    io_conf.pin_bit_mask = (1ULL << SHARED_SENSOR_PIN) | (1ULL << TRAP_SENSOR2_PIN);
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE; 
    io_conf.intr_type = GPIO_INTR_NEGEDGE;   
    gpio_config(&io_conf);

    // Config Buzzer GPIO 4
    gpio_set_direction(BUZZER_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(BUZZER_GPIO, 0); 

    sensor_evt_queue = xQueueCreate(20, sizeof(sensor_event_t));
    vTaskDelay(200 / portTICK_PERIOD_MS);
    
    gpio_install_isr_service(0);
    gpio_isr_handler_add(SHARED_SENSOR_PIN, sensor_isr_handler, (void*)SHARED_SENSOR_PIN);
    gpio_isr_handler_add(TRAP_SENSOR2_PIN, sensor_isr_handler, (void*)TRAP_SENSOR2_PIN);

    xTaskCreate(logic_task, "main_logic", 4096, NULL, 10, NULL);
    
    ESP_LOGI(TAG, "System Started - Two-Way Detection ENABLED");
}