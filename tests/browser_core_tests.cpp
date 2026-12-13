#include "firefoxu/browser_core.hpp"
#include "transport.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

void expect(bool condition, std::string_view message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(1);
    }
}

void test_url_parsing()
{
    std::string error;
    const auto url =
        firefoxu::parse_url("  HTTPS://GitHub.com/issues?q=a#top  ", error);
    expect(url.has_value(), "valid HTTPS URL is accepted");
    expect(url->scheme == "https", "scheme is normalized");
    expect(url->host == "github.com", "host is normalized");
    expect(url->target == "/issues?q=a", "fragment is not sent to the server");
    expect(url->to_string() == "https://github.com/issues?q=a",
           "URL can be serialized");

    const auto query_only = firefoxu::parse_url("https://example.com?q=1", error);
    expect(query_only.has_value(), "query-only URL is accepted");
    expect(query_only->target == "/?q=1", "query-only URL receives a root path");

    expect(!firefoxu::parse_url("ftp://example.com", error),
           "unsupported schemes are rejected");
    expect(!firefoxu::parse_url("https://user@example.com", error),
           "embedded credentials are rejected");
    expect(!firefoxu::parse_url("https://example.com:70000", error),
           "out-of-range ports are rejected");
    expect(!firefoxu::parse_url("https://example..com", error),
           "empty host labels are rejected");
    expect(!firefoxu::parse_url("https://example.com/a b", error),
           "spaces in paths are rejected");
}

void test_html_text_extraction()
{
    const firefoxu::HtmlDocument page = firefoxu::extract_html_text(
        "<html><head><title>GitHub &amp; Friends</title>"
        "<style>.hidden{}</style></head><body>"
        "<h1>Hello&nbsp;world</h1><p>Safe &lt; text</p>"
        "<script>secret()</script><!-- hidden -->"
        "<p>&#x1F680;</p></body></html>");

    expect(page.title == "GitHub & Friends", "title entities are decoded");
    expect(page.text.find("Hello world") != std::string::npos,
           "visible text and nonbreaking spaces are extracted");
    expect(page.text.find("Safe < text") != std::string::npos,
           "text entities are decoded");
    expect(page.text.find("secret") == std::string::npos,
           "script contents are excluded");
    expect(page.text.find("hidden") == std::string::npos,
           "head styles and comments are excluded");
    expect(page.text.find("\xf0\x9f\x9a\x80") != std::string::npos,
           "numeric Unicode entities are decoded as UTF-8");
}

void test_transport_requires_https()
{
    std::string error;
    const auto url = firefoxu::parse_url("http://example.com", error);
    expect(url.has_value(), "HTTP URL can be parsed for policy enforcement");
    const firefoxu::FetchResult response = firefoxu::fetch_page(*url);
    expect(!response.ok, "plain HTTP requests are refused");
    expect(response.error.find("HTTPS") != std::string::npos,
           "plain HTTP rejection explains the HTTPS requirement");
}

} // namespace

int main()
{
    test_url_parsing();
    test_html_text_extraction();
    test_transport_requires_https();
    std::cout << "Browser core tests passed.\n";
    return 0;
}
