#include "OtaServices.h"
#include <HTTPClient.h>
#include "WiFiHttpsClient.h"

#include <Update.h>
#include <esp_spi_flash.h>
#include <esp_ota_ops.h>
#include <esp_image_format.h>

#include "OtaTransfer.h"
#include "OtaDownloadUrl.h"
#include <stdlib.h>
#include <string.h>

namespace
{
    const size_t WifiBlockSize = 4096;
    const size_t SizeBodyCapacity = 32;
    // Never use HTTPClient::begin(url) for HTTPS: Arduino-ESP32 2.0.6
    // creates a CA-less TLS transport on that path. HTTPS always receives
    // the explicitly configured secure client; HTTP is never a fallback.
    bool beginRequest(HTTPClient *client, WiFiHttpsClient *secureClient, const String &url)
    {
        if (url.startsWith("https://"))
        {
            if (!secureClient || !WiFiHttpsClient::isDeviceClockValid()) return false;
            return client->begin(*secureClient, url);
        }
        if (url.startsWith("http://"))
        {
            if (secureClient) return false;
            return client->begin(url);
        }
        return false;
    }

    // HTTPClient handles both Content-Length and chunked size responses. This
    // sink never allocates or accepts bytes outside the supplied buffer.
    class BoundedBody : public Stream
    {
        uint8_t *buffer;
        size_t capacity;
        size_t count = 0;
    public:
        BoundedBody(uint8_t *data, size_t limit) : buffer(data), capacity(limit) {}
        size_t size() const { return count; }
        int available() override { return 0; }
        int read() override { return -1; }
        int peek() override { return -1; }
        void flush() override {}
        size_t write(uint8_t value) override { return write(&value, 1); }
        size_t write(const uint8_t *data, size_t length) override
        {
            if (length > capacity - count) return 0;
            memcpy(buffer + count, data, length);
            count += length;
            return length;
        }
    };
}

#ifdef LCD_DISPLAY
#ifdef CELLULAR_ENABLED
OtaServices::OtaServices(Display *display, Console *console, NuvIoTState *state, SIMModem *modem, Hal *hal)
{
    m_display = display;
    m_hal = hal;
    m_modem = modem;
    m_console = console;
    m_state = state;
}
#endif

OtaServices::OtaServices(Display *display, Console *console, NuvIoTState *state, Hal *hal)
{
    m_display = display;
    m_hal = hal;
    m_console = console;
    m_state = state;
}
#endif

#ifdef CELLULAR_ENABLED
OtaServices::OtaServices(Console *console, NuvIoTState *state, SIMModem *modem, Hal *hal)
{
    m_hal = hal;
    m_modem = modem;
    m_console = console;
    m_state = state;
}
#endif

OtaServices::OtaServices(Console *console, NuvIoTState *state, Hal *hal)
{
    m_hal = hal;
    m_console = console;
    m_state = state;
}


OtaServices::~OtaServices()
{
}

bool OtaServices::buildDownloadUrl(const String &requestId, const uint8_t *hostname, size_t length, String &url)
{
    url = "";
    if (!OtaDownloadUrl::validRequestId(requestId.c_str(), requestId.length()) ||
        !OtaDownloadUrl::trustedHostname(reinterpret_cast<const char *>(hostname), length))
        return false;

    char host[254];
    for (size_t i = 0; i < length; ++i)
        host[i] = OtaDownloadUrl::lower(static_cast<char>(hostname[i]));
    host[length] = 0;
    url = String(OtaDownloadUrl::SecurePrefix) + String(host) +
        String(OtaDownloadUrl::DownloadPath) + requestId;
    return OtaDownloadUrl::validDownloadUrl(url.c_str(), url.length());
}

bool OtaServices::buildLegacyDownloadUrl(const String &requestId, String &url)
{
    url = "";
    if (!OtaDownloadUrl::validRequestId(requestId.c_str(), requestId.length())) return false;
    url = String(OtaDownloadUrl::LegacyPrefix) + requestId;
    return OtaDownloadUrl::validDownloadUrl(url.c_str(), url.length());
}

bool OtaServices::setDownloadUrl(String url)
{
    m_url = "";
    if (!OtaDownloadUrl::validDownloadUrl(url.c_str(), url.length())) return false;
    m_url = url;
    return true;
}

#ifdef CELLULAR_ENABLED
bool OtaServices::downloadWithModem(String url)
{
    if (!OtaDownloadUrl::validDownloadUrl(url.c_str(), url.length())) return false;
#ifdef LCD_DISPLAY
    if (m_display)
    {
        m_display->clearBuffer();
        m_display->drawStr("Updating Firmware");
        m_display->sendBuffer();
    }
#endif

    return m_modem && url.length() != 0 && m_modem->beginDownload(url);
}

bool OtaServices::downloadWithModem()
{
#ifdef LCD_DISPLAY
    if (m_display)
    {
        m_display->clearBuffer();
        m_display->drawStr("Updating Firmware");
        m_display->sendBuffer();
    }
#endif

    if (m_url == NULL || m_url.length() == 0)
    {
        m_console->println(F("[OtaServices__downloadOverWiFi] - no url set."));

        return false;
    }

    m_state->OTAState = 101;

    return m_modem && OtaDownloadUrl::validDownloadUrl(m_url.c_str(), m_url.length()) && m_modem->beginDownload(m_url);
}
#endif

bool OtaServices::start(String url)
{
    #ifdef CELLULAR_ENABLED
    if (m_modem != NULL)
    {
        return downloadWithModem(url);
    }
    else
    {
        return downloadOverWiFi(url);
    }
    #endif
    
    return downloadOverWiFi(url);   
}

