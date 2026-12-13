#include "firefoxu/browser_core.hpp"

#include <algorithm>
#include <cstdint>
#include <string>

namespace firefoxu {
namespace {

constexpr std::size_t kMaximumTextBytes = 32 * 1024;
constexpr std::size_t kMaximumRawTextBytes = 64 * 1024;

char ascii_lower(char value)
{
    if (value >= 'A' && value <= 'Z') {
        return static_cast<char>(value - 'A' + 'a');
    }
    return value;
}

bool ascii_space(unsigned char value)
{
    return value == ' ' || value == '\t' || value == '\n' || value == '\r' ||
           value == '\f' || value == '\v';
}

std::string lowercase(std::string_view value)
{
    std::string result;
    result.reserve(value.size());
    for (const char character : value) {
        result.push_back(ascii_lower(character));
    }
    return result;
}

std::string_view trim(std::string_view value)
{
    while (!value.empty() && ascii_space(static_cast<unsigned char>(value.front()))) {
        value.remove_prefix(1);
    }
    while (!value.empty() && ascii_space(static_cast<unsigned char>(value.back()))) {
        value.remove_suffix(1);
    }
    return value;
}

bool valid_domain(std::string_view host)
{
    if (host.empty()) {
        return false;
    }

    if (host.front() == '[') {
        if (host.size() < 4 || host.back() != ']') {
            return false;
        }
        bool has_colon = false;
        for (std::size_t index = 1; index + 1 < host.size(); ++index) {
            const char character = host[index];
            has_colon = has_colon || character == ':';
            if (!((character >= '0' && character <= '9') ||
                  (ascii_lower(character) >= 'a' && ascii_lower(character) <= 'f') ||
                  character == ':' || character == '.')) {
                return false;
            }
        }
        return has_colon;
    }

    bool label_start = true;
    for (const char character : host) {
        const bool alphanumeric = (character >= 'a' && character <= 'z') ||
                                  (character >= '0' && character <= '9');
        if (alphanumeric) {
            label_start = false;
        } else if (character == '-') {
            if (label_start) {
                return false;
            }
            label_start = false;
        } else if (character == '.') {
            if (label_start) {
                return false;
            }
            label_start = true;
        } else {
            return false;
        }
    }
    return !label_start || host.back() == '.';
}

bool valid_port(std::string_view port)
{
    if (port.empty()) {
        return false;
    }
    unsigned int value = 0;
    for (const char digit : port) {
        if (digit < '0' || digit > '9') {
            return false;
        }
        value = value * 10 + static_cast<unsigned int>(digit - '0');
        if (value > 65535) {
            return false;
        }
    }
    return value != 0;
}

void append_codepoint(std::string& output, std::uint32_t codepoint)
{
    if (codepoint == 0 || codepoint > 0x10ffff ||
        (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
        codepoint = 0xfffd;
    }
    if (codepoint <= 0x7f) {
        output.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7ff) {
        output.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else if (codepoint <= 0xffff) {
        output.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    } else {
        output.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    }
}

bool decode_entity(std::string_view entity, std::uint32_t& codepoint)
{
    if (entity == "amp") {
        codepoint = '&';
    } else if (entity == "lt") {
        codepoint = '<';
    } else if (entity == "gt") {
        codepoint = '>';
    } else if (entity == "quot") {
        codepoint = '"';
    } else if (entity == "apos" || entity == "#39") {
        codepoint = '\'';
    } else if (entity == "nbsp") {
        codepoint = ' ';
    } else if (entity.size() > 1 && entity.front() == '#') {
        unsigned int base = 10;
        std::size_t index = 1;
        if (index < entity.size() &&
            (entity[index] == 'x' || entity[index] == 'X')) {
            base = 16;
            ++index;
        }
        if (index == entity.size()) {
            return false;
        }
        std::uint32_t value = 0;
        for (; index < entity.size(); ++index) {
            const char digit = entity[index];
            unsigned int component;
            if (digit >= '0' && digit <= '9') {
                component = static_cast<unsigned int>(digit - '0');
            } else if (base == 16 && ascii_lower(digit) >= 'a' &&
                       ascii_lower(digit) <= 'f') {
                component = static_cast<unsigned int>(ascii_lower(digit) - 'a' + 10);
            } else {
                return false;
            }
            if (component >= base || value > (0x10ffff - component) / base) {
                return false;
            }
            value = value * base + component;
        }
        codepoint = value;
    } else {
        return false;
    }
    return true;
}

std::string normalize_text(std::string_view raw)
{
    std::string output;
    output.reserve(std::min(raw.size(), kMaximumTextBytes));
    bool pending_space = false;
    bool pending_newline = false;

    for (std::size_t index = 0; index < raw.size() && output.size() < kMaximumTextBytes;) {
        const unsigned char character = static_cast<unsigned char>(raw[index]);
        if (character == '&') {
            const std::size_t semicolon = raw.find(';', index + 1);
            if (semicolon != std::string_view::npos && semicolon - index <= 16) {
                std::uint32_t codepoint = 0;
                if (decode_entity(raw.substr(index + 1, semicolon - index - 1), codepoint)) {
                    if (codepoint == ' ' || codepoint == '\n' || codepoint == '\t') {
                        pending_space = true;
                    } else {
                        if (pending_newline && !output.empty() && output.back() != '\n') {
                            output.push_back('\n');
                        } else if (pending_space && !output.empty() && output.back() != '\n') {
                            output.push_back(' ');
                        }
                        append_codepoint(output, codepoint);
                        pending_space = false;
                        pending_newline = false;
                    }
                    index = semicolon + 1;
                    continue;
                }
            }
        }

        if (character == '\r' || character == '\n') {
            pending_newline = true;
            pending_space = false;
            ++index;
            continue;
        }
        if (ascii_space(character)) {
            pending_space = true;
            ++index;
            continue;
        }

        if (pending_newline && !output.empty() && output.back() != '\n') {
            output.push_back('\n');
        } else if (pending_space && !output.empty() && output.back() != '\n') {
            output.push_back(' ');
        }
        output.push_back(static_cast<char>(character));
        pending_space = false;
        pending_newline = false;
        ++index;
    }

    while (!output.empty() && (output.back() == '\n' || output.back() == ' ')) {
        output.pop_back();
    }
    return output;
}

std::string_view tag_name(std::string_view tag, bool& closing, bool& self_closing)
{
    tag = trim(tag);
    closing = !tag.empty() && tag.front() == '/';
    if (closing) {
        tag.remove_prefix(1);
        tag = trim(tag);
    }
    self_closing = !tag.empty() && tag.back() == '/';
    if (self_closing) {
        tag.remove_suffix(1);
    }
    tag = trim(tag);
    std::size_t length = 0;
    while (length < tag.size()) {
        const unsigned char character = static_cast<unsigned char>(tag[length]);
        if (!((character >= 'a' && character <= 'z') ||
              (character >= 'A' && character <= 'Z') ||
              (character >= '0' && character <= '9'))) {
            break;
        }
        ++length;
    }
    return tag.substr(0, length);
}

bool is_block_tag(std::string_view name)
{
    return name == "address" || name == "article" || name == "blockquote" ||
           name == "br" || name == "div" || name == "footer" || name == "h1" ||
           name == "h2" || name == "h3" || name == "h4" || name == "h5" ||
           name == "h6" || name == "header" || name == "hr" || name == "li" ||
           name == "ol" || name == "p" || name == "pre" || name == "section" ||
           name == "table" || name == "tr" || name == "ul";
}

std::string extract_title(std::string_view html)
{
    const std::string lowered = lowercase(html);
    const std::size_t title_start = lowered.find("<title");
    if (title_start == std::string::npos) {
        return {};
    }
    const std::size_t content_start = lowered.find('>', title_start);
    if (content_start == std::string::npos) {
        return {};
    }
    const std::size_t title_end = lowered.find("</title", content_start + 1);
    if (title_end == std::string::npos) {
        return {};
    }
    return normalize_text(html.substr(content_start + 1, title_end - content_start - 1));
}

} // namespace

std::string Url::to_string() const
{
    std::string result = scheme + "://" + host;
    if (!port.empty()) {
        result += ":" + port;
    }
    return result + target;
}

std::optional<Url> parse_url(std::string_view input, std::string& error)
{
    error.clear();
    input = trim(input);
    if (input.empty()) {
        error = "Enter an HTTP or HTTPS URL.";
        return std::nullopt;
    }

    const std::size_t separator = input.find("://");
    if (separator == std::string_view::npos) {
        error = "A URL must start with http:// or https://.";
        return std::nullopt;
    }

    Url url;
    url.scheme = lowercase(input.substr(0, separator));
    if (url.scheme != "http" && url.scheme != "https") {
        error = "Only HTTP and HTTPS URLs are supported.";
        return std::nullopt;
    }

    const std::size_t authority_start = separator + 3;
    const std::size_t authority_end = input.find_first_of("/?#", authority_start);
    const std::string_view authority =
        input.substr(authority_start, authority_end == std::string_view::npos
                                          ? input.size() - authority_start
                                          : authority_end - authority_start);
    if (authority.empty() || authority.find('@') != std::string_view::npos) {
        error = "The URL has an empty host or embedded credentials.";
        return std::nullopt;
    }

    std::string_view host;
    std::string_view port;
    if (authority.front() == '[') {
        const std::size_t closing_bracket = authority.find(']');
        if (closing_bracket == std::string_view::npos) {
            error = "The URL contains an invalid IPv6 host.";
            return std::nullopt;
        }
        host = authority.substr(0, closing_bracket + 1);
        const std::string_view suffix = authority.substr(closing_bracket + 1);
        if (!suffix.empty()) {
            if (suffix.front() != ':') {
                error = "The URL has invalid text after its host.";
                return std::nullopt;
            }
            port = suffix.substr(1);
        }
    } else {
        const std::size_t colon = authority.rfind(':');
        if (colon != std::string_view::npos) {
            if (authority.find(':') != colon) {
                error = "IPv6 hosts must be enclosed in brackets.";
                return std::nullopt;
            }
            host = authority.substr(0, colon);
            port = authority.substr(colon + 1);
        } else {
            host = authority;
        }
    }

    url.host = lowercase(host);
    if (!valid_domain(url.host)) {
        error = "The URL contains an invalid host.";
        return std::nullopt;
    }
    if (!port.empty()) {
        if (!valid_port(port)) {
            error = "The URL contains an invalid port.";
            return std::nullopt;
        }
        url.port.assign(port);
    } else if (!authority.empty() && authority.back() == ':') {
        error = "The URL contains an empty port.";
        return std::nullopt;
    }

    std::string_view target;
    if (authority_end != std::string_view::npos) {
        target = input.substr(authority_end);
    }
    const std::size_t fragment = target.find('#');
    if (fragment != std::string_view::npos) {
        target = target.substr(0, fragment);
    }
    if (target.empty() || target.front() == '#') {
        url.target = "/";
    } else if (target.front() == '?') {
        url.target = "/" + std::string(target);
    } else if (target.front() == '/') {
        url.target.assign(target);
    } else {
        error = "The URL path is invalid.";
        return std::nullopt;
    }
    for (const unsigned char character : url.target) {
        if (character <= 0x20 || character == 0x7f) {
            error = "The URL path cannot contain spaces or control characters.";
            return std::nullopt;
        }
    }

    return url;
}

HtmlDocument extract_html_text(std::string_view html)
{
    HtmlDocument document;
    document.title = extract_title(html);

    std::string raw_text;
    raw_text.reserve(std::min(html.size(), kMaximumRawTextBytes));
    std::string suppressed_tag;
    bool inside_head = false;
    std::size_t index = 0;

    while (index < html.size() && raw_text.size() < kMaximumRawTextBytes) {
        if (html[index] != '<') {
            const std::size_t next_tag = html.find('<', index);
            const std::size_t end = next_tag == std::string_view::npos ? html.size() : next_tag;
            if (suppressed_tag.empty() && !inside_head) {
                const std::size_t length =
                    std::min(end - index, kMaximumRawTextBytes - raw_text.size());
                raw_text.append(html.substr(index, length));
            }
            index = end;
            continue;
        }

        if (html.substr(index, 4) == "<!--") {
            const std::size_t comment_end = html.find("-->", index + 4);
            index = comment_end == std::string_view::npos ? html.size() : comment_end + 3;
            continue;
        }

        std::size_t tag_end = index + 1;
        char quote = '\0';
        while (tag_end < html.size()) {
            const char character = html[tag_end];
            if (quote != '\0') {
                if (character == quote) {
                    quote = '\0';
                }
            } else if (character == '"' || character == '\'') {
                quote = character;
            } else if (character == '>') {
                break;
            }
            ++tag_end;
        }
        if (tag_end == html.size()) {
            break;
        }

        bool closing = false;
        bool self_closing = false;
        const std::string_view name =
            tag_name(html.substr(index + 1, tag_end - index - 1), closing, self_closing);
        const std::string normalized_name = lowercase(name);

        if (!suppressed_tag.empty()) {
            if (closing && normalized_name == suppressed_tag) {
                suppressed_tag.clear();
            }
        } else if (normalized_name == "head") {
            inside_head = !closing;
        } else if (!inside_head && !closing && !self_closing &&
                   (normalized_name == "script" || normalized_name == "style")) {
            suppressed_tag = normalized_name;
        } else if (!inside_head && normalized_name != "title" &&
                   is_block_tag(normalized_name)) {
            raw_text.push_back('\n');
        }
        index = tag_end + 1;
    }

    document.text = normalize_text(raw_text);
    return document;
}

} // namespace firefoxu
