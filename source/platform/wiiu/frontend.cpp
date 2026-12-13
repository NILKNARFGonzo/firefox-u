#include "platform/wiiu/frontend.hpp"

#include "firefoxu/browser_core.hpp"
#include "transport.hpp"

#include <coreinit/filesystem.h>
#include <coreinit/memdefaultheap.h>
#include <nn/swkbd.h>
#include <vpad/input.h>

#include <whb/gfx.h>
#include <whb/log.h>
#include <whb/log_console.h>
#include <whb/proc.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace firefoxu::wiiu {
namespace {

constexpr std::size_t kMaximumShownBytes = 3500;
constexpr std::size_t kMaximumHistoryEntries = 16;
constexpr uint32_t kControllerPollCount = 1;

struct BrowserPage {
    std::string url;
    std::string title;
    std::string text;
};

std::string utf16_to_utf8(const char16_t* input)
{
    std::string output;
    if (input == nullptr) {
        return output;
    }

    for (std::size_t index = 0; input[index] != u'\0'; ++index) {
        uint32_t codepoint = input[index];
        if (codepoint >= 0xd800 && codepoint <= 0xdbff) {
            const uint32_t low = input[index + 1];
            if (low >= 0xdc00 && low <= 0xdfff) {
                codepoint = 0x10000 + ((codepoint - 0xd800) << 10) + (low - 0xdc00);
                ++index;
            } else {
                codepoint = 0xfffd;
            }
        } else if (codepoint >= 0xdc00 && codepoint <= 0xdfff) {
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
    return output;
}

std::u16string ascii_to_utf16(std::string_view input)
{
    std::u16string output;
    output.reserve(input.size());
    for (const unsigned char character : input) {
        output.push_back(character < 0x80 ? static_cast<char16_t>(character) : u'?');
    }
    return output;
}

void render_software_keyboard()
{
    WHBGfxBeginRender();

    WHBGfxBeginRenderTV();
    WHBGfxClearColor(0.06f, 0.08f, 0.12f, 1.0f);
    nn::swkbd::DrawTV();
    WHBGfxFinishRenderTV();

    WHBGfxBeginRenderDRC();
    WHBGfxClearColor(0.06f, 0.08f, 0.12f, 1.0f);
    nn::swkbd::DrawDRC();
    WHBGfxFinishRenderDRC();

    WHBGfxFinishRender();
}

bool run_address_keyboard(std::string_view current_url, std::string& entered_url)
{
    const std::u16string initial_url = ascii_to_utf16(current_url);
    nn::swkbd::AppearArg appear;
    appear.keyboardArg.configArg.languageType = nn::swkbd::LanguageType::English;
    appear.keyboardArg.configArg.controllerType = nn::swkbd::ControllerType::DrcGamepad;
    appear.keyboardArg.configArg.keyboardLayout =
        nn::swkbd::KeyboardLayout::USA_EN_QWERTY;
    appear.keyboardArg.configArg.disableNewLine = true;
    appear.inputFormArg.hintText = u"Enter an HTTPS website address";
    appear.inputFormArg.initialText = initial_url.c_str();
    appear.inputFormArg.maxTextLength = 2048;
    if (!nn::swkbd::AppearInputForm(appear)) {
        WHBLogPrint("Could not open the Wii U software keyboard.");
        return false;
    }

    bool accepted = false;
    while (WHBProcIsRunning()) {
        VPADStatus controller{};
        VPADReadError read_error = VPAD_READ_NO_SAMPLES;
        if (VPADRead(VPAD_CHAN_0, &controller, kControllerPollCount, &read_error) <= 0) {
            if (read_error != VPAD_READ_NO_SAMPLES) {
                WHBLogPrintf("GamePad input error: %d", static_cast<int>(read_error));
            }
            continue;
        }
        VPADGetTPCalibratedPoint(VPAD_CHAN_0, &controller.tpNormal,
                                 &controller.tpNormal);

        nn::swkbd::ControllerInfo controllers{};
        controllers.vpad = &controller;
        nn::swkbd::Calc(controllers);
        if (nn::swkbd::IsNeedCalcSubThreadFont()) {
            nn::swkbd::CalcSubThreadFont();
        }
        if (nn::swkbd::IsNeedCalcSubThreadPredict()) {
            nn::swkbd::CalcSubThreadPredict();
        }

        if (nn::swkbd::IsDecideOkButton(nullptr)) {
            entered_url = utf16_to_utf8(nn::swkbd::GetInputFormString());
            accepted = true;
            break;
        }
        if (nn::swkbd::IsDecideCancelButton(nullptr)) {
            break;
        }
        render_software_keyboard();
    }

    nn::swkbd::DisappearInputForm();
    return accepted;
}

bool initialize_software_keyboard(FSClient*& fs_client, void*& keyboard_memory)
{
    FSInit();
    VPADInit();

    fs_client = static_cast<FSClient*>(MEMAllocFromDefaultHeap(sizeof(FSClient)));
    if (fs_client == nullptr) {
        WHBLogPrint("Could not allocate a software-keyboard FS client.");
        return false;
    }
    if (FSAddClient(fs_client, FS_ERROR_FLAG_NONE) != FS_STATUS_OK) {
        WHBLogPrint("Could not register the software-keyboard FS client.");
        MEMFreeToDefaultHeap(fs_client);
        fs_client = nullptr;
        return false;
    }

    const uint32_t keyboard_memory_size = nn::swkbd::GetWorkMemorySize(0);
    keyboard_memory = MEMAllocFromDefaultHeap(keyboard_memory_size);
    if (keyboard_memory == nullptr) {
        WHBLogPrint("Could not allocate software-keyboard memory.");
        FSDelClient(fs_client, FS_ERROR_FLAG_NONE);
        MEMFreeToDefaultHeap(fs_client);
        fs_client = nullptr;
        return false;
    }

    nn::swkbd::CreateArg create;
    create.regionType = nn::swkbd::RegionType::USA;
    create.workMemory = keyboard_memory;
    create.fsClient = fs_client;
    if (!nn::swkbd::Create(create)) {
        WHBLogPrint("Could not initialize the Wii U software keyboard.");
        MEMFreeToDefaultHeap(keyboard_memory);
        keyboard_memory = nullptr;
        FSDelClient(fs_client, FS_ERROR_FLAG_NONE);
        MEMFreeToDefaultHeap(fs_client);
        fs_client = nullptr;
        return false;
    }
    return true;
}

void shutdown_software_keyboard(FSClient* fs_client, void* keyboard_memory)
{
    nn::swkbd::Destroy();
    MEMFreeToDefaultHeap(keyboard_memory);
    if (fs_client != nullptr) {
        FSDelClient(fs_client, FS_ERROR_FLAG_NONE);
        MEMFreeToDefaultHeap(fs_client);
    }
    VPADShutdown();
    FSShutdown();
}

void show_page(const BrowserPage& page, long status_code)
{
    WHBLogPrintf("HTTP %ld - %s", status_code,
                 page.title.empty() ? "(untitled)" : page.title.c_str());
    WHBLogPrint("---- page text (diagnostic, not Gecko) ----");
    const std::size_t visible_size = std::min(page.text.size(), kMaximumShownBytes);
    std::size_t offset = 0;
    while (offset < visible_size) {
        const std::size_t newline = page.text.find('\n', offset);
        const std::size_t end =
            newline == std::string::npos ? visible_size : std::min(newline, visible_size);
        for (std::size_t line_offset = offset; line_offset < end; line_offset += 120) {
            const std::size_t length = std::min<std::size_t>(120, end - line_offset);
            const std::string line = page.text.substr(line_offset, length);
            WHBLogPrint(line.c_str());
        }
        offset = newline == std::string::npos || newline >= visible_size ? visible_size
                                                                          : newline + 1;
    }
    if (page.text.size() > visible_size) {
        WHBLogPrint("[Page text truncated by the platform diagnostic.]");
    }
}

bool fetch_and_show(std::string_view input, std::vector<BrowserPage>& history,
                    std::size_t& current_page, bool replace_current = false)
{
    std::string error;
    const auto url = parse_url(input, error);
    if (!url) {
        WHBLogPrintf("Address rejected: %s", error.c_str());
        return false;
    }
    if (url->scheme != "https") {
        WHBLogPrint("Firefox U only allows HTTPS in this diagnostic build.");
        return false;
    }

    WHBLogPrintf("Loading %s", url->to_string().c_str());
    const FetchResult response = fetch_page(*url);
    if (!response.ok) {
        WHBLogPrintf("HTTPS request failed: %s", response.error.c_str());
        return false;
    }

    const HtmlDocument document = extract_html_text(response.body);
    BrowserPage page{url->to_string(), document.title, document.text};
    if (replace_current && current_page < history.size()) {
        history[current_page] = std::move(page);
    } else {
        if (current_page + 1 < history.size()) {
            history.erase(history.begin() + static_cast<std::ptrdiff_t>(current_page + 1),
                          history.end());
        }
        history.push_back(std::move(page));
    }
    if (history.size() > kMaximumHistoryEntries) {
        const std::size_t overflow = history.size() - kMaximumHistoryEntries;
        history.erase(history.begin(),
                      history.begin() + static_cast<std::ptrdiff_t>(overflow));
        current_page = current_page >= overflow ? current_page - overflow : 0;
    }
    if (!replace_current || history.size() == 1) {
        current_page = history.size() - 1;
    }
    show_page(history[current_page], response.status_code);
    return true;
}

} // namespace

int run()
{
    WHBProcInit();
    if (!WHBGfxInit()) {
        WHBLogPrint("Wii U graphics initialization failed.");
        WHBProcShutdown();
        return 1;
    }
    WHBLogConsoleInit();
    WHBLogPrint("Firefox U — Wii U Gecko port bring-up");

    FSClient* fs_client = nullptr;
    void* keyboard_memory = nullptr;
    if (!initialize_software_keyboard(fs_client, keyboard_memory)) {
        WHBLogPrint("Address entry unavailable; exiting.");
        WHBLogConsoleDraw();
        WHBLogConsoleFree();
        WHBGfxShutdown();
        WHBProcShutdown();
        return 1;
    }

    std::vector<BrowserPage> history;
    std::size_t current_page = 0;
    fetch_and_show("https://github.com", history, current_page);
    WHBLogPrint("Y: address  X: reload  B: back  +: GitHub home  HOME: exit");
    WHBLogPrint("This diagnostic is not Gecko; web content is not rendered.");

    while (WHBProcIsRunning()) {
        VPADStatus controller{};
        VPADReadError read_error = VPAD_READ_NO_SAMPLES;
        if (VPADRead(VPAD_CHAN_0, &controller, kControllerPollCount, &read_error) > 0) {
            if (controller.trigger & VPAD_BUTTON_HOME) {
                break;
            }
            if (controller.trigger & VPAD_BUTTON_Y) {
                const std::string current_url =
                    history.empty() ? "https://github.com" : history[current_page].url;
                std::string entered_url;
                if (run_address_keyboard(current_url, entered_url)) {
                    fetch_and_show(entered_url, history, current_page);
                }
                WHBLogPrint("Y: address  X: reload  B: back  +: GitHub home  HOME: exit");
            } else if ((controller.trigger & VPAD_BUTTON_X) && !history.empty()) {
                const std::string url = history[current_page].url;
                fetch_and_show(url, history, current_page, true);
            } else if ((controller.trigger & VPAD_BUTTON_B) &&
                       current_page > 0 && current_page < history.size()) {
                --current_page;
                show_page(history[current_page], 200);
            } else if (controller.trigger & VPAD_BUTTON_PLUS) {
                fetch_and_show("https://github.com", history, current_page);
            }
        } else if (read_error != VPAD_READ_NO_SAMPLES) {
            WHBLogPrintf("GamePad input error: %d", static_cast<int>(read_error));
        }
        WHBLogConsoleDraw();
    }

    shutdown_software_keyboard(fs_client, keyboard_memory);
    WHBLogConsoleFree();
    WHBGfxShutdown();
    WHBProcShutdown();
    return 0;
}

} // namespace firefoxu::wiiu
