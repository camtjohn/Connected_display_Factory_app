#ifndef WIFI_H
#define WIFI_H

#define INIT_WIFI_MAXIMUM_RETRY  3

void Wifi__Start(void);
void Wifi__Start_AP(const char *ssid, const char *password);

#endif