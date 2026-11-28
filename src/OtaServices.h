#ifndef OTASERVICES_H
#define OTASERVICES_H

#ifdef LCD_DISPLAY
#include "Display.h"
#endif

#include "Hal.h"
#ifdef CELLULAR_ENABLED
#include "SIMModem.h"
#endif

#include <HTTPClient.h>
#include "NuvIoTState.h"

class WiFiHttpsClient;

typedef enum
{
    DownloadingAndSaving_e = 0x01,
    Flashing_e
} DlState;

#ifndef TEMP_BUFFER_SIZE
#define TEMP_BUFFER_SIZE 1024
#endif
#define RCV_BUFFER_SIZE 65535

typedef struct
{
    char *url;
    char *caCert;
    char *md5;;
} DlInfo;

class OtaServices
{
private:
    String m_url;
#ifdef LCD_DISPLAY
    Display *m_display = NULL;
#endif

    Hal *m_hal;
#ifdef CELLULAR_ENABLED
    SIMModem *m_modem = NULL;
#endif

    Console *m_console;
    NuvIoTState *m_state;

    int64_t getFileSize(HTTPClient *client, WiFiHttpsClient *secureClient, String url);
    int64_t fetchBlock(HTTPClient *client, WiFiHttpsClient *secureClient, const String &url, uint32_t start, uint8_t *buffer, size_t length);
    void markCompleted(HTTPClient *client, WiFiHttpsClient *secureClient, String url, bool success);
    bool downloadOverWiFi(String url, WiFiHttpsClient *secureClient);

public:
#ifdef LCD_DISPLAY
#ifdef CELLULAR_ENABLED
    OtaServices(Display *display, Console *console, NuvIoTState *state, SIMModem *modem, Hal *hal);
#endif
    OtaServices(Display *display, Console *console, NuvIoTState *state, Hal *hal);
 #endif

 #ifdef CELLULAR_ENABLED
    OtaServices(Console *console, NuvIoTState *state, SIMModem *modem, Hal *hal);
#endif    

    OtaServices(Console *console, NuvIoTState *state, Hal *hal);
    
    ~OtaServices();
#ifdef CELLULAR_ENABLED   
    bool downloadWithModem(String url);
    bool downloadWithModem();
#endif

    bool downloadOverWiFi();
    bool downloadOverWiFi(String url);
    // Secure MQTT requests never implicitly fall back to the legacy endpoint.
    static bool buildDownloadUrl(const String &requestId, const uint8_t *hostname, size_t length, String &url);
    static bool buildLegacyDownloadUrl(const String &requestId, String &url);
    bool setDownloadUrl(String url);

    bool start(String url);
};

// #if !defined(NO_GLOBAL_INSTANCES) && !defined(NO_GLOBAL_HttpFOTA)
// extern OtaServices httpFOTA;
// #endif

#endif
