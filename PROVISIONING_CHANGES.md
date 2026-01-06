# WiFi Provisioning Implementation - Changes Summary

## Overview
Removed hardcoded WiFi credentials and implemented a SoftAP (Soft Access Point) + Web Server provisioning system. Users can now connect from their phone to a captive portal without needing to navigate to an IP address.

## Changes Made

### 1. **Removed Hardcoded Credentials**
- **[main/Include/wifi.h](main/Include/wifi.h)**: Removed `WIFI_SSID` and `WIFI_PASS` macros
- Credentials are now loaded from NVS storage via device config

### 2. **Extended Device Config**
- **[main/Include/device_config.h](main/Include/device_config.h)**:
  - Added `DeviceConfig` struct with WiFi fields:
    - `wifi_ssid[32]`
    - `wifi_password[64]`
  - Added functions:
    - `Device_Config__Get()` - Returns pointer to config struct
    - `Device_Config__Set_WiFi_SSID()`
    - `Device_Config__Set_WiFi_Password()`
    - `Device_Config__Get_WiFi_SSID()`
    - `Device_Config__Get_WiFi_Password()`

- **[main/device_config.c](main/device_config.c)**:
  - Updated cache struct to use new `DeviceConfig` type
  - Load/save WiFi credentials to NVS during init
  - Implemented all new WiFi config functions

### 3. **Updated WiFi Driver**
- **[main/wifi.c](main/wifi.c)**:
  - Now reads WiFi credentials from device config instead of hardcoded macros
  - Added `Wifi__Start_AP()` prototype for future AP mode support
  - Falls back gracefully if credentials not found

### 4. **Implemented Provisioning System**
- **[main/Include/provisioning.h](main/Include/provisioning.h)** (NEW):
  - `Provisioning__Start()` - Start provisioning and wait for credentials
  - `Provisioning__Stop()` - Stop provisioning and cleanup

- **[main/provisioning.c](main/provisioning.c)** (NEW):
  - **SoftAP Setup**: Creates WiFi network "FactorySetup" with password "setup1234"
  - **HTTP Server**: Runs on port 80 (http://192.168.4.1)
  - **Captive Portal**: Intercepts HTTP requests and redirects to config page
  - **Web Form**: Simple HTML form to input WiFi SSID and password
  - **Form Parsing**: URL-decodes form data and validates inputs
  - **Automatic Storage**: Saves credentials to NVS and signals completion
  - **Success Feedback**: Shows confirmation page to user

### 5. **Updated Factory App**
- **[main/main.c](main/main.c)**:
  - Updated `perform_wifi_provisioning()` to call `Provisioning__Start()`
  - Removed placeholder comments and logs

### 6. **Build Configuration**
- **[main/CMakeLists.txt](main/CMakeLists.txt)**:
  - Added `provisioning.c` to source files

## How It Works

### User Flow:
1. **ESP boots** in factory mode (WiFi not configured)
2. **Device creates SoftAP**:
   - SSID: `FactorySetup`
   - Password: `setup1234`
   - IP: `192.168.4.1`
3. **User connects phone** to "FactorySetup" network
4. **Browser opens automatically** (captive portal detection)
5. **User sees form** to enter home WiFi SSID and password
6. **Device validates** and saves credentials to NVS
7. **Device reboots** and connects to home WiFi
8. **Main app boots** normally

### Captive Portal Benefits:
- ✅ **No manual IP entry** - Automatic browser redirect
- ✅ **Works on all phones** - Standard HTTP captive portal
- ✅ **User-friendly** - Simple HTML form
- ✅ **Reliable** - Standard web server (no BLE required)

## Technical Details

### NVS Storage:
- Namespace: `device_cfg`
- Keys:
  - `wifi_ssid` - WiFi network name (up to 32 chars)
  - `wifi_pass` - WiFi password (up to 64 chars)

### Form Parsing:
- Handles URL-encoded form data
- Validates non-empty SSID and password
- URL decodes spaces and special characters

### Security Notes:
- SoftAP password is hardcoded as `setup1234` (change if needed)
- Only active during provisioning mode
- TLS not used for initial provisioning (can add if needed)
- Credentials sent over HTTP (could add HTTPS if required)

## Future Improvements:
1. Add mDNS support so users can access `factory.local`
2. Add HTTPS support for credential transmission
3. Add scan for available WiFi networks
4. Add provisioning timeout
5. Add LED feedback during provisioning
6. Add retry count for failed connections