void OtaServices::markCompleted(HTTPClient *client, WiFiHttpsClient *secureClient, String url, bool success)
{
    m_hal->feedHWWatchdog();
    int status = -1;
    if (beginRequest(client, secureClient, url + (success ? "/success" : "/failed")))
        status = client->GET();
    client->end();
    m_console->println(String(F("[OTA] terminal HTTP status=")) + String(status));
}

int64_t OtaServices::getFileSize(HTTPClient *client, WiFiHttpsClient *secureClient, String url)
{
    uint8_t body[SizeBodyCapacity + 1] = {};
    BoundedBody sink(body, SizeBodyCapacity);
    int result = -1;
    int declared = -1;
    if (beginRequest(client, secureClient, url) && client->GET() == 200)
    {
        declared = client->getSize();
        if (declared == -1 || (declared > 0 && declared <= static_cast<int>(SizeBodyCapacity)))
            result = client->writeToStream(&sink);
    }
    client->end();
    uint32_t size = 0;
    if (result <= 0 || (declared >= 0 && result != declared) ||
        static_cast<size_t>(result) != sink.size() ||
        memchr(body, 0, sink.size()) ||
        !OtaTransfer::parseDecimal(reinterpret_cast<const char *>(body), INT32_MAX, size) || !size)
        return -1;
    return size;
}

int64_t OtaServices::fetchBlock(HTTPClient *client, WiFiHttpsClient *secureClient, const String &url, uint32_t start, uint8_t *buffer, size_t length)
{
    const String query = url + "?start=" + String(start) + "&length=" + String(length);
    BoundedBody sink(buffer, length);
    int result = -1;
    if (beginRequest(client, secureClient, query))
    {
        const int status = client->GET();
        if (status == 200 && client->getSize() == static_cast<int>(length))
            result = client->writeToStream(&sink);
    }
    client->end();
    if (result < 0 || static_cast<size_t>(result) != length || sink.size() != length)
        return -1;
    return result;
}

bool OtaServices::downloadOverWiFi()
{
    if (m_url == NULL || m_url.length() == 0)
    {
        m_console->println(F("[OtaServices__downloadOverWiFi] - no url set."));

        return false;
    }

    m_state->OTAState = 101;

    return downloadOverWiFi(m_url);
}

bool OtaServices::downloadOverWiFi(String url)
{
    if (!OtaDownloadUrl::validDownloadUrl(url.c_str(), url.length()))
    {
        m_console->printError(F("[OTA] rejected firmware download URL"));
        return false;
    }
    if (url.startsWith("https://"))
    {
        WiFiHttpsClient secureClient;
        return downloadOverWiFi(url, &secureClient);
    }
    if (url.startsWith("http://")) return downloadOverWiFi(url, NULL);

    m_console->printError(F("[OTA] unsupported firmware URL scheme"));
    return false;
}

bool OtaServices::downloadOverWiFi(String url, WiFiHttpsClient *secureClient)
{
    if (!url.length()) return false;
    m_console->enableBTOut(false);
    m_hal->enableHWWatchdog(120);
    m_hal->feedHWWatchdog();

    HTTPClient http;
    http.setReuse(false);
    http.setConnectTimeout(5000);
    http.setTimeout(5000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    bool success = false;
    bool begun = false;
    const bool clockReady = !secureClient || secureClient->synchronizeClock(m_hal, m_console);
    const char *failure = clockReady ? "invalid firmware size or partition" : "device clock unavailable";
    uint8_t *buffer = NULL;

#ifdef LCD_DISPLAY
    if (m_display)
    {
        m_display->clearBuffer();
        m_display->drawStr("Updating Firmware");
        m_display->sendBuffer();
    }
#endif

    const int64_t size = clockReady ? getFileSize(&http, secureClient, url + "/size") : -1;
    const esp_partition_t *partition = esp_ota_get_next_update_partition(NULL);
    if (size > 0 && partition && static_cast<uint64_t>(size) <= partition->size)
    {
        failure = "receive allocation failed";
        buffer = static_cast<uint8_t *>(malloc(WifiBlockSize));
        if (buffer)
        {
            failure = "Update.begin failed";
            begun = Update.begin(static_cast<uint32_t>(size), U_FLASH);
            if (begun)
            {
                const auto result = OtaTransfer::transfer(static_cast<uint32_t>(size), buffer, WifiBlockSize,
                    [&](uint32_t offset, uint8_t *data, size_t length) {
                        return fetchBlock(&http, secureClient, url, offset, data, length);
                    },
                    [](uint8_t *data, size_t length) { return Update.write(data, length); },
                    [&]() { m_hal->feedHWWatchdog(); });
                m_hal->feedHWWatchdog();
                failure = result == OtaTransfer::ReadFailed ? "chunk download failed" :
                    result == OtaTransfer::WriteFailed ? "flash write failed" : "flash finalization failed";
                success = result == OtaTransfer::Complete && Update.isFinished() && Update.end();
            }
        }
    }

    if (!success && begun) Update.abort();
    free(buffer);
    if (success) m_console->println("[OTA] flash complete");
    else m_console->printError(String("[OTA] ") + failure);
#ifdef LCD_DISPLAY
    if (m_display) m_display->drawStr(success ? "Success flashing" : "Flashing failed", "Restarting");
#endif
    markCompleted(&http, secureClient, url, success);
    m_hal->feedHWWatchdog();
    delay(2000);
    // Preserve legacy reboot on either outcome (restores communications/BT).
    m_hal->restart();
    return success;
}
