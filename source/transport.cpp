#include "transport.hpp"

#include <algorithm>
#include <cstddef>
#include <new>
#include <string>
#include <utility>

#if defined(FIREFOXU_WIIU)
#include <coreinit/dynload.h>
#include <cstring>
#else
#include <curl/curl.h>
#endif

namespace firefoxu {
namespace {

constexpr std::size_t kMaximumResponseBytes = 2 * 1024 * 1024;
constexpr long kCurlProtocolHttps = 1L << 1;
constexpr int kCurlInfoResponseCode = 0x200002;

struct ResponseBuffer {
    std::string body;
    bool exceeded_limit = false;
    bool allocation_failed = false;
};

std::size_t append_response(char* data, std::size_t size, std::size_t count,
                            void* user_data)
{
    auto& response = *static_cast<ResponseBuffer*>(user_data);
    if (size != 0 && count > static_cast<std::size_t>(-1) / size) {
        response.exceeded_limit = true;
        return 0;
    }
    const std::size_t byte_count = size * count;
    if (byte_count > kMaximumResponseBytes - response.body.size()) {
        response.exceeded_limit = true;
        return 0;
    }
    try {
        response.body.append(data, byte_count);
    } catch (const std::bad_alloc&) {
        response.allocation_failed = true;
        return 0;
    }
    return byte_count;
}

std::string transfer_error(const ResponseBuffer& response, const char* fallback)
{
    if (response.exceeded_limit) {
        return "The response exceeded the 2 MiB memory limit.";
    }
    if (response.allocation_failed) {
        return "Not enough memory to receive the page.";
    }
    return fallback;
}

#if defined(FIREFOXU_WIIU)

struct CurlApi {
    using EasyInit = void* (*)();
    using EasyCleanup = void (*)(void*);
    using EasySetopt = int (*)(void*, int, ...);
    using EasyPerform = int (*)(void*);
    using EasyGetinfo = int (*)(void*, int, ...);
    using EasyStrerror = const char* (*)(int);

    OSDynLoad_Module module = nullptr;
    EasyInit easy_init = nullptr;
    EasyCleanup easy_cleanup = nullptr;
    EasySetopt easy_setopt = nullptr;
    EasyPerform easy_perform = nullptr;
    EasyGetinfo easy_getinfo = nullptr;
    EasyStrerror easy_strerror = nullptr;

    ~CurlApi()
    {
        if (module != nullptr) {
            OSDynLoad_Release(module);
        }
    }
};

template <typename Function>
bool load_export(OSDynLoad_Module module, const char* name, Function& function)
{
    void* address = nullptr;
    if (OSDynLoad_FindExport(module, OS_DYNLOAD_EXPORT_FUNC, name, &address) !=
        OS_DYNLOAD_OK) {
        return false;
    }
    static_assert(sizeof(function) == sizeof(address),
                  "Wii U function pointers must match data pointer size");
    std::memcpy(&function, &address, sizeof(function));
    return function != nullptr;
}

struct EasyHandle {
    CurlApi& api;
    void* handle;

