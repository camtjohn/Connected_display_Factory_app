#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif_ip_addr.h"

#include "provisioning.h"
#include "device_config.h"

static const char *TAG = "PROVISIONING";

#define SOFTAP_SSID "Connected_Display"
#define SOFTAP_PASS "setup1234"  // Required for WPA2
#define SOFTAP_CHANNEL 6
#define SOFTAP_MAX_CONNECTIONS 4

// Event group for provisioning completion
static EventGroupHandle_t provisioning_event_group = NULL;
#define PROVISIONING_COMPLETE_BIT BIT0

// HTTP Server handle
static httpd_handle_t provisioning_server = NULL;

// Flag to track if provisioning is active
static bool provisioning_active = false;

/**
 * @brief HTML form for WiFi provisioning
 */
static const char provisioning_html[] = "<!DOCTYPE html>"
"<html>"
"<head>"
"<meta charset='UTF-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>Device Setup</title>"
"<style>"
"body{font-family:Arial,sans-serif;margin:0;padding:20px;background:#f0f0f0}"
".container{max-width:400px;margin:50px auto;background:#fff;padding:30px;border-radius:8px;box-shadow:0 2px 10px rgba(0,0,0,0.1)}"
"h1{color:#333;text-align:center;margin-top:0}"
".form-group{margin-bottom:20px}"
"label{display:block;margin-bottom:5px;color:#555;font-weight:bold}"
"input[type='text'],input[type='password']{width:100%;padding:10px;border:1px solid #ddd;border-radius:4px;box-sizing:border-box;font-size:14px}"
"input[type='submit']{width:100%;padding:10px;background:#007bff;color:#fff;border:none;border-radius:4px;font-size:16px;cursor:pointer}"
"input[type='submit']:hover{background:#0056b3}"
".info{text-align:center;color:#666;font-size:12px;margin-top:20px}"
"</style>"
"</head>"
"<body>"
"<div class='container'>"
"<h1>Device Setup</h1>"
"<p style='text-align:center;color:#666'>Enter your WiFi network credentials</p>"
"<form method='POST' action='/configure'>"
"<div class='form-group'>"
"<label for='ssid'>WiFi Network Name (SSID):</label>"
"<input type='text' id='ssid' name='ssid' required placeholder='Your WiFi SSID'>"
"</div>"
"<div class='form-group'>"
"<label for='password'>WiFi Password:</label>"
"<input type='password' id='password' name='password' required placeholder='Your WiFi Password'>"
"</div>"
"<input type='submit' value='Connect'>"
"</form>"
"<div class='info'><p>Your device will restart and connect to the WiFi network.</p></div>"
"</div>"
"</body>"
"</html>";

/**
 * @brief Success page HTML
 */
static const char success_html[] = "<!DOCTYPE html>"
"<html>"
"<head>"
"<meta charset='UTF-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>Setup Complete</title>"
"<style>"
"body{font-family:Arial,sans-serif;margin:0;padding:20px;background:#f0f0f0}"
".container{max-width:400px;margin:50px auto;background:#fff;padding:30px;border-radius:8px;box-shadow:0 2px 10px rgba(0,0,0,0.1)}"
"h1{color:#28a745;text-align:center}"
".checkmark{text-align:center;font-size:48px;color:#28a745}"
".info{text-align:center;color:#666;margin-top:20px}"
"</style>"
"</head>"
"<body>"
"<div class='container'>"
"<div class='checkmark'>✓</div>"
"<h1>Setup Complete!</h1>"
"<div class='info'>"
"<p>Your device has been configured and will now restart.</p>"
"<p>It should connect to your WiFi network shortly.</p>"
"</div>"
"</div>"
"</body>"
"</html>";

/**
 * @brief Handle GET request for provisioning page
 */
static esp_err_t provisioning_get_handler(httpd_req_t *req) {
    ESP_LOGI(TAG, "Serving provisioning page");
    
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, provisioning_html, strlen(provisioning_html));
    
    return ESP_OK;
}

