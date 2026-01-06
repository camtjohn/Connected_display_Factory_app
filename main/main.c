#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "nvs_flash.h"
#include "nvs.h"

#include "device_config.h"
#include "wifi.h"
#include "ota.h"
#include "led_driver.h"
#include "spi.h"
#include "provisioning.h"

static const char *TAG = "FACTORY_APP";

// NVS keys for boot control
#define NVS_NAMESPACE "boot_ctrl"
#define KEY_BOOT_TO_FACTORY "boot_factory"
#define KEY_FORCE_PROVISION "force_provision"

typedef enum {
    REASON_NO_OTA_APP,       // No valid OTA app found
    REASON_WIFI_NOT_CONFIGURED,  // WiFi credentials missing
    REASON_OTA_REQUESTED,    // Main app requested OTA update
    REASON_PROVISION_REQUESTED   // User requested reconfiguration
} FactoryBootReason;

// Function prototypes
static FactoryBootReason check_boot_reason(void);
static bool wifi_is_configured(void);
static void show_status_led(FactoryBootReason reason);
static void perform_ota_update(void);
static void perform_wifi_provisioning(void);
static void boot_to_ota_app(void);
static void clear_boot_flags(void);

void app_main(void) {
    ESP_LOGI(TAG, "=== Factory App Started ===");
    
    // Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Initialize display for status indication
    Led_driver__Initialize();
    Led_driver__Setup();
    
    // Initialize device config to access NVS
    Device_Config__Init();
    
    // Determine why we're in factory app
    FactoryBootReason reason = check_boot_reason();
    ESP_LOGI(TAG, "Boot reason: %d", reason);
    
    // Show visual status
    show_status_led(reason);
    
    // Handle based on reason
    switch (reason) {
        case REASON_OTA_REQUESTED:
            ESP_LOGI(TAG, "Performing OTA update...");
            Wifi__Start();  // WiFi should already be configured
            vTaskDelay(pdMS_TO_TICKS(3000));  // Wait for connection
            perform_ota_update();
            break;
            
        case REASON_WIFI_NOT_CONFIGURED:
        case REASON_PROVISION_REQUESTED:
            ESP_LOGI(TAG, "Starting WiFi provisioning...");
            perform_wifi_provisioning();
            break;
            
        case REASON_NO_OTA_APP:
            ESP_LOGI(TAG, "No OTA app found. Need to provision and download firmware.");
            perform_wifi_provisioning();
            vTaskDelay(pdMS_TO_TICKS(2000));
            perform_ota_update();
            break;
    }
    
    // Clear boot flags before transitioning
    clear_boot_flags();
    
    // Boot to OTA app if available
    ESP_LOGI(TAG, "Booting to main application...");
    vTaskDelay(pdMS_TO_TICKS(1000));
    boot_to_ota_app();
}

static FactoryBootReason check_boot_reason(void) {
    nvs_handle_t nvs_handle;
    uint8_t boot_flag = 0;
    uint8_t provision_flag = 0;
    
    // Check NVS flags
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs_handle) == ESP_OK) {
        nvs_get_u8(nvs_handle, KEY_BOOT_TO_FACTORY, &boot_flag);
        nvs_get_u8(nvs_handle, KEY_FORCE_PROVISION, &provision_flag);
        nvs_close(nvs_handle);
    }
    
    if (provision_flag) {
        return REASON_PROVISION_REQUESTED;
    }
    
    if (boot_flag) {
        return REASON_OTA_REQUESTED;
    }
    
    // Check if WiFi is configured
    if (!wifi_is_configured()) {
        return REASON_WIFI_NOT_CONFIGURED;
    }
    
    // Check if valid OTA app exists
    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *ota_0 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
    
    if (running->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY) {
        // We're in factory, check if OTA_0 has valid app
        esp_app_desc_t app_desc;
        if (ota_0 && esp_ota_get_partition_description(ota_0, &app_desc) == ESP_OK) {
            // OTA_0 has valid app but we're in factory - unusual, maybe first boot after flash
            return REASON_NO_OTA_APP;
        }
        return REASON_NO_OTA_APP;
    }
    
    return REASON_OTA_REQUESTED;  // Default
}

static bool wifi_is_configured(void) {
    DeviceConfig *config = Device_Config__Get();
    return (config != NULL && strlen(config->wifi_ssid) > 0);
}

static void show_status_led(FactoryBootReason reason) {
    // TODO: Implement LED patterns for different states
    // For now, just a simple indication
    switch (reason) {
        case REASON_OTA_REQUESTED:
            ESP_LOGI(TAG, "LED: Downloading firmware (blue pulse)");
            break;
        case REASON_WIFI_NOT_CONFIGURED:
        case REASON_PROVISION_REQUESTED:
            ESP_LOGI(TAG, "LED: Provisioning mode (red pulse)");
            break;
        case REASON_NO_OTA_APP:
            ESP_LOGI(TAG, "LED: First boot (yellow)");
            break;
    }
}

static void perform_ota_update(void) {
    ESP_LOGI(TAG, "Starting OTA download...");
    OTA__Init();
    
    // Trigger OTA download (this should be synchronous)
    OTA__Start();
    
    // Wait for OTA to complete
    vTaskDelay(pdMS_TO_TICKS(30000));  // 30 second timeout
    
    ESP_LOGI(TAG, "OTA update completed");
}

static void perform_wifi_provisioning(void) {
    ESP_LOGI(TAG, "Starting WiFi provisioning via SoftAP...");
    
    int result = Provisioning__Start();
    
    if (result == 0) {
        ESP_LOGI(TAG, "WiFi provisioning completed successfully");
    } else {
        ESP_LOGE(TAG, "WiFi provisioning failed or timed out");
    }
}

static void clear_boot_flags(void) {
    nvs_handle_t nvs_handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle) == ESP_OK) {
        nvs_erase_key(nvs_handle, KEY_BOOT_TO_FACTORY);
        nvs_erase_key(nvs_handle, KEY_FORCE_PROVISION);
        nvs_commit(nvs_handle);
        nvs_close(nvs_handle);
        ESP_LOGI(TAG, "Cleared boot flags");
    }
}

static void boot_to_ota_app(void) {
    const esp_partition_t *ota_partition = esp_ota_get_next_update_partition(NULL);
    
    if (ota_partition != NULL) {
        ESP_LOGI(TAG, "Setting boot partition to: %s", ota_partition->label);
        esp_err_t err = esp_ota_set_boot_partition(ota_partition);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "Rebooting to main application...");
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_restart();
        } else {
            ESP_LOGE(TAG, "Failed to set boot partition: %s", esp_err_to_name(err));
        }
    } else {
        ESP_LOGE(TAG, "No OTA partition found! Staying in factory app.");
        // Enter infinite loop with status indication
        while (1) {
            vTaskDelay(pdMS_TO_TICKS(5000));
        }
    }
}
