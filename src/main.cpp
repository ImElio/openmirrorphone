/*
 * OpenMirrorPhone, a screen mirroring receiver for Windows and its Android companion
 * Copyright (c) 2026 ImElio and contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License, version 3,
 * as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

// OpenMirrorPhone: an AirPlay screen-mirroring receiver for Windows.
// Shows an iPhone/iPad/Mac screen in a window on the PC.

#include "playback/audio_player.h"
#include "android_mirroring/android_receiver.h"
#include "android_mirroring/android_download_dialog.h"
#include "airplay/bonjour_setup.h"
#include "windows_ui/icons.h"
#include "preferences/keybinds.h"
#include "network.h"
#include "airplay/receiver.h"
#include "recording/recorder.h"
#include "win32_resources/resource.h"
#include "recording/sessions.h"
#include "preferences/settings.h"
#include "preferences/settings_dialog.h"
#include "recording/screenshot.h"
#include "windows_ui/theme.h"
#include "software_update/update_dialog.h"
#include "software_update/updater.h"
#include "software_update/distribution.h"
#include "playback/video_decoder.h"
#include "windows_ui/welcome_dialog.h"

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}
#include <SDL.h>
#include <SDL_syswm.h>
#include <SDL_ttf.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <future>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifndef OMP_VERSION
#define OMP_VERSION "0.0.0"
#endif

namespace {

Uint32 g_receiver_event = 0;
Uint32 g_update_event = 0;
Uint32 g_android_visibility_event = 0;

void fetch_releases_async() {
    std::thread([] {
        auto releases = std::make_unique<std::vector<Release>>();
        std::string error;
        if (!fetch_releases(releases.get(), &error)) return;
        SDL_Event ev{};
        ev.type = g_update_event;
        ev.user.data1 = releases.release();
        if (SDL_PushEvent(&ev) <= 0) delete static_cast<std::vector<Release> *>(ev.user.data1);
    }).detach();
}

// Release notes handed from the old version to the new one across the restart.
std::string whats_new_path() { return app_data_dir() + "\\whatsnew.txt"; }

std::string read_text_file(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

struct Ui {
    SDL_Window *window = nullptr;
    SDL_Renderer *renderer = nullptr;
    HWND hwnd = nullptr;
    UINT dpi = USER_DEFAULT_SCREEN_DPI;
    SDL_Texture *video = nullptr;
    int tex_w = 0, tex_h = 0;
    Uint32 tex_format = 0;
    TTF_Font *name_font = nullptr;  // Segoe UI Light, large
    TTF_Font *body_font = nullptr;  // Segoe UI
    bool showing_video = false;
    bool has_frame = false;
    bool android_content_hidden = false;
    AVFrame *latest_frame = nullptr; // owned by main; screenshot capture runs on the UI thread
    std::string screenshot_notice;
    Uint32 screenshot_notice_until = 0;
    SDL_Texture *gear_icon = nullptr; // settings button, created on first draw
    float bonjour_install_hover = 0.0f;
    float bonjour_manual_hover = 0.0f;
};

int dpi_pixels(const Ui &ui, int pixels) {
    return MulDiv(pixels, ui.dpi, USER_DEFAULT_SCREEN_DPI);
}

bool refresh_dpi(Ui &ui) {
    const UINT dpi = ui.hwnd ? GetDpiForWindow(ui.hwnd) : USER_DEFAULT_SCREEN_DPI;
    if (!dpi || dpi == ui.dpi) return false;
    ui.dpi = dpi;
    if (ui.name_font) TTF_SetFontSize(ui.name_font, dpi_pixels(ui, 54));
    if (ui.body_font) TTF_SetFontSize(ui.body_font, dpi_pixels(ui, 18));
    return true;
}

// Waiting screen palette: black, like a TV input waiting for a signal.
const SDL_Color kName{235, 235, 235, 255};
const SDL_Color kStatus{160, 160, 160, 255};
const SDL_Color kHint{105, 105, 105, 255};

// Draws `text` with its top edge at `y`; `align` is -1 left, 0 centre, 1 right of `x`.
int draw_text(Ui &ui, TTF_Font *font, const std::string &text, int x, int y, SDL_Color color, int align = 0) {
    if (!font || text.empty()) return 0;
    SDL_Surface *s = TTF_RenderUTF8_Blended(font, text.c_str(), color);
    if (!s) return 0;
    SDL_Texture *t = SDL_CreateTextureFromSurface(ui.renderer, s);
    int left = align < 0 ? x : align > 0 ? x - s->w : x - s->w / 2;
    SDL_Rect dst{left, y, s->w, s->h};
    SDL_RenderCopy(ui.renderer, t, nullptr, &dst);
    SDL_DestroyTexture(t);
    SDL_FreeSurface(s);
    return dst.w;
}

enum class BonjourAction { Install, Manual };

SDL_Rect bonjour_button_rect(const Ui &ui, int w, int h, BonjourAction action) {
    const int width = std::min(dpi_pixels(ui, 175), std::max(0, (w - dpi_pixels(ui, 24)) / 2));
    const int y = h / 2 + dpi_pixels(ui, 42);
    const int height = dpi_pixels(ui, 34);
    if (!github_updates_allowed()) return {w / 2 - width / 2, y, width, height};
    const int gap = dpi_pixels(ui, 4);
    const int left = action == BonjourAction::Install ? w / 2 - width - gap : w / 2 + gap;
    return {left, y, width, height};
}

bool bonjour_button_hit(Ui &ui, int x, int y, BonjourAction action) {
    int w, h, window_w, window_h;
    SDL_GetRendererOutputSize(ui.renderer, &w, &h);
    SDL_GetWindowSize(ui.window, &window_w, &window_h);
    if (window_w <= 0 || window_h <= 0) return false;
    const SDL_Point point{x * w / window_w, y * h / window_h};
    const SDL_Rect button = bonjour_button_rect(ui, w, h, action);
    return SDL_PointInRect(&point, &button);
}

void draw_idle(Ui &ui, const std::string &name, const std::string &status, bool android_enabled,
               bool needs_bonjour, bool installing_bonjour) {
    int w, h;
    SDL_GetRendererOutputSize(ui.renderer, &w, &h);
    SDL_SetRenderDrawColor(ui.renderer, 0, 0, 0, 255);
    SDL_RenderClear(ui.renderer);

    int y = h / 2 - dpi_pixels(ui, 90);
    draw_text(ui, ui.name_font, name, w / 2, y, kName);
    draw_text(ui, ui.body_font, installing_bonjour ? "Downloading or installing Bonjour..." : status,
              w / 2, y + dpi_pixels(ui, 86), kStatus);
    if (needs_bonjour) {
        for (auto action : {BonjourAction::Install, BonjourAction::Manual}) {
            const bool install = action == BonjourAction::Install;
            if (install && !github_updates_allowed()) continue;
            SDL_Rect rect = bonjour_button_rect(ui, w, h, action);
            const float hover = install ? ui.bonjour_install_hover : ui.bonjour_manual_hover;
            const int base = install && !installing_bonjour ? 83 : 44;
            const Uint8 shade = static_cast<Uint8>(base + std::lround(40.0f * hover));
            SDL_SetRenderDrawColor(ui.renderer, shade, shade, shade, 255);
            SDL_RenderFillRect(ui.renderer, &rect);
            draw_text(ui, ui.body_font, install ? "Install Bonjour" : "Download manually",
                      rect.x + rect.w / 2, rect.y + dpi_pixels(ui, 6), install && installing_bonjour ? kStatus : kName);
        }
    } else {
        draw_text(ui, ui.body_font, "On your iPhone or iPad, open Control Center, tap Screen Mirroring",
                  w / 2, y + dpi_pixels(ui, 132), kHint);
        draw_text(ui, ui.body_font, u8"and choose \u201c" + name + u8"\u201d.", w / 2, y + dpi_pixels(ui, 158), kHint);
    }
    if (android_enabled) {
        draw_text(ui, ui.body_font, "Android: scan the pairing QR in Settings > Android.",
                  w / 2, y + dpi_pixels(ui, 194), kHint);
    }
}

bool upload_frame(Ui &ui, const AVFrame *f) {
    Uint32 fmt;
    switch (f->format) {
    case AV_PIX_FMT_YUV420P:
    case AV_PIX_FMT_YUVJ420P: fmt = SDL_PIXELFORMAT_IYUV; break;
    case AV_PIX_FMT_NV12: fmt = SDL_PIXELFORMAT_NV12; break;
    default: {
        static bool warned = false;
        if (!warned) std::fprintf(stderr, "[video] unsupported pixel format %d\n", f->format);
        warned = true;
        return false;
    }
    }
    if (!ui.video || ui.tex_w != f->width || ui.tex_h != f->height || ui.tex_format != fmt) {
        if (ui.video) SDL_DestroyTexture(ui.video);
        ui.video = SDL_CreateTexture(ui.renderer, fmt, SDL_TEXTUREACCESS_STREAMING, f->width, f->height);
        ui.tex_w = f->width;
        ui.tex_h = f->height;
        ui.tex_format = fmt;
        std::fprintf(stderr, "[video] %dx%d\n", f->width, f->height);
    }
    if (fmt == SDL_PIXELFORMAT_IYUV) {
        SDL_UpdateYUVTexture(ui.video, nullptr, f->data[0], f->linesize[0], f->data[1], f->linesize[1], f->data[2],
                             f->linesize[2]);
    } else {
        SDL_UpdateNVTexture(ui.video, nullptr, f->data[0], f->linesize[0], f->data[1], f->linesize[1]);
    }
    return true;
}

void draw_video(Ui &ui) {
    int w, h;
    SDL_GetRendererOutputSize(ui.renderer, &w, &h);
    SDL_SetRenderDrawColor(ui.renderer, 0, 0, 0, 255);
    SDL_RenderClear(ui.renderer);
    if (ui.video && ui.tex_w > 0 && ui.tex_h > 0) {
        // Letterbox: fit the phone screen inside the window, keeping its aspect ratio.
        double scale = std::min(static_cast<double>(w) / ui.tex_w, static_cast<double>(h) / ui.tex_h);
        int dw = static_cast<int>(ui.tex_w * scale), dh = static_cast<int>(ui.tex_h * scale);
        SDL_Rect dst{(w - dw) / 2, (h - dh) / 2, dw, dh};
        SDL_RenderCopy(ui.renderer, ui.video, nullptr, &dst);
    }
    if (ui.android_content_hidden) {
        const int panel_w = std::min(w, dpi_pixels(ui, 520));
        const int panel_h = dpi_pixels(ui, 100);
        SDL_Rect panel{(w - panel_w) / 2, (h - panel_h) / 2, panel_w, panel_h};
        SDL_SetRenderDrawBlendMode(ui.renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ui.renderer, 18, 22, 30, 235);
        SDL_RenderFillRect(ui.renderer, &panel);
        draw_text(ui, ui.body_font, "The shared app is not visible", w / 2, panel.y + dpi_pixels(ui, 23),
                  SDL_Color{245, 245, 245, 255});
        draw_text(ui, ui.body_font, "Open the app you selected on Android to resume mirroring.", w / 2,
                  panel.y + dpi_pixels(ui, 55), SDL_Color{190, 195, 205, 255});
    }
}

void draw_screenshot_notice(Ui &ui) {
    if (ui.screenshot_notice.empty() || SDL_TICKS_PASSED(SDL_GetTicks(), ui.screenshot_notice_until)) return;
    int w, h, tw = 0, th = 0;
    SDL_GetRendererOutputSize(ui.renderer, &w, &h);
    if (!ui.body_font || TTF_SizeUTF8(ui.body_font, ui.screenshot_notice.c_str(), &tw, &th) != 0) return;
    const int padding = dpi_pixels(ui, 36);
    SDL_Rect panel{(w - tw - padding) / 2, h - th - dpi_pixels(ui, 40), tw + padding, th + dpi_pixels(ui, 20)};
    SDL_SetRenderDrawBlendMode(ui.renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ui.renderer, 32, 32, 32, 225);
    SDL_RenderFillRect(ui.renderer, &panel);
    draw_text(ui, ui.body_font, ui.screenshot_notice, w / 2, panel.y + dpi_pixels(ui, 10), SDL_Color{255, 255, 255, 255});
}

// "REC" badge in the top-left corner: a red dot and the recorded time, or a
// grey dot while the recorder waits for the sender's next keyframe.
void draw_rec(Ui &ui, const Recorder &rec) {
    Recorder::State state = rec.state();
    if (state == Recorder::State::Off) return;
    std::string label = "REC";
    if (state == Recorder::State::Recording) {
        int s = static_cast<int>(rec.seconds());
        char time[16];
        std::snprintf(time, sizeof time, " %02d:%02d", s / 60, s % 60);
        label += time;
    }
    int tw = 0, th = dpi_pixels(ui, 20);
    if (ui.body_font) TTF_SizeUTF8(ui.body_font, label.c_str(), &tw, &th);
    const int pad = dpi_pixels(ui, 8), dot = dpi_pixels(ui, 12);
    const int x = dpi_pixels(ui, 16), y = dpi_pixels(ui, 16);
    SDL_Rect bg{x, y, pad + dot + pad + tw + pad, th + pad};
    SDL_SetRenderDrawBlendMode(ui.renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ui.renderer, 0, 0, 0, 160);
    SDL_RenderFillRect(ui.renderer, &bg);
    if (state == Recorder::State::Recording) SDL_SetRenderDrawColor(ui.renderer, 235, 50, 50, 255);
    else SDL_SetRenderDrawColor(ui.renderer, 150, 150, 160, 255);
    int cx = x + pad + dot / 2, cy = y + bg.h / 2, r = dot / 2;
    for (int dy = -r; dy <= r; ++dy) {
        int dx = static_cast<int>(SDL_sqrt(static_cast<double>(r * r - dy * dy)));
        SDL_RenderDrawLine(ui.renderer, cx - dx, cy + dy, cx + dx, cy + dy);
    }
    draw_text(ui, ui.body_font, label, x + pad + dot + pad, y + pad / 2, SDL_Color{255, 255, 255, 255}, -1);
}

// %USERPROFILE%\Videos\OpenMirrorPhone\<date-time>.mp4
std::string recording_path() {
    std::time_t now = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H-%M-%S", std::localtime(&now));
    return recordings_dir() + "\\" + stamp + ".mp4";
}

void toggle_fullscreen(Ui &ui) {
    bool fs = SDL_GetWindowFlags(ui.window) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    SDL_SetWindowFullscreen(ui.window, fs ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
}

TTF_Font *open_system_font(const char *file, int size) {
    std::string path = std::string(SDL_getenv("WINDIR") ? SDL_getenv("WINDIR") : "C:\\Windows") + "\\Fonts\\" + file;
    return TTF_OpenFont(path.c_str(), size);
}

void set_title(Ui &ui, const std::string &name) {
    SDL_SetWindowTitle(ui.window, ("OpenMirrorPhone - " + name).c_str());
}

bool set_always_on_top(Ui &ui, bool enabled) {
    if (!ui.hwnd || !SetWindowPos(ui.hwnd, enabled ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                                  SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)) {
        return false;
    }
    return true;
}

void draw_settings_button(Ui &ui) {
    int w, h, window_w, window_h;
    SDL_GetRendererOutputSize(ui.renderer, &w, &h);
    SDL_GetWindowSize(ui.window, &window_w, &window_h);
    const float sx = static_cast<float>(w) / window_w;
    const float sy = static_cast<float>(h) / window_h;
    const int size = static_cast<int>(42 * std::min(sx, sy));
    const int margin = static_cast<int>(8 * sx);
    const int left = w - size - margin;
    const int top = static_cast<int>(8 * sy);
    const int cx = left + size / 2;
    const int cy = top + size / 2;

    // The pixel-art gear, doubled with nearest-neighbour scaling so it stays crisp.
    if (!ui.gear_icon) {
        ui.gear_icon = SDL_CreateTexture(ui.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, kIconSize,
                                         kIconSize);
        SDL_UpdateTexture(ui.gear_icon, nullptr, icon_rgba(Icon::Gear), kIconSize * 4);
        SDL_SetTextureBlendMode(ui.gear_icon, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(ui.gear_icon, SDL_ScaleModeNearest);
    }
    const int icon = static_cast<int>(kIconSize * 1.5f * std::min(sx, sy));
    SDL_Rect dst{cx - icon / 2, cy - icon / 2, icon, icon};
    SDL_RenderCopy(ui.renderer, ui.gear_icon, nullptr, &dst);
}

bool settings_button_hit(Ui &ui, int x, int y) {
    int w, h;
    SDL_GetWindowSize(ui.window, &w, &h);
    // Keep the same centre as the rendered icon, with a generous invisible
    // hit area around it so the small pixel-art gear is easy to click.
    return x >= w - 58 && x < w && y >= 0 && y < 58;
}

void print_usage() {
    std::printf("Usage: OpenMirrorPhone [-n NAME] [-fs] [-d]\n"
                "  -n NAME   name shown on the iPhone for this run only (default: the name\n"
                "            set in Settings, or the computer name)\n"
                "  -fs       start in full screen\n"
                "  -d        verbose AirPlay protocol log\n");
}

} // namespace

int main(int argc, char **argv) {
    const bool github_updates = github_updates_allowed();
    std::string name = load_receiver_name();
    if (name.empty()) name = clean_receiver_name(computer_name());
    bool start_fullscreen = false;
    bool debug_log = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "-n") && i + 1 < argc) {
            std::string n = clean_receiver_name(argv[++i]);
            if (!n.empty()) name = n;
        } else if (!std::strcmp(argv[i], "--after-update") && i + 1 < argc) {
            // Started by the updater: let the old version quit before advertising.
            const auto pid = std::strtoul(argv[++i], nullptr, 10);
            if (github_updates) wait_for_previous_instance(pid);
        } else if (!std::strcmp(argv[i], "-fs")) {
            start_fullscreen = true;
        } else if (!std::strcmp(argv[i], "-d")) {
            debug_log = true;
        } else {
            print_usage();
            return 1;
        }
    }
    remove_old_update_files();

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_SCALING, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    TTF_Init();
    g_receiver_event = SDL_RegisterEvents(1);
    g_update_event = SDL_RegisterEvents(1);
    g_android_visibility_event = SDL_RegisterEvents(1);

    Ui ui;
    SDL_Rect usable{};
    const bool has_usable_bounds = SDL_GetDisplayUsableBounds(0, &usable) == 0;
    const int initial_w = has_usable_bounds ? std::min(1024, usable.w) : 1024;
    const int initial_h = has_usable_bounds ? std::clamp(usable.h - 40, 1, 640) : 640;
    ui.window = SDL_CreateWindow("OpenMirrorPhone", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, initial_w, initial_h,
                                 SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    ui.renderer = SDL_CreateRenderer(ui.window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ui.window || !ui.renderer) {
        std::fprintf(stderr, "Cannot create window: %s\n", SDL_GetError());
        return 1;
    }
    set_title(ui, name);
    ui.name_font = open_system_font("segoeuil.ttf", 54);
    ui.body_font = open_system_font("segoeui.ttf", 18);
    SDL_StopTextInput(); // SDL2 starts with text input on; nothing here needs it

    SDL_SysWMinfo wm;
    SDL_VERSION(&wm.version);
    if (SDL_GetWindowWMInfo(ui.window, &wm)) {
        ui.hwnd = wm.info.win.window;
        refresh_dpi(ui);
        apply_theme(ui.hwnd); // dark title bar when the dark theme is on
    }
    bool always_on_top = load_setting("always_on_top") == "1";
    if (always_on_top && !set_always_on_top(ui, true)) always_on_top = false;
    if (start_fullscreen) toggle_fullscreen(ui);

    VideoDecoder video;
    AudioPlayer audio;
    audio.open_device();
    const std::string saved_audio_device = load_setting("audio_output");
    if (!saved_audio_device.empty() && !audio.set_output_device(saved_audio_device))
        save_setting("audio_output", ""); // the saved device may have been removed
    Recorder recorder;
    SessionLog sessions;

    Receiver receiver(video, audio, recorder, [](Receiver::Event e) {
        SDL_Event ev{};
        ev.type = g_receiver_event;
        ev.user.code = static_cast<int>(e);
        SDL_PushEvent(&ev);
    });

    receiver.set_debug_log(debug_log);
    AndroidReceiver android_receiver(video, audio, recorder,
                                     [&] { return receiver.connections() == 0 && !receiver.android_streaming(); },
                                     [&](bool connected) {
                                         receiver.set_android_streaming(connected);
                                         if (connected) receiver.set_client("Android device", "Android");
                                         SDL_Event ev{};
                                         ev.type = g_receiver_event;
                                         ev.user.code = static_cast<int>(connected ? Receiver::Event::VideoStarted
                                                                                  : Receiver::Event::VideoStopped);
                                         SDL_PushEvent(&ev);
                                     },
                                     [&](bool visible) {
                                         SDL_Event ev{};
                                         ev.type = g_android_visibility_event;
                                         ev.user.code = visible ? 1 : 0;
                                         SDL_PushEvent(&ev);
                                     });
    if (load_setting("android_support") == "1" && !android_receiver.start()) {
        std::fprintf(stderr, "[android] Android support was enabled but the receiver could not start.\n");
    }
    const std::string kWaiting = u8"Waiting for a device\u2026";
    const std::string kNoBonjour = "Cannot start: the Apple Bonjour service is required";
    std::string status = kWaiting;
    const std::string receiver_mac = find_mac_address();
    const std::string receiver_key = app_data_dir() + "\\airplay.pem";
    const std::string kAirPlayFailed = "Could not start the AirPlay receiver";
    if (!receiver.start(name, receiver_mac, receiver_key)) status = kAirPlayFailed;
    std::future<std::string> bonjour_install;
    auto start_bonjour_install = [&] {
        if (bonjour_install.valid()) return;
        std::packaged_task<std::string()> task(install_bonjour);
        bonjour_install = task.get_future();
        std::thread(std::move(task)).detach();
    };

    KeybindSet keybinds = load_keybinds();

    bool dirty = true;
    std::string pending_recording; // started before the session it belongs to

    auto end_session = [&] {
        recorder.stop();
        sessions.end();
        pending_recording.clear();
    };
    auto toggle_recording = [&] {
        if (recorder.state() == Recorder::State::Off) {
            std::string path = recording_path();
            recorder.start(path);
            if (sessions.active()) sessions.add_recording(path);
            else pending_recording = path;
        } else {
            recorder.stop();
        }
        dirty = true;
    };
    bool running = true;
    auto open_settings = [&] {
        SettingsHost host;
        host.keybinds = keybinds;
        host.set_keybinds = [&](const KeybindSet &updated) {
            keybinds = updated;
            save_keybinds(keybinds);
            return true;
        };
        host.current_name = [&] { return name; };
        host.apply_name = [&](const std::string &new_name) {
            const std::string previous_name = name;
            end_session();
            ui.showing_video = false;
            ui.has_frame = false;
            if (!receiver.rename(new_name)) {
                // Do not leave the title/settings claiming a name Bonjour failed
                // to advertise. Clean up a partial start and restore the old name.
                receiver.stop();
                name = previous_name;
                set_title(ui, name);
                bool restored = receiver.start(name, receiver_mac, receiver_key);
                status = restored ? kWaiting : kAirPlayFailed;
                return false;
            }
            name = new_name;
            save_receiver_name(name);
            set_title(ui, name);
            status = kWaiting;
            return true;
        };
        host.recording = [&] { return recorder.state() != Recorder::State::Off; };
        host.always_on_top = [&] { return always_on_top; };
        host.set_always_on_top = [&](bool enabled) {
            if (!set_always_on_top(ui, enabled)) return false;
            always_on_top = enabled;
            save_setting("always_on_top", enabled ? "1" : "0");
            return true;
        };
        host.toggle_fullscreen = [&] {
            toggle_fullscreen(ui);
            dirty = true;
        };
        host.toggle_recording = [&] { toggle_recording(); };
        host.open_recordings_folder = [&] { shell_open(recordings_dir()); };
        host.audio_output_devices = [&] { return audio.output_devices(); };
        host.audio_output_device = [&] { return audio.output_device(); };
        host.set_audio_output_device = [&](const std::string &device) {
            if (!audio.set_output_device(device)) return false;
            save_setting("audio_output", device);
            return true;
        };
        host.android_support_enabled = [&] { return android_receiver.running(); };
        host.android_pairing_code = [&](const std::string &ip) { return android_receiver.pairing_code(ip); };
        host.set_android_support_enabled = [&](bool enabled) {
            if (enabled) {
                if (!android_receiver.start()) return false;
            } else {
                android_receiver.stop();
            }
            save_setting("android_support", enabled ? "1" : "0");
            return true;
        };
        host.take_screenshot = [&] {
            if (!ui.has_frame || !ui.latest_frame) return std::string("Start mirroring before taking a screenshot.");
            std::string result;
            if (save_screenshot_png(ui.latest_frame, &result)) {
                ui.screenshot_notice = "Screenshot saved";
                ui.screenshot_notice_until = SDL_GetTicks() + 3500;
                dirty = true;
                return std::string("Screenshot saved to:\n") + result;
            }
            return result;
        };
        host.theme_changed = [&] { apply_theme(ui.hwnd); };
        host.exit_app = [&] { running = false; };
        host.sessions = &sessions;
        show_settings_dialog(ui.hwnd, host);
        dirty = true;
    };

    // --- Updates -------------------------------------------------------------
    // What's New: if this version differs from the one that ran last, show what
    // changed. The updater leaves the notes in whatsnew.txt; after a manual update
    // (new zip unpacked by hand) they are fetched from GitHub instead.
    const bool auto_update = github_updates && load_setting("auto_update") != "0";
    std::string whats_new;            // shown once the window is idle
    std::string whats_new_since;      // waiting for the release list to build it
    if (github_updates) {
        const std::string last_version = load_setting("last_version");
        if (last_version != OMP_VERSION) {
            whats_new = read_text_file(whats_new_path());
            if (!whats_new.empty() || last_version.empty()) save_setting("last_version", OMP_VERSION);
            else whats_new_since = last_version;
        }
        std::remove(whats_new_path().c_str());
    }
    bool show_welcome = load_setting("welcome_shown") != "1"; // first launch ever

    Release offered;     // newer release to offer once the window is idle
    std::string offered_notes;
    if (auto_update || !whats_new_since.empty()) fetch_releases_async();
    std::future<AndroidDownload> android_lookup;
    if (load_setting("android_support") == "1") android_lookup = find_android_download_async();
    AndroidDownload android_offer;

    auto newest_update = [](const std::vector<Release> &releases) -> const Release * {
        for (const Release &r : releases) { // newest first
            if (compare_versions(r.version, OMP_VERSION) > 0 && !r.zip_url.empty()) return &r;
        }
        return nullptr;
    };
    auto on_releases = [&](const std::vector<Release> &releases) {
        if (!whats_new_since.empty()) {
            whats_new = notes_between(releases, whats_new_since, OMP_VERSION);
            whats_new_since.clear();
            save_setting("last_version", OMP_VERSION);
        }
        if (!auto_update) return;
        const Release *update = newest_update(releases);
        if (update && load_setting("skip_version") != update->version) {
            offered = *update;
            offered_notes = notes_between(releases, OMP_VERSION, update->version);
        }
    };
    // Dialogs about updates wait until nobody is mirroring.
    auto show_pending_update_dialogs = [&] {
        if (ui.showing_video) return;
        if (show_welcome) {
            show_welcome = false;
            save_setting("welcome_shown", "1");
            show_welcome_dialog(ui.hwnd);
            dirty = true;
        }
        if (!whats_new.empty()) {
            std::string notes = whats_new;
            whats_new.clear();
            show_whats_new_dialog(ui.hwnd, std::string("OpenMirrorPhone has been updated to version ") + OMP_VERSION + ".",
                                  notes);
            dirty = true;
        }
        if (!offered.version.empty()) {
            Release r = offered;
            offered = Release{};
            switch (show_update_dialog(ui.hwnd, r.version, offered_notes, r.zip_url)) {
            case UpdateChoice::Skip: save_setting("skip_version", r.version); break;
            case UpdateChoice::Installed: {
                std::ofstream(whats_new_path(), std::ios::binary) << offered_notes;
                running = false; // the new version is starting and waits for us to exit
                break;
            }
            case UpdateChoice::Later: break;
            }
            dirty = true;
        }
        if (running && !android_offer.url.empty()) {
            save_setting("android_release_notified", android_offer.version);
            show_android_update_dialog(ui.hwnd, std::move(android_offer));
            android_offer = {};
            dirty = true;
        }
    };

    AVFrame *frame = av_frame_alloc();
    SDL_Cursor *bonjour_hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);
    bool bonjour_hand_active = false;
    Uint32 last_hover_tick = SDL_GetTicks();
    int shown_rec_second = -1;
    while (running) {
        SDL_Event e;
        // Wake up often enough to pick up decoded frames promptly (~250 Hz).
        if (SDL_WaitEventTimeout(&e, 4)) {
            do {
                if (e.type == SDL_QUIT) {
                    running = false;
                } else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                    if (keybind_matches(keybinds[static_cast<size_t>(KeybindAction::Fullscreen)],
                                        e.key.keysym.scancode, e.key.keysym.mod)) toggle_fullscreen(ui);
                    else if (keybind_matches(keybinds[static_cast<size_t>(KeybindAction::Recording)],
                                             e.key.keysym.scancode, e.key.keysym.mod)) toggle_recording();
                    else if (keybind_matches(keybinds[static_cast<size_t>(KeybindAction::Screenshot)],
                                             e.key.keysym.scancode, e.key.keysym.mod)) {
                        std::string result;
                        if (ui.has_frame && ui.latest_frame && save_screenshot_png(ui.latest_frame, &result)) {
                            ui.screenshot_notice = "Screenshot saved";
                            ui.screenshot_notice_until = SDL_GetTicks() + 3500;
                        } else {
                            ui.screenshot_notice = ui.has_frame ? result : "Start mirroring before taking a screenshot";
                            ui.screenshot_notice_until = SDL_GetTicks() + 3500;
                        }
                        dirty = true;
                    } else if (keybind_matches(keybinds[static_cast<size_t>(KeybindAction::Settings)],
                                               e.key.keysym.scancode, e.key.keysym.mod)) open_settings();
                    else if (keybind_matches(keybinds[static_cast<size_t>(KeybindAction::ExitFullscreen)],
                                             e.key.keysym.scancode, e.key.keysym.mod) &&
                             (SDL_GetWindowFlags(ui.window) & SDL_WINDOW_FULLSCREEN_DESKTOP))
                        toggle_fullscreen(ui);
                } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT && !ui.showing_video &&
                           github_updates && receiver.bonjour_unavailable() &&
                           bonjour_button_hit(ui, e.button.x, e.button.y, BonjourAction::Install)) {
                    start_bonjour_install();
                    dirty = true;
                } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT && !ui.showing_video &&
                           receiver.bonjour_unavailable() &&
                           bonjour_button_hit(ui, e.button.x, e.button.y, BonjourAction::Manual)) {
                    shell_open(kBonjourSupportPage);
                } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT &&
                           settings_button_hit(ui, e.button.x, e.button.y)) {
                    open_settings();
                    dirty = true;
                } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT &&
                           e.button.clicks == 2) {
                    toggle_fullscreen(ui);
                } else if (e.type == SDL_WINDOWEVENT) {
                    dirty = true;
                } else if (e.type == g_receiver_event) {
                    switch (static_cast<Receiver::Event>(e.user.code)) {
                    case Receiver::Event::ClientConnected: status = "Device connected"; break;
                    case Receiver::Event::VideoStarted: {
                        std::string device, model;
                        receiver.client(&device, &model);
                        sessions.begin(device, model);
                        if (!pending_recording.empty() && recorder.state() != Recorder::State::Off)
                            sessions.add_recording(pending_recording);
                        pending_recording.clear();
                        ui.showing_video = true;
                        ui.has_frame = false;
                        ui.android_content_hidden = false;
                        break;
                    }
                    case Receiver::Event::VideoStopped:
                    case Receiver::Event::ClientDisconnected:
                        end_session();
                        ui.showing_video = false;
                        ui.has_frame = false;
                        ui.android_content_hidden = false;
                        status = kWaiting;
                        break;
                    case Receiver::Event::ConnectionLost:
                        end_session();
                        ui.showing_video = false;
                        ui.has_frame = false;
                        ui.android_content_hidden = false;
                        status = receiver.restart_after_reset() ? u8"Connection lost, waiting\u2026" : kAirPlayFailed;
                        break;
                    }
                    dirty = true;
                } else if (e.type == g_update_event) {
                    const std::unique_ptr<std::vector<Release>> releases(
                        static_cast<std::vector<Release> *>(e.user.data1));
                    on_releases(*releases);
                    dirty = true;
                } else if (e.type == g_android_visibility_event) {
                    ui.android_content_hidden = e.user.code == 0;
                    dirty = true;
                }
            } while (SDL_PollEvent(&e));
        }

        if (bonjour_install.valid() &&
            bonjour_install.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            std::string error = bonjour_install.get();
            if (error.empty() && receiver.bonjour_unavailable()) {
                receiver.stop();
                if (receiver.start(name, receiver_mac, receiver_key)) status = kWaiting;
                else {
                    status = kAirPlayFailed;
                    error = "AirPlay could not start after installation. Restart OpenMirrorPhone and try again.";
                }
            }
            if (!error.empty())
                MessageBoxW(ui.hwnd, to_wide(error).c_str(), L"Bonjour setup", MB_ICONWARNING);
            dirty = true;
        }
        if (video.take_frame(frame) && upload_frame(ui, frame)) {
            ui.showing_video = true;
            ui.has_frame = true;
            ui.latest_frame = frame;
            dirty = true;
        }
        if (!ui.screenshot_notice.empty() && SDL_TICKS_PASSED(SDL_GetTicks(), ui.screenshot_notice_until)) {
            ui.screenshot_notice.clear();
            dirty = true;
        }
        const Uint32 now = SDL_GetTicks();
        const float hover_step = std::min(1.0f, (now - last_hover_tick) / 140.0f);
        last_hover_tick = now;
        int mouse_x, mouse_y;
        SDL_GetMouseState(&mouse_x, &mouse_y);
        const bool buttons_visible = !ui.showing_video && receiver.bonjour_unavailable();
        const bool pointer_in_window = buttons_visible && SDL_GetMouseFocus() == ui.window;
        const bool install_hovered = pointer_in_window && github_updates && !bonjour_install.valid() &&
                                     bonjour_button_hit(ui, mouse_x, mouse_y, BonjourAction::Install);
        const bool manual_hovered = pointer_in_window &&
                                    bonjour_button_hit(ui, mouse_x, mouse_y, BonjourAction::Manual);
        auto animate_hover = [&](float &value, bool hovered) {
            const float next = buttons_visible
                ? std::clamp(value + (hovered ? hover_step : -hover_step), 0.0f, 1.0f)
                : 0.0f;
            dirty |= next != value;
            value = next;
        };
        animate_hover(ui.bonjour_install_hover, install_hovered);
        animate_hover(ui.bonjour_manual_hover, manual_hovered);
        const bool show_hand = install_hovered || manual_hovered;
        if (bonjour_hand && show_hand != bonjour_hand_active) {
            SDL_SetCursor(show_hand ? bonjour_hand : SDL_GetDefaultCursor());
            bonjour_hand_active = show_hand;
        }
        // Keep the REC clock ticking even when the mirrored screen is still.
        int rec_second = recorder.state() == Recorder::State::Recording ? static_cast<int>(recorder.seconds()) : -1;
        if (rec_second != shown_rec_second) {
            shown_rec_second = rec_second;
            dirty = true;
        }
        if (dirty) {
            refresh_dpi(ui);
            if (ui.showing_video) draw_video(ui);
            else draw_idle(ui, name, receiver.bonjour_unavailable() ? kNoBonjour : status,
                           android_receiver.running(), receiver.bonjour_unavailable(),
                           bonjour_install.valid());
            draw_rec(ui, recorder);
            draw_settings_button(ui);
            draw_screenshot_notice(ui);
            SDL_RenderPresent(ui.renderer);
            dirty = false;
        }
        if (android_lookup.valid() &&
            android_lookup.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto release = android_lookup.get();
            auto last_notified = load_setting("android_release_notified");
            if (last_notified.empty()) last_notified = "0.1.0";
            if (!release.url.empty() && compare_versions(release.version, last_notified) > 0) {
                android_offer = std::move(release);
            }
        }
        if (show_welcome || !whats_new.empty() || !offered.version.empty() || !android_offer.url.empty())
            show_pending_update_dialogs();
    }

    if (bonjour_hand_active) SDL_SetCursor(SDL_GetDefaultCursor());
    if (bonjour_hand) SDL_FreeCursor(bonjour_hand);
    end_session();
    android_receiver.stop();
    receiver.stop();
    av_frame_free(&frame);
    if (ui.video) SDL_DestroyTexture(ui.video);
    if (ui.gear_icon) SDL_DestroyTexture(ui.gear_icon);
    for (TTF_Font *f : {ui.name_font, ui.body_font}) {
        if (f) TTF_CloseFont(f);
    }
    TTF_Quit();
    SDL_DestroyRenderer(ui.renderer);
    SDL_DestroyWindow(ui.window);
    SDL_Quit();
    return 0;
}