    ~EasyHandle()
    {
        if (handle != nullptr) {
            api.easy_cleanup(handle);
        }
    }
};

FetchResult fetch_wiiu(const Url& url)
{
    FetchResult result;
    if (url.scheme != "https") {
        result.error = "Wii U requests are restricted to HTTPS.";
        return result;
    }

    CurlApi api;
    if (OSDynLoad_Acquire("nlibcurl.rpl", &api.module) != OS_DYNLOAD_OK ||
        !load_export(api.module, "curl_easy_init", api.easy_init) ||
        !load_export(api.module, "curl_easy_cleanup", api.easy_cleanup) ||
        !load_export(api.module, "curl_easy_setopt", api.easy_setopt) ||
        !load_export(api.module, "curl_easy_perform", api.easy_perform) ||
        !load_export(api.module, "curl_easy_getinfo", api.easy_getinfo) ||
        !load_export(api.module, "curl_easy_strerror", api.easy_strerror)) {
        result.error = "The Wii U system nlibcurl module is unavailable or incomplete.";
        return result;
    }

    EasyHandle easy{api, api.easy_init()};
    if (easy.handle == nullptr) {
        result.error = "nlibcurl could not create an HTTPS request.";
        return result;
    }

    ResponseBuffer response;
    const std::string request_url = url.to_string();
    auto set_long = [&api, &easy](int option, long value) {
        return api.easy_setopt(easy.handle, option, value) == 0;
    };
    const bool configured =
        api.easy_setopt(easy.handle, 10002, request_url.c_str()) == 0 &&
        api.easy_setopt(easy.handle, 20011, &append_response) == 0 &&
        api.easy_setopt(easy.handle, 10001, &response) == 0 &&
        api.easy_setopt(easy.handle, 10018, "Firefox-U/0.1") == 0 &&
        set_long(13, 30) &&
        set_long(52, 1) &&
        set_long(64, 1) &&
        set_long(68, 5) &&
        set_long(78, 10) &&
        set_long(81, 2) &&
        set_long(181, kCurlProtocolHttps) &&
        set_long(182, kCurlProtocolHttps);
    if (!configured) {
        result.error = "nlibcurl rejected the verified HTTPS request settings.";
        return result;
    }

    const int transfer_code = api.easy_perform(easy.handle);
    if (transfer_code != 0) {
        const char* message = api.easy_strerror(transfer_code);
        result.error = transfer_error(response, message != nullptr
                                                     ? message
                                                     : "The HTTPS request failed.");
        return result;
    }

    long status_code = 0;
    if (api.easy_getinfo(easy.handle, kCurlInfoResponseCode, &status_code) != 0) {
        result.error = "nlibcurl could not read the HTTP response status.";
        return result;
    }
    result.status_code = status_code;
    if (status_code < 200 || status_code >= 300) {
        result.error = "The server returned HTTP " + std::to_string(status_code) + ".";
        return result;
    }
    result.ok = true;
    result.body = std::move(response.body);
    return result;
}

#else

struct CurlEasy {
    CURL* handle = curl_easy_init();
    ~CurlEasy()
    {
        if (handle != nullptr) {
            curl_easy_cleanup(handle);
        }
    }
};

FetchResult fetch_host(const Url& url)
{
    FetchResult result;
    if (url.scheme != "https") {
        result.error = "Requests are restricted to HTTPS.";
        return result;
    }

    CurlEasy easy;
    if (easy.handle == nullptr) {
        result.error = "libcurl could not create an HTTPS request.";
        return result;
    }

    ResponseBuffer response;
    const std::string request_url = url.to_string();
    const auto set_long = [&easy](CURLoption option, long value) {
        return curl_easy_setopt(easy.handle, option, value) == CURLE_OK;
    };
    const bool configured =
        curl_easy_setopt(easy.handle, CURLOPT_URL, request_url.c_str()) == CURLE_OK &&
        curl_easy_setopt(easy.handle, CURLOPT_WRITEFUNCTION, &append_response) == CURLE_OK &&
        curl_easy_setopt(easy.handle, CURLOPT_WRITEDATA, &response) == CURLE_OK &&
        curl_easy_setopt(easy.handle, CURLOPT_USERAGENT, "Firefox-U/0.1") == CURLE_OK &&
        set_long(CURLOPT_TIMEOUT, 30) &&
        set_long(CURLOPT_FOLLOWLOCATION, 1) &&
        set_long(CURLOPT_MAXREDIRS, 5) &&
        set_long(CURLOPT_SSL_VERIFYPEER, 1) &&
        set_long(CURLOPT_SSL_VERIFYHOST, 2) &&
        curl_easy_setopt(easy.handle, CURLOPT_PROTOCOLS_STR, "https") == CURLE_OK &&
        curl_easy_setopt(easy.handle, CURLOPT_REDIR_PROTOCOLS_STR, "https") == CURLE_OK;
    if (!configured) {
        result.error = "libcurl rejected the verified HTTPS request settings.";
        return result;
    }

    const CURLcode transfer_code = curl_easy_perform(easy.handle);
    if (transfer_code != CURLE_OK) {
        result.error = transfer_error(response, curl_easy_strerror(transfer_code));
        return result;
    }

    long status_code = 0;
    if (curl_easy_getinfo(easy.handle, CURLINFO_RESPONSE_CODE, &status_code) != CURLE_OK) {
        result.error = "libcurl could not read the HTTP response status.";
        return result;
    }
    result.status_code = status_code;
    if (status_code < 200 || status_code >= 300) {
        result.error = "The server returned HTTP " + std::to_string(status_code) + ".";
        return result;
    }
    result.ok = true;
    result.body = std::move(response.body);
    return result;
}

#endif

} // namespace

FetchResult fetch_page(const Url& url)
{
#if defined(FIREFOXU_WIIU)
    return fetch_wiiu(url);
#else
    return fetch_host(url);
#endif
}

} // namespace firefoxu
