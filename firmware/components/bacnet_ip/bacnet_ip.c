/*
 * bacnet_ip.c — Wi-Fi station + BACnet/IP UDP transport (ESP32). See header.
 */
#include "bacnet_ip.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include <string.h>
#include <time.h>
#include <sys/time.h>

#include "lwip/sockets.h"

#include "bacnet_bvlc.h"
#include "bacnet_npdu.h"
#include "bacnet_apdu.h"
#include "bacnet_objects.h"

#define TAG "bacnet_ip"

#define WIFI_CONNECTED_BIT BIT0
#define BACNET_RX_BUF      1500      /* one UDP datagram (BACnet/IP MTU class) */

static EventGroupHandle_t s_wifi_events;
static bacnet_device_info_t s_dev;
static const bacnet_object_io_t *s_io;    /* object server vtable */
static bacnet_runtime_t s_rt;             /* DCC comms state + reinit request */
static int       s_sock = -1;
static uint16_t  s_port;
static uint32_t  s_bcast_addr;       /* network-order IPv4 broadcast of our subnet */

/* ---- real-time clock (DM-TS-B / DM-UTC-B) --------------------------------- */
/* days since 1970-01-01 for a proleptic-Gregorian Y-M-D (Howard Hinnant). */
static long days_from_civil(int y, int m, int d)
{
    y -= (m <= 2);
    long era = (y >= 0 ? y : y - 399) / 400;
    int  yoe = (int)(y - era * 400);
    int  doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int  doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

/* Apply a received TimeSync/UTCTimeSync to the system clock. UTC_Offset is 0
 * and DST is not observed, so local and UTC are handled identically. */
static void clock_set_cb(const bacnet_date_t *d, const bacnet_time_t *t, bool utc)
{
    if (!d || !t) return;
    if (d->month < 1 || d->month > 12 || d->day < 1 || d->day > 31 ||
        t->hour > 23 || t->minute > 59 || t->second > 59) return;   /* wildcard / invalid */
    long days  = days_from_civil((int)d->year, d->month, d->day);
    long epoch = days * 86400L + (long)t->hour * 3600 + (long)t->minute * 60 + t->second;
    struct timeval tv = { .tv_sec = (time_t)epoch,
                          .tv_usec = (suseconds_t)(t->hundredths * 10000) };
    settimeofday(&tv, NULL);
    ESP_LOGI(TAG, "clock set %04u-%02u-%02u %02u:%02u:%02u (%s)",
             d->year, d->month, d->day, t->hour, t->minute, t->second, utc ? "UTC" : "local");
}

/* Current local date/time; false until the clock has been synchronised. */
static bool clock_get_cb(bacnet_date_t *d, bacnet_time_t *t)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    if (tv.tv_sec < 100000000) return false;        /* never synced -> unspecified */
    time_t s = (time_t)tv.tv_sec;
    struct tm tmv;
    gmtime_r(&s, &tmv);
    if (d) { d->year = (uint16_t)(tmv.tm_year + 1900); d->month = (uint8_t)(tmv.tm_mon + 1);
             d->day = (uint8_t)tmv.tm_mday; d->weekday = (uint8_t)(tmv.tm_wday == 0 ? 7 : tmv.tm_wday); }
    if (t) { t->hour = (uint8_t)tmv.tm_hour; t->minute = (uint8_t)tmv.tm_min;
             t->second = (uint8_t)tmv.tm_sec; t->hundredths = (uint8_t)(tv.tv_usec / 10000); }
    return true;
}

/* ---- Wi-Fi ---------------------------------------------------------------- */

