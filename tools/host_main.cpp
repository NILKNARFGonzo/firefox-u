#include "firefoxu/browser_core.hpp"
#include "transport.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv)
{
    const std::string input = argc > 1 ? argv[1] : "https://github.com";
    std::string error;
    const auto url = firefoxu::parse_url(input, error);
    if (!url) {
        std::cerr << error << '\n';
        return 2;
    }

    const firefoxu::FetchResult response = firefoxu::fetch_page(*url);
    if (!response.ok) {
        std::cerr << "Request failed: " << response.error << '\n';
        return 1;
    }

    const firefoxu::HtmlDocument page = firefoxu::extract_html_text(response.body);
    std::cout << "HTTP " << response.status_code << '\n';
    std::cout << (page.title.empty() ? "(untitled)" : page.title) << "\n\n";
    std::cout << page.text << '\n';
    return 0;
}
