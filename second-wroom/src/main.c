#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_bt.h"
#include "esp_bt_device.h"
#include "esp_bt_main.h"
#include "esp_event.h"
#include "esp_gap_ble_api.h"
#include "esp_gap_bt_api.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "lwip/ip4_addr.h"
#include "nvs_flash.h"

#define UART_PORT              UART_NUM_2
#define UART_RX_GPIO           16
#define UART_TX_GPIO           17
#define UART_BAUD              115200
#define RGB_GPIO               2
#define ENABLE_RGB_LED         0

#define AP_SSID                "GPLMD-NET"
#define AP_PASS                "gplmd5793"
#define AP_CHANNEL             6
#define AP_MAX_CLIENTS         4

#define MAX_WIFI_RESULTS       24
#define MAX_BT_RESULTS         24
#define MAX_BLE_RESULTS        24
#define WIFI_SCAN_INTERVAL_MS  30000
#define BT_SCAN_INTERVAL_MS    45000

typedef enum {
    MODE_IDLE = 0,
    MODE_INQUIRY,
    MODE_SDP,
    MODE_OBEX,
    MODE_COUNT
} engine_mode_t;

typedef struct {
    char ssid[33];
    uint8_t bssid[6];
    int rssi;
    uint8_t channel;
    uint32_t seen_ms;
} wifi_seen_t;

typedef struct {
    uint8_t addr[6];
    char name[64];
    int rssi;
    uint32_t cod;
    uint32_t seen_ms;
} bt_seen_t;

typedef struct {
    uint8_t addr[6];
    char name[64];
    int rssi;
    uint32_t seen_ms;
} ble_seen_t;

static volatile bool g_scanning = false;
static volatile engine_mode_t g_mode = MODE_IDLE;

static SemaphoreHandle_t uart_lock;
static SemaphoreHandle_t rgb_lock;
static SemaphoreHandle_t data_lock;

static uint32_t key_blip_until = 0;
static uint8_t key_blip_r = 70;
static uint8_t key_blip_g = 70;
static uint8_t key_blip_b = 70;

static rmt_channel_handle_t rmt_chan;
static rmt_encoder_handle_t rmt_copy_encoder;
static httpd_handle_t http_server;

static wifi_seen_t wifi_results[MAX_WIFI_RESULTS];
static bt_seen_t bt_results[MAX_BT_RESULTS];
static ble_seen_t ble_results[MAX_BLE_RESULTS];
static int wifi_count = 0;
static int bt_count = 0;
static int ble_count = 0;
static int selected_bt = -1;

static uint32_t now_ms(void) {
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static const char *mode_name(engine_mode_t mode) {
    switch (mode) {
        case MODE_INQUIRY: return "INQUIRY";
        case MODE_SDP: return "SDP";
        case MODE_OBEX: return "OBEX";
        case MODE_IDLE:
        default: return "IDLE";
    }
}

static void safe_uart_emit(const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > 254) n = 254;
    buf[n] = 0;
    printf("%s\n", buf);
    fflush(stdout);
    xSemaphoreTake(uart_lock, portMAX_DELAY);
    uart_write_bytes(UART_PORT, buf, n);
    uart_write_bytes(UART_PORT, "\n", 1);
    xSemaphoreGive(uart_lock);
}