static void wifi_evt(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGW(TAG, "Wi-Fi disconnected, retrying");
        xEventGroupClearBits(s_wifi_events, WIFI_CONNECTED_BIT);
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        /* subnet broadcast = ip | ~netmask (all in network order via esp_ip4) */
        uint32_t ip   = e->ip_info.ip.addr;
        uint32_t mask = e->ip_info.netmask.addr;
        s_bcast_addr = ip | ~mask;
        ESP_LOGI(TAG, "got IP " IPSTR, IP2STR(&e->ip_info.ip));
        xEventGroupSetBits(s_wifi_events, WIFI_CONNECTED_BIT);
    }
}

static int wifi_start(const char *ssid, const char *pass)
{
    s_wifi_events = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&ic));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        wifi_evt, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        wifi_evt, NULL, NULL));

    wifi_config_t wc = {0};
    strncpy((char *)wc.sta.ssid, ssid ? ssid : "", sizeof(wc.sta.ssid) - 1);
    strncpy((char *)wc.sta.password, pass ? pass : "", sizeof(wc.sta.password) - 1);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Wi-Fi station starting, SSID=%s", ssid ? ssid : "(none)");
    xEventGroupWaitBits(s_wifi_events, WIFI_CONNECTED_BIT, pdFALSE, pdTRUE, portMAX_DELAY);
    return 0;
}

/* ---- UDP + dispatch ------------------------------------------------------- */

static void send_to(uint32_t ip_net, uint16_t port, const uint8_t *buf, size_t n)
{
    struct sockaddr_in to = {0};
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = ip_net;
    to.sin_port = htons(port);
    sendto(s_sock, buf, n, 0, (struct sockaddr *)&to, sizeof(to));
}

/* Build an I-Am NPDU and broadcast it (Original-Broadcast). */
static void broadcast_iam(void)
{
    uint8_t apdu[32];
    int an = bacnet_apdu_encode_iam(&s_dev, apdu, sizeof apdu);
    if (an <= 0) return;
    uint8_t npdu[48];
    int nn = npdu_encode(npdu, sizeof npdu, false, NULL, apdu, (uint16_t)an);
    if (nn <= 0) return;
    uint8_t out[64];
    int on = bvlc_encode_npdu(out, sizeof out, BVLC_ORIGINAL_BROADCAST, npdu, (uint16_t)nn);
    if (on <= 0) return;
    send_to(s_bcast_addr, s_port, out, (size_t)on);
}

static void handle_npdu(const uint8_t *npdu, uint16_t npdu_len,
                        uint32_t from_ip, uint16_t from_port)
{
    npdu_decoded_t nd;
    if (npdu_decode(npdu, npdu_len, &nd) != 0) return;
    if (nd.network_message || !nd.apdu) return;      /* not an APDU for us */

    /* Static buffers (single rx task, not reentrant): an RPM-ALL response can
     * approach the 1476-octet APDU limit. */
    static uint8_t apdu[1476];
    int an = bacnet_apdu_process(nd.apdu, nd.apdu_len, &s_dev, s_io, &s_rt, apdu, sizeof apdu);
    if (an <= 0) return;

    /* An unconfirmed response is an I-Am -> broadcast so peers/BBMDs learn us;
     * a confirmed ACK/Error -> unicast back to the requester. */
    bool broadcast = ((apdu[0] >> 4) == BACNET_PDU_UNCONFIRMED_REQUEST);

    static uint8_t npv[1500];
    int nn = npdu_encode(npv, sizeof npv, false, NULL, apdu, (uint16_t)an);
    if (nn <= 0) return;
    static uint8_t out[1520];
    int on = bvlc_encode_npdu(out, sizeof out,
                 broadcast ? BVLC_ORIGINAL_BROADCAST : BVLC_ORIGINAL_UNICAST,
                 npv, (uint16_t)nn);
    if (on <= 0) return;
    if (broadcast) send_to(s_bcast_addr, s_port, out, (size_t)on);
    else           send_to(from_ip, from_port, out, (size_t)on);
}

