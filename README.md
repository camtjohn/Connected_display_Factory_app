# Factory App - Simplified OTA & Provisioning

## Overview
Lightweight bootloader application that handles:
- WiFi credential provisioning
- OTA firmware downloads
- Boot decision logic

## Workflow

1. **ESP boots** → Bootloader checks OTA data
2. **Factory boots if**:
   - No valid OTA app exists
   - WiFi not configured  
   - Main app set "boot to factory" flag
   - User requested reconfiguration

3. **Factory performs**:
   - WiFi provisioning (if needed)
   - OTA download (if requested)
   - Boots to main OTA app

4. **Main app runs** normally, can request factory boot for updates

## Building & Flashing

### Initial Flash (Factory + Partition Table)
```powershell
cd c:\Personal\factory_app
idf.py build
idf.py flash --partition-table partitions.csv
```

This flashes:
- Bootloader
- Partition table
- Factory app → factory partition

### Subsequent OTA Updates (Main App)
```powershell
cd c:\Personal\Connected_display
idf.py build
# Upload firmware.bin to OTA server
# Device downloads to OTA_0 or OTA_1
```

## From Main App - Trigger Factory Boot

```c
#include "ota.h"

// Request OTA update via factory app
OTA__Request_Factory_Boot();  // Sets NVS flag and reboots
```

## Certificate Sharing

Both apps access the same NVS partition, so:
- WiFi credentials stored once
- TLS certificates embedded in both apps
- Device config shared via NVS

## Size Budget
- **Factory**: ~500KB (minimal features)
- **OTA_0/OTA_1**: ~3MB each (full app)