static void csv_log(const char *type, const char *fmt, ...) {
    char data[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(data, sizeof(data), fmt, ap);
    va_end(ap);
    safe_uart_emit("CSV:%s,%s", type, data);
}

static void addr_to_str(const uint8_t addr[6], char *out, size_t out_len) {
    snprintf(out, out_len, "%02X:%02X:%02X:%02X:%02X:%02X",
             addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
}

static bool same_addr(const uint8_t a[6], const uint8_t b[6]) {
    return memcmp(a, b, 6) == 0;
}

static void key_blip(uint8_t r, uint8_t g, uint8_t b) {
    key_blip_r = r;
    key_blip_g = g;
    key_blip_b = b;
    key_blip_until = now_ms() + 160;
}

static void rgb_set(uint8_t r, uint8_t g, uint8_t b) {
#if ENABLE_RGB_LED
    if (!rmt_chan) return;
    if (xSemaphoreTake(rgb_lock, pdMS_TO_TICKS(10)) != pdTRUE) return;

    uint8_t grb[3] = {
        (uint8_t)((uint16_t)g * 180 / 255),
        (uint8_t)((uint16_t)r * 180 / 255),
        (uint8_t)((uint16_t)b * 180 / 255)
    };
    rmt_symbol_word_t syms[24];
    for (int i = 0; i < 24; i++) {
        bool bit = grb[i / 8] & (0x80 >> (i % 8));
        syms[i] = (rmt_symbol_word_t){
            .level0 = 1,
            .duration0 = bit ? 8 : 4,
            .level1 = 0,
            .duration1 = bit ? 4 : 8
        };
    }
    rmt_transmit_config_t cfg = { .loop_count = 0 };
    rmt_transmit(rmt_chan, rmt_copy_encoder, syms, sizeof(syms), &cfg);
    rmt_tx_wait_all_done(rmt_chan, pdMS_TO_TICKS(50));
    xSemaphoreGive(rgb_lock);
#else
    (void)r;
    (void)g;
    (void)b;
#endif
}

static void emit_mode(void) {
    safe_uart_emit(">MODE %s", mode_name((engine_mode_t)g_mode));
}

static void stop_scans(void) {
    g_scanning = false;
    esp_bt_gap_cancel_discovery();
    esp_ble_gap_stop_scanning();
}

static void set_mode(engine_mode_t mode) {
    g_mode = mode;
    if (mode != MODE_INQUIRY) {
        stop_scans();
    }
    emit_mode();
}

static void start_inquiry(void) {
    g_mode = MODE_INQUIRY;
    g_scanning = true;
    emit_mode();
    safe_uart_emit(">LOG inquiry triggered");
}

static void emit_selection(void) {
    if (xSemaphoreTake(data_lock, pdMS_TO_TICKS(50)) != pdTRUE) return;
    if (selected_bt >= 0 && selected_bt < bt_count) {
        char addr[18];
        addr_to_str(bt_results[selected_bt].addr, addr, sizeof(addr));
        safe_uart_emit(">SEL %d %s %s", selected_bt, addr, bt_results[selected_bt].name);
    } else {
        safe_uart_emit(">LOG no target selected (run INQUIRY first, UP/DOWN to pick)");
    }
    xSemaphoreGive(data_lock);
}

static void move_selection(int delta) {
    if (xSemaphoreTake(data_lock, pdMS_TO_TICKS(50)) != pdTRUE) return;
    if (bt_count <= 0) {
        selected_bt = -1;
        xSemaphoreGive(data_lock);
        safe_uart_emit(">LOG no discovered Bluetooth Classic devices yet");
        return;
    }
    if (selected_bt < 0) selected_bt = 0;
    else selected_bt = (selected_bt + delta + bt_count) % bt_count;
    xSemaphoreGive(data_lock);
    emit_selection();
}

static void emit_sdp_notice(void) {
    if (xSemaphoreTake(data_lock, pdMS_TO_TICKS(50)) != pdTRUE) return;
    if (selected_bt < 0 || selected_bt >= bt_count) {
        xSemaphoreGive(data_lock);
        safe_uart_emit(">LOG no target selected (run INQUIRY first, UP/DOWN to pick)");
        return;
    }
    char addr[18];
    addr_to_str(bt_results[selected_bt].addr, addr, sizeof(addr));
    xSemaphoreGive(data_lock);

    safe_uart_emit(">SVC %s FAILED (on-device SDP not wired; use BlueZ fallback)", addr);
}

static void handle_key(const char *key) {
    if (strcmp(key, "PLAY/P") == 0) {
        key_blip(0, 180, 0);
        switch ((engine_mode_t)g_mode) {
            case MODE_IDLE:
            case MODE_INQUIRY:
                start_inquiry();
                break;
            case MODE_SDP:
                emit_sdp_notice();
                break;
            case MODE_OBEX:
                safe_uart_emit(">OBEX Phase 2 not wired on-device yet; use BlueZ fallback (obexftp/ussp-push)");
                break;
            default:
                set_mode(MODE_IDLE);
                break;
        }
    } else if (strcmp(key, "STOP") == 0) {
        key_blip(180, 0, 0);
        set_mode(MODE_IDLE);
        safe_uart_emit(">LOG scanning halted");
    } else if (strcmp(key, "MENU") == 0) {
        key_blip(70, 70, 70);
        set_mode((engine_mode_t)(((int)g_mode + 1) % MODE_COUNT));
    } else if (strcmp(key, "SETUP") == 0) {
        key_blip(70, 70, 70);
        set_mode((engine_mode_t)(((int)g_mode + MODE_COUNT - 1) % MODE_COUNT));
    } else if (strcmp(key, "UP") == 0) {
        key_blip(70, 70, 70);
        move_selection(-1);
    } else if (strcmp(key, "DOWN") == 0) {
        key_blip(70, 70, 70);
        move_selection(1);
    } else {
        key_blip(70, 70, 70);
    }
}

static void store_wifi_results(uint16_t count, wifi_ap_record_t *recs) {
    if (xSemaphoreTake(data_lock, pdMS_TO_TICKS(100)) != pdTRUE) return;
    wifi_count = count > MAX_WIFI_RESULTS ? MAX_WIFI_RESULTS : count;
    for (int i = 0; i < wifi_count; i++) {
        memset(&wifi_results[i], 0, sizeof(wifi_results[i]));
        memcpy(wifi_results[i].ssid, recs[i].ssid, 32);
        memcpy(wifi_results[i].bssid, recs[i].bssid, 6);
        wifi_results[i].rssi = recs[i].rssi;
        wifi_results[i].channel = recs[i].primary;
        wifi_results[i].seen_ms = now_ms();
    }
    xSemaphoreGive(data_lock);
}

static int find_bt_locked(const uint8_t addr[6]) {
    for (int i = 0; i < bt_count; i++) {
        if (same_addr(bt_results[i].addr, addr)) return i;
    }
    return -1;
}

static int upsert_bt_device(const uint8_t addr[6], const char *name, int rssi, uint32_t cod, bool *is_new) {
    int idx = -1;
    *is_new = false;
    if (xSemaphoreTake(data_lock, pdMS_TO_TICKS(100)) != pdTRUE) return -1;
    idx = find_bt_locked(addr);
    if (idx < 0 && bt_count < MAX_BT_RESULTS) {
        idx = bt_count++;
        *is_new = true;
        memcpy(bt_results[idx].addr, addr, 6);
    }
    if (idx >= 0) {
        strlcpy(bt_results[idx].name, name && name[0] ? name : "(unknown)", sizeof(bt_results[idx].name));
        bt_results[idx].rssi = rssi;
        bt_results[idx].cod = cod;
        bt_results[idx].seen_ms = now_ms();
        if (selected_bt < 0) selected_bt = idx;
    }
    xSemaphoreGive(data_lock);
    return idx;
}

static int find_ble_locked(const uint8_t addr[6]) {
    for (int i = 0; i < ble_count; i++) {
        if (same_addr(ble_results[i].addr, addr)) return i;
    }
    return -1;
}

static void upsert_ble_device(const uint8_t addr[6], const char *name, int rssi) {
    if (xSemaphoreTake(data_lock, pdMS_TO_TICKS(100)) != pdTRUE) return;
    int idx = find_ble_locked(addr);
    if (idx < 0 && ble_count < MAX_BLE_RESULTS) {
        idx = ble_count++;
        memcpy(ble_results[idx].addr, addr, 6);
    }
    if (idx >= 0) {
        strlcpy(ble_results[idx].name, name && name[0] ? name : "(BLE)", sizeof(ble_results[idx].name));
        ble_results[idx].rssi = rssi;
        ble_results[idx].seen_ms = now_ms();
    }
    xSemaphoreGive(data_lock);
}

static void wifi_scan_task(void *arg) {
    while (1) {
        if (g_scanning) {
            wifi_scan_config_t sc = { .show_hidden = true };
            safe_uart_emit(">LOG wifi scan started");
            esp_err_t err = esp_wifi_scan_start(&sc, true);
            if (err == ESP_OK) {
                uint16_t count = 0;
                esp_wifi_scan_get_ap_num(&count);
                safe_uart_emit(">LOG wifi scan found %u APs", count);
                if (count > 0) {
                    wifi_ap_record_t *recs = calloc(count, sizeof(wifi_ap_record_t));
                    if (recs) {
                        esp_wifi_scan_get_ap_records(&count, recs);
                        store_wifi_results(count, recs);
                        for (int i = 0; i < count; i++) {
                            safe_uart_emit(">WIFI %d %s bssid=%02X:%02X:%02X:%02X:%02X:%02X rssi=%d ch=%d",
                                           i, (char *)recs[i].ssid,
                                           recs[i].bssid[0], recs[i].bssid[1], recs[i].bssid[2],
                                           recs[i].bssid[3], recs[i].bssid[4], recs[i].bssid[5],
                                           recs[i].rssi, recs[i].primary);
                            csv_log("WIFI", "%s,%02X:%02X:%02X:%02X:%02X:%02X,%d,%d",
                                    (char *)recs[i].ssid,
                                    recs[i].bssid[0], recs[i].bssid[1], recs[i].bssid[2],
                                    recs[i].bssid[3], recs[i].bssid[4], recs[i].bssid[5],
                                    recs[i].rssi, recs[i].primary);
                        }
                        free(recs);
                    } else {
                        safe_uart_emit(">LOG wifi scan allocation failed for %u APs", count);
                    }
                }
            } else {
                safe_uart_emit(">LOG wifi scan failed: %s", esp_err_to_name(err));
            }
            vTaskDelay(pdMS_TO_TICKS(WIFI_SCAN_INTERVAL_MS));
        } else {
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }
}

static void bt_gap_cb(esp_bt_gap_cb_event_t ev, esp_bt_gap_cb_param_t *pa) {
    if (ev == ESP_BT_GAP_DISC_RES_EVT) {
        char name[64] = "(unknown)";
        int rssi = 0;
        uint32_t cod = 0;
        for (int i = 0; i < pa->disc_res.num_prop; i++) {
            if (pa->disc_res.prop[i].type == ESP_BT_GAP_DEV_PROP_BDNAME) {
                int len = pa->disc_res.prop[i].len;
                if (len > 63) len = 63;
                memcpy(name, pa->disc_res.prop[i].val, len);
                name[len] = 0;
            } else if (pa->disc_res.prop[i].type == ESP_BT_GAP_DEV_PROP_RSSI) {
                rssi = *(int8_t *)pa->disc_res.prop[i].val;
            } else if (pa->disc_res.prop[i].type == ESP_BT_GAP_DEV_PROP_COD) {
                cod = *(uint32_t *)pa->disc_res.prop[i].val;
            }
        }

        bool is_new = false;
        int idx = upsert_bt_device(pa->disc_res.bda, name, rssi, cod, &is_new);
        char addr[18];
        addr_to_str(pa->disc_res.bda, addr, sizeof(addr));
        csv_log("BT_CLASSIC", "%s,%s,%d,0x%06" PRIx32, addr, name, rssi, cod);
        if (idx >= 0) {
            safe_uart_emit(">DEV %d %s rssi=%d cod=0x%06" PRIx32 " %s%s",
                           idx, addr, rssi, cod, name, is_new ? " *NEW*" : "");
        }
    } else if (ev == ESP_BT_GAP_DISC_STATE_CHANGED_EVT &&
               pa->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) {
        safe_uart_emit(">LOG inquiry window done (%d devices known)", bt_count);
    }
}

static void ble_gap_cb(esp_gap_ble_cb_event_t ev, esp_ble_gap_cb_param_t *pa) {
    if (ev == ESP_GAP_BLE_SCAN_RESULT_EVT &&
        pa->scan_rst.search_evt == ESP_GAP_SEARCH_INQ_RES_EVT) {
        uint8_t name_len = 0;
        uint8_t *raw_name = esp_ble_resolve_adv_data_by_type(
            pa->scan_rst.ble_adv,
            pa->scan_rst.adv_data_len + pa->scan_rst.scan_rsp_len,
            ESP_BLE_AD_TYPE_NAME_CMPL,
            &name_len);
        char name[64] = "(BLE)";
        if (raw_name && name_len > 0) {
            if (name_len > 63) name_len = 63;
            memcpy(name, raw_name, name_len);
            name[name_len] = 0;
        }

        upsert_ble_device(pa->scan_rst.bda, name, pa->scan_rst.rssi);
        safe_uart_emit(">BLE %02X:%02X:%02X:%02X:%02X:%02X rssi=%d %s",
                       pa->scan_rst.bda[0], pa->scan_rst.bda[1], pa->scan_rst.bda[2],
                       pa->scan_rst.bda[3], pa->scan_rst.bda[4], pa->scan_rst.bda[5],
                       pa->scan_rst.rssi, name);
        csv_log("BLE", "%02X:%02X:%02X:%02X:%02X:%02X,%s,%d",
                pa->scan_rst.bda[0], pa->scan_rst.bda[1], pa->scan_rst.bda[2],
                pa->scan_rst.bda[3], pa->scan_rst.bda[4], pa->scan_rst.bda[5],
                name, pa->scan_rst.rssi);
    }
}

static void bt_task(void *arg) {
    while (1) {
        if (g_scanning) {
            safe_uart_emit(">LOG bluetooth scan started");
            esp_err_t classic_err = esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 8, 0);
            if (classic_err != ESP_OK) {
                safe_uart_emit(">LOG classic inquiry failed: %s", esp_err_to_name(classic_err));
            }
            esp_err_t ble_err = esp_ble_gap_start_scanning(10);
            if (ble_err != ESP_OK) {
                safe_uart_emit(">LOG BLE scan failed: %s", esp_err_to_name(ble_err));
            }
            vTaskDelay(pdMS_TO_TICKS(BT_SCAN_INTERVAL_MS));
        } else {
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }
}

static void main_task(void *arg) {
    uint8_t c;
    char line[64];
    int idx = 0;
    while (1) {
        if (uart_read_bytes(UART_PORT, &c, 1, pdMS_TO_TICKS(20)) > 0) {
            if (c == '\r') {
                continue;
            } else if (c == '\n') {
                line[idx] = 0;
                if (idx > 2 && line[1] == ':' && line[0] == 'P') {
                    handle_key(line + 2);
                }
                idx = 0;
            } else if (idx < 63) {
                line[idx++] = c;
            } else {
                idx = 0;
            }
        }

        uint32_t now = now_ms();
        uint8_t r = 0, g = 0, b = 0;
        if (key_blip_until && (int32_t)(now - key_blip_until) < 0) {
            r = key_blip_r;
            g = key_blip_g;
            b = key_blip_b;
        } else {
            switch ((engine_mode_t)g_mode) {
                case MODE_INQUIRY:
                    b = ((now / 400) % 2) == 0 ? 255 : 30;
                    break;
                case MODE_SDP:
                    r = 90;
                    b = 130;
                    break;
                case MODE_OBEX:
                    r = ((now / 150) % 2) == 0 ? 255 : 30;
                    break;
                case MODE_IDLE:
                default:
                    g = 10;
                    break;
            }
        }
        rgb_set(r, g, b);
    }
}

static void http_send_json_string(httpd_req_t *req, const char *s) {
    httpd_resp_sendstr_chunk(req, "\"");
    for (const char *p = s; *p; p++) {
        char out[7];
        switch (*p) {
            case '\\':
            case '"':
                out[0] = '\\';
                out[1] = *p;
                out[2] = 0;
                httpd_resp_sendstr_chunk(req, out);
                break;
            case '\n':
                httpd_resp_sendstr_chunk(req, "\\n");
                break;
            case '\r':
                break;
            default:
                if ((unsigned char)*p < 0x20) {
                    snprintf(out, sizeof(out), "\\u%04x", (unsigned char)*p);
                    httpd_resp_sendstr_chunk(req, out);
                } else {
                    out[0] = *p;
                    out[1] = 0;
                    httpd_resp_sendstr_chunk(req, out);
                }
                break;
        }
    }
    httpd_resp_sendstr_chunk(req, "\"");
}

static esp_err_t api_handler(httpd_req_t *req) {
    char buf[192];
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    if (xSemaphoreTake(data_lock, pdMS_TO_TICKS(250)) != pdTRUE) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "data busy");
        return ESP_FAIL;
    }

    snprintf(buf, sizeof(buf), "{\"mode\":\"%s\",\"scanning\":%s,\"selected\":%d,\"wifi\":[",
             mode_name((engine_mode_t)g_mode), g_scanning ? "true" : "false", selected_bt);
    httpd_resp_sendstr_chunk(req, buf);
    for (int i = 0; i < wifi_count; i++) {
        char bssid[18];
        addr_to_str(wifi_results[i].bssid, bssid, sizeof(bssid));
        if (i) httpd_resp_sendstr_chunk(req, ",");
        httpd_resp_sendstr_chunk(req, "{\"ssid\":");
        http_send_json_string(req, wifi_results[i].ssid);
        snprintf(buf, sizeof(buf), ",\"bssid\":\"%s\",\"rssi\":%d,\"channel\":%u}",
                 bssid, wifi_results[i].rssi, wifi_results[i].channel);
        httpd_resp_sendstr_chunk(req, buf);
    }

    httpd_resp_sendstr_chunk(req, "],\"bt\":[");
    for (int i = 0; i < bt_count; i++) {
        char addr[18];
        addr_to_str(bt_results[i].addr, addr, sizeof(addr));
        if (i) httpd_resp_sendstr_chunk(req, ",");
        snprintf(buf, sizeof(buf), "{\"idx\":%d,\"addr\":\"%s\",\"name\":", i, addr);
        httpd_resp_sendstr_chunk(req, buf);
        http_send_json_string(req, bt_results[i].name);
        snprintf(buf, sizeof(buf), ",\"rssi\":%d,\"cod\":\"0x%06" PRIx32 "\",\"selected\":%s}",
                 bt_results[i].rssi, bt_results[i].cod, i == selected_bt ? "true" : "false");
        httpd_resp_sendstr_chunk(req, buf);
    }

    httpd_resp_sendstr_chunk(req, "],\"ble\":[");
    for (int i = 0; i < ble_count; i++) {
        char addr[18];
        addr_to_str(ble_results[i].addr, addr, sizeof(addr));
        if (i) httpd_resp_sendstr_chunk(req, ",");
        snprintf(buf, sizeof(buf), "{\"addr\":\"%s\",\"name\":", addr);
        httpd_resp_sendstr_chunk(req, buf);
        http_send_json_string(req, ble_results[i].name);
        snprintf(buf, sizeof(buf), ",\"rssi\":%d}", ble_results[i].rssi);
        httpd_resp_sendstr_chunk(req, buf);
    }
    httpd_resp_sendstr_chunk(req, "]}");
    xSemaphoreGive(data_lock);
    httpd_resp_sendstr_chunk(req, NULL);
    return ESP_OK;
}

static const char index_html[] =
"<!doctype html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
"<title>GPLMD-NET Scanner</title><style>"
":root{font-family:system-ui,-apple-system,Segoe UI,sans-serif;color:#15171a;background:#f4f6f8}"
"body{margin:0}.bar{background:#111820;color:#fff;padding:14px 18px;display:flex;gap:14px;align-items:center;justify-content:space-between}"
"h1{font-size:18px;margin:0;font-weight:650}.pill{border:1px solid #4b5b68;padding:4px 9px;border-radius:999px;font-size:13px}"
"main{max-width:1100px;margin:0 auto;padding:18px}.grid{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:14px}"
"section{background:#fff;border:1px solid #d9dee5;border-radius:8px;overflow:hidden}h2{font-size:15px;margin:0;padding:11px 12px;border-bottom:1px solid #e5e8ed}"
"table{width:100%;border-collapse:collapse;font-size:13px}th,td{text-align:left;padding:8px 10px;border-bottom:1px solid #eef1f4;vertical-align:top}"
"th{font-size:12px;color:#5b6672;background:#fafbfc}.sel{background:#e9f3ff}.empty{color:#66727f;padding:12px;font-size:13px}"
"@media(max-width:850px){.grid{grid-template-columns:1fr}.bar{align-items:flex-start;flex-direction:column}}"
"</style></head><body><div class=\"bar\"><h1>GPLMD-NET Scanner</h1><div><span class=\"pill\" id=\"mode\">IDLE</span> <span class=\"pill\" id=\"scan\">stopped</span></div></div>"
"<main><div class=\"grid\"><section><h2>Bluetooth Classic</h2><div id=\"bt\"></div></section><section><h2>BLE</h2><div id=\"ble\"></div></section><section><h2>WiFi</h2><div id=\"wifi\"></div></section></div></main>"
"<script>"
"function esc(s){return String(s||'').replace(/[&<>\"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','\"':'&quot;',\"'\":'&#39;'}[c]));}"
"function table(rows,cols,klass){if(!rows.length)return '<div class=\"empty\">No results yet</div>';let h='<table><thead><tr>'+cols.map(c=>'<th>'+c[0]+'</th>').join('')+'</tr></thead><tbody>';for(const r of rows){h+='<tr class=\"'+(klass&&klass(r)||'')+'\">'+cols.map(c=>'<td>'+esc(typeof c[1]==='function'?c[1](r):r[c[1]])+'</td>').join('')+'</tr>';}return h+'</tbody></table>';}"
"async function tick(){try{const d=await fetch('/api',{cache:'no-store'}).then(r=>r.json());mode.textContent=d.mode;scan.textContent=d.scanning?'scanning':'stopped';"
"bt.innerHTML=table(d.bt,[['#','idx'],['Address','addr'],['Name','name'],['RSSI','rssi'],['CoD','cod']],r=>r.selected?'sel':'');"
"ble.innerHTML=table(d.ble,[['Address','addr'],['Name','name'],['RSSI','rssi']]);"
"wifi.innerHTML=table(d.wifi,[['SSID','ssid'],['BSSID','bssid'],['RSSI','rssi'],['Ch','channel']]);}catch(e){scan.textContent='offline';}}"
"tick();setInterval(tick,2000);</script></body></html>";

static esp_err_t root_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, index_html, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static void start_http_server(void) {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    ESP_ERROR_CHECK(httpd_start(&http_server, &config));

    httpd_uri_t root = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = root_handler,
        .user_ctx = NULL
    };
    httpd_uri_t api = {
        .uri = "/api",
        .method = HTTP_GET,
        .handler = api_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(http_server, &root);
    httpd_register_uri_handler(http_server, &api);
}

static void start_wifi_ap(void) {
    esp_netif_t *ap_netif = esp_netif_create_default_wifi_ap();
    esp_netif_create_default_wifi_sta();

    esp_netif_ip_info_t ip_info;
    IP4_ADDR(&ip_info.ip, 192, 168, 42, 1);
    IP4_ADDR(&ip_info.gw, 192, 168, 42, 1);
    IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);
    esp_netif_dhcps_stop(ap_netif);
    esp_netif_set_ip_info(ap_netif, &ip_info);
    esp_netif_dhcps_start(ap_netif);

    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));

    wifi_config_t ap_config = { 0 };
    strlcpy((char *)ap_config.ap.ssid, AP_SSID, sizeof(ap_config.ap.ssid));
    strlcpy((char *)ap_config.ap.password, AP_PASS, sizeof(ap_config.ap.password));
    ap_config.ap.ssid_len = strlen(AP_SSID);
    ap_config.ap.channel = AP_CHANNEL;
    ap_config.ap.max_connection = AP_MAX_CLIENTS;
    ap_config.ap.authmode = WIFI_AUTH_WPA_WPA2_PSK;
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    ESP_ERROR_CHECK(esp_wifi_start());
}

