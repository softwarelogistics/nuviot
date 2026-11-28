#include "../src/OtaDownloadUrl.h"
#include <assert.h>
#include <string>
#include <iostream>

int main()
{
    using namespace OtaDownloadUrl;
    const std::string id = "0123456789abcdef0123456789abcdef";
    const char *trusted[] = {"nuviot.com", "api-dev.nuviot.com", "api.nuviot.com",
        "API-LIVE.NUVIOT.COM", "firmware.eu.nuviot.com"};
    for (const char *host : trusted)
    {
        assert(trustedHostname(host, strlen(host)));
        const std::string url = std::string(SecurePrefix) + host + DownloadPath + id;
        assert(validDownloadUrl(url.c_str(), url.size()));
    }
    const char *untrusted[] = {"", "evilnuviot.com", "nuviot.com.evil.example",
        ".nuviot.com", "api..nuviot.com", "-api.nuviot.com", "api-.nuviot.com",
        "bad_host.nuviot.com", "nuviot.com.", "127.0.0.1", "https://api.nuviot.com",
        "api.nuviot.com:443", "user@api.nuviot.com", "api.nuviot.com/path",
        "api.nuviot.com?x=1", "api.nuviot.com#x", " api.nuviot.com",
        "api.nuviot.com ", "api.nuviot.com\n", "api\\nuviot.com"};
    for (const char *host : untrusted)
        assert(!trustedHostname(host, strlen(host)));
    const char embeddedNull[] = "api.nuviot.com\0.evil.example";
    assert(!trustedHostname(embeddedNull, sizeof(embeddedNull) - 1));
    assert(!trustedHostname(nullptr, 15));
    const std::string longLabel = std::string(64, 'a') + ".nuviot.com";
    assert(!trustedHostname(longLabel.c_str(), longLabel.size()));

    assert(validRequestId(id.c_str(), id.size()));
    const std::string uppercaseId = "0123456789ABCDEF0123456789ABCDEF";
    assert(validRequestId(uppercaseId.c_str(), uppercaseId.size()));
    assert(!validRequestId(nullptr, 32));
    assert(!validRequestId("test-id", 7));
    assert(!validRequestId("0123456789abcdef0123456789abcde/", 32));
    assert(!validRequestId(id.c_str(), 31));

    const std::string legacy = std::string(LegacyPrefix) + id;
    assert(validDownloadUrl(legacy.c_str(), legacy.size()));
    const std::string invalidUrls[] = {
        "http://api-dev.nuviot.com" + std::string(DownloadPath) + id,
        "https://evilnuviot.com" + std::string(DownloadPath) + id,
        "https://api.nuviot.com:443" + std::string(DownloadPath) + id,
        "https://api.nuviot.com/other/" + id,
        "https://api.nuviot.com" + std::string(DownloadPath) + id + "?start=0",
        "https://api.nuviot.com" + std::string(DownloadPath) + id + "/size",
        "http://firmware.nuviot.com:14236/other/" + id
    };
    for (const auto &url : invalidUrls)
        assert(!validDownloadUrl(url.c_str(), url.size()));
    std::cout << "OTA download URL validation scenarios passed\n";
}
