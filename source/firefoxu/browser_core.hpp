#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace firefoxu {

struct Url {
    std::string scheme;
    std::string host;
    std::string port;
    std::string target;

    [[nodiscard]] std::string to_string() const;
};

struct HtmlDocument {
    std::string title;
    std::string text;
};

[[nodiscard]] std::optional<Url> parse_url(std::string_view input,
                                          std::string& error);
[[nodiscard]] HtmlDocument extract_html_text(std::string_view html);

} // namespace firefoxu
