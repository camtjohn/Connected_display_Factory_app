#ifndef PROVISIONING_H
#define PROVISIONING_H

/**
 * @brief Start WiFi provisioning via SoftAP + Web Server
 * 
 * Creates a SoftAP access point with a captive portal so users can
 * connect from their phone and configure WiFi credentials without
 * needing to navigate to a specific IP address.
 * 
 * The SoftAP will be named "FactorySetup" and serves an HTTP server
 * with a configuration page at 192.168.4.1
 * 
 * This function blocks until WiFi credentials are received and validated.
 * 
 * @return 0 on success, -1 on error
 */
int Provisioning__Start(void);

/**
 * @brief Stop provisioning and clean up SoftAP
 */
void Provisioning__Stop(void);

#endif // PROVISIONING_H