void app_main(void) {
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    } else {
        ESP_ERROR_CHECK(nvs_err);
    }

    uart_lock = xSemaphoreCreateMutex();
    rgb_lock = xSemaphoreCreateMutex();
    data_lock = xSemaphoreCreateMutex();

#if ENABLE_RGB_LED
    rmt_tx_channel_config_t tcfg = {
        .gpio_num = RGB_GPIO,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10000000,
        .mem_block_symbols = 64,
        .trans_queue_depth = 10
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&tcfg, &rmt_chan));
    rmt_copy_encoder_config_t ecfg = {};
    ESP_ERROR_CHECK(rmt_new_copy_encoder(&ecfg, &rmt_copy_encoder));
    ESP_ERROR_CHECK(rmt_enable(rmt_chan));
#endif

    uart_config_t uc = {
        .baud_rate = UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT
    };
    ESP_ERROR_CHECK(uart_driver_install(UART_PORT, 2048, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_PORT, &uc));
    ESP_ERROR_CHECK(uart_set_pin(UART_PORT, UART_TX_GPIO, UART_RX_GPIO, -1, -1));

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    start_wifi_ap();
    start_http_server();

    esp_bt_controller_config_t bcfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bt_controller_init(&bcfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_BTDM));
    ESP_ERROR_CHECK(esp_bluedroid_init());
    ESP_ERROR_CHECK(esp_bluedroid_enable());
    ESP_ERROR_CHECK(esp_bt_gap_register_callback(bt_gap_cb));
    ESP_ERROR_CHECK(esp_ble_gap_register_callback(ble_gap_cb));

    esp_ble_scan_params_t sp = {
        .scan_type = BLE_SCAN_TYPE_ACTIVE,
        .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL,
        .scan_interval = 0x50,
        .scan_window = 0x30,
        .scan_duplicate = BLE_SCAN_DUPLICATE_DISABLE
    };
    ESP_ERROR_CHECK(esp_ble_gap_set_scan_params(&sp));

    xTaskCreatePinnedToCore(main_task, "main", 4096, NULL, 10, NULL, 1);
    xTaskCreatePinnedToCore(bt_task, "bt", 8192, NULL, 4, NULL, 0);
    xTaskCreatePinnedToCore(wifi_scan_task, "wifi", 8192, NULL, 3, NULL, 0);

    safe_uart_emit(">LOG BT classic engine ready (GPLMD-NET-SCANNER)");
    safe_uart_emit(">LOG AP ready ssid=%s url=http://192.168.42.1/", AP_SSID);
    start_inquiry();
}
