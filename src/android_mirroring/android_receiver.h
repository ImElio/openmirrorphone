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

#pragma once

#include <winsock2.h>
#include <openssl/ssl.h>
#include <array>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

class Recorder;
class AudioPlayer;
class VideoDecoder;

// Receives H.264 access units and captured app audio from the OpenMirrorPhone
// Android companion over the local network.
class AndroidReceiver {
public:
    using CanAccept = std::function<bool()>;
    using StreamEvent = std::function<void(bool)>;
    using VisibilityEvent = std::function<void(bool)>;

    AndroidReceiver(VideoDecoder &video, AudioPlayer &audio, Recorder &recorder, CanAccept can_accept, StreamEvent event,
                    VisibilityEvent visibility_event);
    ~AndroidReceiver();

    bool start();
    void stop();
    bool running() const { return running_.load(); }
    std::string address() const;
    std::string pairing_code(const std::string &ip) const;
    static constexpr unsigned short kPort = 24862;

private:
    void accept_loop();
    void handle_client(SOCKET client);

    VideoDecoder &video_;
    AudioPlayer &audio_;
    Recorder &recorder_;
    CanAccept can_accept_;
    StreamEvent event_;
    VisibilityEvent visibility_event_;
    std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> tls_{nullptr, SSL_CTX_free};
    std::array<uint8_t, 16> pairing_key_{};
    std::string certificate_fingerprint_;
    std::atomic<bool> running_{false};
    std::atomic<bool> active_stream_{false};
    std::atomic<SOCKET> listener_{INVALID_SOCKET};
    std::mutex client_mutex_;
    SOCKET client_ = INVALID_SOCKET; // Closed by the receiver thread.
    std::thread thread_;
    bool winsock_started_ = false;
};