/* DeviceCommunicationControl timed re-enable: called ~once per second. */
static void tick_dcc(void)
{
    if (s_rt.comms_state != BACNET_COMMS_ENABLED && s_rt.comms_timer_s > 0) {
        if (--s_rt.comms_timer_s == 0) {
            s_rt.comms_state = BACNET_COMMS_ENABLED;
            ESP_LOGI(TAG, "communication re-enabled (DCC timer expired)");
        }
    }
}

static void rx_task(void *arg)
{
    (void)arg;
    uint8_t rx[BACNET_RX_BUF];
    broadcast_iam();                                 /* announce at power-up */

    int64_t last_sec = esp_timer_get_time();

    for (;;) {
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int n = recvfrom(s_sock, rx, sizeof(rx), 0, (struct sockaddr *)&from, &fl);

        if (n >= BVLC_HEADER_LEN) {
            bvlc_decoded_t bv;
            if (bvlc_decode(rx, (size_t)n, &bv) == 0) {
                switch (bv.function) {
                case BVLC_ORIGINAL_UNICAST:
                case BVLC_ORIGINAL_BROADCAST:
                case BVLC_FORWARDED_NPDU:
                    if (bv.npdu) handle_npdu(bv.npdu, bv.npdu_len,
                                             from.sin_addr.s_addr, ntohs(from.sin_port));
                    break;
                default:
                    /* BBMD/FD management: not a BBMD — ignore. */
                    break;
                }
                if (s_rt.reinit_request) {           /* ReinitializeDevice cold/warm */
                    ESP_LOGW(TAG, "ReinitializeDevice -> restart");
                    vTaskDelay(pdMS_TO_TICKS(50));   /* let the SimpleACK flush */
                    esp_restart();
                }
            }
        }
        /* recvfrom returns <0 on the 1 s timeout (SO_RCVTIMEO); tick the DCC
         * timer about once per second regardless of traffic. */
        int64_t now = esp_timer_get_time();
        if (now - last_sec >= 1000000) { last_sec = now; tick_dcc(); }
    }
}

int bacnet_ip_start(const bacnet_ip_config_t *cfg)
{
    if (!cfg) return -1;
    /* NVS is initialised by bacnet_config_load() in app_main, before this. */

    s_dev.device_instance = cfg->device_instance;
    s_dev.device_name     = cfg->device_name;
    s_dev.vendor_id       = cfg->vendor_id;
    s_dev.max_apdu        = 1476;
    s_dev.segmentation    = BACNET_SEGMENTATION_NONE;
    s_dev.clock_set       = clock_set_cb;      /* DM-TS-B / DM-UTC-B */
    s_dev.clock_get       = clock_get_cb;
    s_port                = cfg->udp_port ? cfg->udp_port : 47808;

    bacnet_objects_init();              /* 36-object store (simulated backing) */
    s_io = bacnet_objects_io();

    wifi_start(cfg->wifi_ssid, cfg->wifi_password);

    s_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s_sock < 0) { ESP_LOGE(TAG, "socket() failed"); return -1; }
    int yes = 1;
    setsockopt(s_sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
    setsockopt(s_sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    struct timeval rcv_to = { .tv_sec = 1, .tv_usec = 0 };   /* for the DCC tick */
    setsockopt(s_sock, SOL_SOCKET, SO_RCVTIMEO, &rcv_to, sizeof(rcv_to));

    struct sockaddr_in bind_addr = {0};
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind_addr.sin_port = htons(s_port);
    if (bind(s_sock, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) < 0) {
        ESP_LOGE(TAG, "bind(:%u) failed", s_port);
        close(s_sock);
        s_sock = -1;
        return -1;
    }

    ESP_LOGI(TAG, "BACnet/IP up: device=%lu port=%u vendor=%u",
             (unsigned long)s_dev.device_instance, s_port, s_dev.vendor_id);

    if (xTaskCreate(rx_task, "bacnet_ip", 4096, NULL, 6, NULL) != pdPASS) {
        close(s_sock);
        s_sock = -1;
        return -1;
    }
    return 0;
}