/**
 * @brief Handle POST request for WiFi configuration
 */
static esp_err_t provisioning_post_handler(httpd_req_t *req) {
    char buf[512];
    int total_len = req->content_len;
    int cur_len = 0;
    int received = 0;
    
    if (total_len >= sizeof(buf)) {
        ESP_LOGE(TAG, "Content length too large: %d", total_len);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Content too large");
        return ESP_FAIL;
    }
    
    received = httpd_req_recv(req, buf, total_len);
    if (received != total_len) {
        ESP_LOGE(TAG, "Failed to receive complete data: %d != %d", received, total_len);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Incomplete data");
        return ESP_FAIL;
    }
    
    buf[total_len] = '\0';
    ESP_LOGI(TAG, "Received data: %s", buf);
    
    // Parse form data (simple URL-encoded parser)
    char ssid[WIFI_SSID_MAX_LEN] = {0};
    char password[WIFI_PASS_MAX_LEN] = {0};
    
    // Find ssid parameter
    char *ssid_start = strstr(buf, "ssid=");
    if (ssid_start) {
        ssid_start += 5;  // Skip "ssid="
        char *ssid_end = strchr(ssid_start, '&');
        if (!ssid_end) ssid_end = strchr(ssid_start, '\0');
        
        int ssid_len = ssid_end - ssid_start;
        if (ssid_len > 0 && ssid_len < WIFI_SSID_MAX_LEN) {
            strncpy(ssid, ssid_start, ssid_len);
            ssid[ssid_len] = '\0';
            
            // URL decode simple case (spaces as +)
            for (int i = 0; ssid[i]; i++) {
                if (ssid[i] == '+') ssid[i] = ' ';
            }
        }
    }
    
    // Find password parameter
    char *pass_start = strstr(buf, "password=");
    if (pass_start) {
        pass_start += 9;  // Skip "password="
        char *pass_end = strchr(pass_start, '&');
        if (!pass_end) pass_end = strchr(pass_start, '\0');
        
        int pass_len = pass_end - pass_start;
        if (pass_len > 0 && pass_len < WIFI_PASS_MAX_LEN) {
            strncpy(password, pass_start, pass_len);
            password[pass_len] = '\0';
            
            // URL decode simple case (spaces as +)
            for (int i = 0; password[i]; i++) {
                if (password[i] == '+') password[i] = ' ';
            }
        }
    }
    
    // Validate credentials
    if (strlen(ssid) == 0) {
        ESP_LOGE(TAG, "SSID is empty");
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID cannot be empty");
        return ESP_FAIL;
    }
    
    if (strlen(password) == 0) {
        ESP_LOGE(TAG, "Password is empty");
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Password cannot be empty");
        return ESP_FAIL;
    }
    
    // Save credentials
    ESP_LOGI(TAG, "Saving WiFi credentials - SSID: %s", ssid);
    Device_Config__Set_WiFi_SSID(ssid);
    Device_Config__Set_WiFi_Password(password);
    
    // Send success page
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, success_html, strlen(success_html));
    
    // Signal provisioning complete
    if (provisioning_event_group) {
        xEventGroupSetBits(provisioning_event_group, PROVISIONING_COMPLETE_BIT);
    }
    
    return ESP_OK;
}

/**
 * @brief Catch-all handler for captive portal (DNS redirection)
 * Any unknown request redirects to the provisioning page
 */
