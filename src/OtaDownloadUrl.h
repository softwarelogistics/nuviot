#ifndef NUVIOT_OTA_DOWNLOAD_URL_H
#define NUVIOT_OTA_DOWNLOAD_URL_H

#include <stddef.h>
#include <string.h>

namespace OtaDownloadUrl
{
    static const char SecurePrefix[] = "https://";
    static const char DownloadPath[] = "/api/firmware/download/";
    static const char LegacyPrefix[] = "http://firmware.nuviot.com:14236/api/firmware/download/";

    inline char lower(char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }
    inline bool alnum(char c)
    {
        c = lower(c);
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    }

    // DownloadId is the platform's normalized 32-character GUID.
    inline bool validRequestId(const char *id, size_t length)
    {
        if (!id || length != 32) return false;
        for (size_t i = 0; i < length; ++i)
        {
            const char c = lower(id[i]);
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
        }
        return true;
    }

    // Validate the actual length-delimited MQTT payload, not a truncated C string.
    // ASCII DNS labels only, with the exact trusted root or a dot boundary.
    inline bool trustedHostname(const char *host, size_t length)
    {
        if (!host || length < 10 || length > 253) return false;
        const char root[] = "nuviot.com";
        const size_t rootStart = length - (sizeof(root) - 1);
        if (rootStart && host[rootStart - 1] != '.') return false;
        for (size_t i = 0; i < sizeof(root) - 1; ++i)
            if (lower(host[rootStart + i]) != root[i]) return false;

        size_t labelLength = 0;
        for (size_t i = 0; i < length; ++i)
        {
            const char c = host[i];
            if (c == '.')
            {
                if (!labelLength || host[i - 1] == '-') return false;
                labelLength = 0;
            }
            else
            {
                if (!alnum(c) && c != '-') return false;
                if ((!labelLength && c == '-') || ++labelLength > 63) return false;
            }
        }
        return labelLength != 0 && host[length - 1] != '-';
    }

    // Check the complete initial download URL at the OTA service boundary.
    // The legacy exception is fixed to its original host, port and path.
    inline bool validDownloadUrl(const char *url, size_t length)
    {
        if (!url || length == 0) return false;
        const size_t legacyLength = sizeof(LegacyPrefix) - 1;
        if (length == legacyLength + 32 && memcmp(url, LegacyPrefix, legacyLength) == 0)
            return validRequestId(url + legacyLength, 32);

        const size_t prefixLength = sizeof(SecurePrefix) - 1;
        const size_t pathLength = sizeof(DownloadPath) - 1;
        if (length < prefixLength + 10 + pathLength + 32 ||
            memcmp(url, SecurePrefix, prefixLength) != 0) return false;
        const size_t hostLength = length - prefixLength - pathLength - 32;
        return trustedHostname(url + prefixLength, hostLength) &&
            memcmp(url + prefixLength + hostLength, DownloadPath, pathLength) == 0 &&
            validRequestId(url + length - 32, 32);
    }
}
#endif
