#pragma once

#include "firefoxu/browser_core.hpp"

#include <string>

namespace firefoxu {

struct FetchResult {
    bool ok = false;
    long status_code = 0;
    std::string body;
    std::string error;
};

[[nodiscard]] FetchResult fetch_page(const Url& url);

} // namespace firefoxu