static esp_err_t captive_portal_handler(httpd_req_t *req) {
    // Redirect to main provisioning page
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

/**
 * @brief Start HTTP server for provisioning
 */
static esp_err_t start_provisioning_server(void) {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.uri_match_fn = httpd_uri_match_wildcard;
    
    ESP_LOGI(TAG, "Starting provisioning HTTP server on port %d", config.server_port);
    
    if (httpd_start(&provisioning_server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server");
        return ESP_FAIL;
    }
    
    // Register URI handlers
    httpd_uri_t get_uri = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = provisioning_get_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(provisioning_server, &get_uri);
    
    httpd_uri_t post_uri = {
        .uri = "/configure",
        .method = HTTP_POST,
        .handler = provisioning_post_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(provisioning_server, &post_uri);
    
    // Catch-all for captive portal
    httpd_uri_t catchall_uri = {
        .uri = "/*",
        .method = HTTP_GET,
        .handler = captive_portal_handler,
        .user_ctx = NULL
    };
    httpd_register_uri_handler(provisioning_server, &catchall_uri);
    
    return ESP_OK;
}

/**
 * @brief Event handler for AP mode
 */
static void softap_event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
        ESP_LOGI(TAG, "Client connected to SoftAP: MAC " MACSTR, MAC2STR(event->mac));
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
        ESP_LOGI(TAG, "Client disconnected from SoftAP: MAC " MACSTR, MAC2STR(event->mac));
    }
}

/**
 * @brief Start WiFi in AP mode
 */
static esp_err_t start_softap(void) {
    ESP_LOGI(TAG, "Starting SoftAP: %s", SOFTAP_SSID);
    
    // Initialize TCP/IP stack
    ESP_ERROR_CHECK(esp_netif_init());
    
    // Create event loop if not exists
    esp_event_loop_create_default();
    
    // Create AP interface
    esp_netif_create_default_wifi_ap();
    
    // Initialize WiFi
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    
    // Register event handler
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &softap_event_handler,
                                                        NULL,
                                                        NULL));
    
    // Configure AP
    wifi_config_t wifi_config = {
        .ap = {
            .ssid = SOFTAP_SSID,
            .ssid_len = strlen(SOFTAP_SSID),
            .password = SOFTAP_PASS,
            .channel = SOFTAP_CHANNEL,
            .max_connection = SOFTAP_MAX_CONNECTIONS,
            .authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    
    ESP_LOGI(TAG, "SoftAP started. SSID: %s Password: %s", SOFTAP_SSID, SOFTAP_PASS);
    ESP_LOGI(TAG, "Connect to the network and open http://192.168.4.1 in your browser");
    
    return ESP_OK;
}

int Provisioning__Start(void) {
    if (provisioning_active) {
        ESP_LOGI(TAG, "Provisioning already active");
        return 0;
    }
    
    // Create event group for provisioning completion
    provisioning_event_group = xEventGroupCreate();
    if (!provisioning_event_group) {
        ESP_LOGE(TAG, "Failed to create event group");
        return -1;
    }
    
    // Start SoftAP
    if (start_softap() != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start SoftAP");
        return -1;
    }
    
    // Start HTTP server
    if (start_provisioning_server() != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start provisioning server");
        return -1;
    }
    
    provisioning_active = true;
    
    // Wait for provisioning to complete
    ESP_LOGI(TAG, "Waiting for provisioning...");
    EventBits_t bits = xEventGroupWaitBits(provisioning_event_group,
                                          PROVISIONING_COMPLETE_BIT,
                                          pdFALSE,
                                          pdFALSE,
                                          portMAX_DELAY);
    
    if (bits & PROVISIONING_COMPLETE_BIT) {
        ESP_LOGI(TAG, "Provisioning completed successfully");
        vTaskDelay(pdMS_TO_TICKS(2000));  // Give time for form to close
        Provisioning__Stop();
        return 0;
    }
    
    return -1;
}

void Provisioning__Stop(void) {
    if (!provisioning_active) {
        return;
    }
    
    // Stop HTTP server
    if (provisioning_server) {
        httpd_stop(provisioning_server);
        provisioning_server = NULL;
    }
    
    // Stop WiFi AP
    esp_wifi_stop();
    esp_wifi_deinit();
    
    // Clean up event group
    if (provisioning_event_group) {
        vEventGroupDelete(provisioning_event_group);
        provisioning_event_group = NULL;
    }
    
    provisioning_active = false;
    ESP_LOGI(TAG, "Provisioning stopped");
}
