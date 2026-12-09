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

#include "android_receiver.h"

#include "playback/audio_player.h"
#include "network.h"
#include "recording/recorder.h"
#include "playback/video_decoder.h"

#include <openssl/err.h>
#include <openssl/rand.h>

#include <array>
#include <chrono>
#include <cstdio>
#include <vector>

namespace {
constexpr uint32_t kMagic = 0x4F4D5048; // OMPH
constexpr uint32_t kSecureVersion = 3;
constexpr uint32_t kMaxPacketBytes = 12u * 1024u * 1024u;
constexpr uint32_t kMaxAudioPacketBytes = 64u * 1024u;
constexpr uint8_t kVideoPacket = 1;
constexpr uint8_t kAudioPacket = 2;
constexpr uint8_t kVisibilityPacket = 3;

using Clock = std::chrono::steady_clock;
using TlsContext = std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)>;

std::string hex(const uint8_t *bytes, size_t size) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(size * 2);
    for (size_t i = 0; i < size; ++i) {
        result += digits[bytes[i] >> 4];
        result += digits[bytes[i] & 15];
    }
    return result;
}

TlsContext make_tls_context(std::string &fingerprint) {
    TlsContext ctx(SSL_CTX_new(TLS_server_method()), SSL_CTX_free);
    if (!ctx || SSL_CTX_set_min_proto_version(ctx.get(), TLS1_3_VERSION) != 1)
        return {nullptr, SSL_CTX_free};
    SSL_CTX_set_session_cache_mode(ctx.get(), SSL_SESS_CACHE_OFF);
    SSL_CTX_set_num_tickets(ctx.get(), 0);

    std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> generator(
        EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr), EVP_PKEY_CTX_free);
    EVP_PKEY *generated = nullptr;
    if (!generator || EVP_PKEY_keygen_init(generator.get()) != 1 ||
        EVP_PKEY_CTX_set_ec_paramgen_curve_nid(generator.get(), NID_X9_62_prime256v1) != 1 ||
        EVP_PKEY_keygen(generator.get(), &generated) != 1)
        return {nullptr, SSL_CTX_free};
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(generated, EVP_PKEY_free);
    std::unique_ptr<X509, decltype(&X509_free)> cert(X509_new(), X509_free);
    if (!cert || X509_set_version(cert.get(), 2) != 1 ||
        ASN1_INTEGER_set(X509_get_serialNumber(cert.get()), 1) != 1 ||
        !X509_gmtime_adj(X509_getm_notBefore(cert.get()), -86400) ||
        !X509_gmtime_adj(X509_getm_notAfter(cert.get()), 31536000) ||
        X509_set_pubkey(cert.get(), key.get()) != 1)
        return {nullptr, SSL_CTX_free};
    auto *name = X509_get_subject_name(cert.get());
    if (!name || X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
            reinterpret_cast<const unsigned char *>("OpenMirrorPhone Android Receiver"), -1, -1, 0) != 1 ||
        X509_set_issuer_name(cert.get(), name) != 1 ||
        X509_sign(cert.get(), key.get(), EVP_sha256()) <= 0 ||
        SSL_CTX_use_certificate(ctx.get(), cert.get()) != 1 ||
        SSL_CTX_use_PrivateKey(ctx.get(), key.get()) != 1)
        return {nullptr, SSL_CTX_free};
    std::array<uint8_t, 32> digest{};
    unsigned size = 0;
    if (X509_digest(cert.get(), EVP_sha256(), digest.data(), &size) != 1 || size != digest.size())
        return {nullptr, SSL_CTX_free};
    fingerprint = hex(digest.data(), digest.size());
    return ctx;
}

bool wait_for_tls(SSL *tls, int result, SOCKET socket) {
    const int error = SSL_get_error(tls, result);
    if (error != SSL_ERROR_WANT_READ && error != SSL_ERROR_WANT_WRITE) return false;
    fd_set ready;
    FD_ZERO(&ready);
    FD_SET(socket, &ready);
    // Keep handshake and reads interruptible when Android support is disabled.
    timeval timeout{0, 200000};
    return select(0, error == SSL_ERROR_WANT_READ ? &ready : nullptr,
                  error == SSL_ERROR_WANT_WRITE ? &ready : nullptr, nullptr, &timeout) != SOCKET_ERROR;
}

bool recv_exact(SSL *tls, SOCKET socket, uint8_t *data, size_t size, const std::atomic<bool> &running,
                Clock::time_point deadline = Clock::time_point::max()) {
    size_t done = 0;
    while (running && done < size && Clock::now() < deadline) {
        size_t count = 0;
        ERR_clear_error();
        const int result = SSL_read_ex(tls, data + done, size - done, &count);
        if (result != 1 && !wait_for_tls(tls, result, socket)) {
            return false;
        }
        done += count;
    }
    return done == size;
}

uint32_t read_be32(const uint8_t *p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}
} // namespace

AndroidReceiver::AndroidReceiver(VideoDecoder &video, AudioPlayer &audio, Recorder &recorder, CanAccept can_accept,
                                 StreamEvent event, VisibilityEvent visibility_event)
    : video_(video), audio_(audio), recorder_(recorder), can_accept_(std::move(can_accept)),
      event_(std::move(event)), visibility_event_(std::move(visibility_event)) {}

AndroidReceiver::~AndroidReceiver() { stop(); }

bool AndroidReceiver::start() {
    if (running_) return true;
    auto tls = make_tls_context(certificate_fingerprint_);
    if (!tls || RAND_bytes(pairing_key_.data(), static_cast<int>(pairing_key_.size())) != 1) {
        std::fprintf(stderr, "[android] could not initialize secure pairing\n");
        return false;
    }
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return false;
    winsock_started_ = true;

    SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == INVALID_SOCKET) {
        WSACleanup();
        winsock_started_ = false;
        return false;
    }
    BOOL reuse = TRUE;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&reuse), sizeof reuse);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(kPort);
    if (bind(server, reinterpret_cast<sockaddr *>(&addr), sizeof addr) == SOCKET_ERROR || listen(server, 1) == SOCKET_ERROR) {
        std::fprintf(stderr, "[android] cannot listen on TCP port %u (error %d)\n", kPort, WSAGetLastError());
        closesocket(server);
        WSACleanup();
        winsock_started_ = false;
        return false;
    }

    tls_ = std::move(tls);
    listener_ = server;
    running_ = true;
    thread_ = std::thread(&AndroidReceiver::accept_loop, this);
    std::fprintf(stderr, "[android] receiver listening at %s:%u\n", address().c_str(), kPort);
    return true;
}

void AndroidReceiver::stop() {
    if (!running_.exchange(false)) return;
    {
        std::lock_guard<std::mutex> lock(client_mutex_);
        if (client_ != INVALID_SOCKET) shutdown(client_, SD_BOTH);
    }
    SOCKET server = listener_.exchange(INVALID_SOCKET);
    if (server != INVALID_SOCKET) {
        shutdown(server, SD_BOTH);
        closesocket(server);
    }
    if (thread_.joinable()) thread_.join();
    tls_.reset();
    OPENSSL_cleanse(pairing_key_.data(), pairing_key_.size());
    if (winsock_started_) {
        WSACleanup();
        winsock_started_ = false;
    }
}

std::string AndroidReceiver::address() const { return find_ipv4_address(); }

std::string AndroidReceiver::pairing_code(const std::string &ip) const {
    if (!running_ || ip.empty()) return {};
    return "omph1:" + ip + ":" + std::to_string(kPort) + ":" + certificate_fingerprint_ +
           ":" + hex(pairing_key_.data(), pairing_key_.size());
}

void AndroidReceiver::accept_loop() {
    while (running_) {
        SOCKET server = listener_;
        if (server == INVALID_SOCKET) break;
        SOCKET incoming = accept(server, nullptr, nullptr);
        if (incoming == INVALID_SOCKET) {
            if (running_) std::fprintf(stderr, "[android] accept failed (error %d)\n", WSAGetLastError());
            continue;
        }
        if (!can_accept_ || !can_accept_()) {
            closesocket(incoming);
            continue;
        }
        u_long nonblocking = 1;
        if (ioctlsocket(incoming, FIONBIO, &nonblocking) == SOCKET_ERROR) {
            closesocket(incoming);
            continue;
        }
        {
            std::lock_guard<std::mutex> lock(client_mutex_);
            if (!running_) {
                closesocket(incoming);
                break;
            }
            client_ = incoming;
        }
        handle_client(incoming);
        {
            std::lock_guard<std::mutex> lock(client_mutex_);
            closesocket(incoming);
            client_ = INVALID_SOCKET;
        }
    }
}

void AndroidReceiver::handle_client(SOCKET client) {
    std::unique_ptr<SSL, decltype(&SSL_free)> tls(SSL_new(tls_.get()), SSL_free);
    // OpenSSL's Windows socket BIO takes an int even on 64-bit Windows.
    if (!tls || SSL_set_fd(tls.get(), static_cast<int>(client)) != 1) return;
    const auto deadline = Clock::now() + std::chrono::seconds(8);
    bool connected = false;
    while (running_ && Clock::now() < deadline) {
        ERR_clear_error();
        const int result = SSL_accept(tls.get());
        if (result == 1) {
            connected = true;
            break;
        }
        if (!wait_for_tls(tls.get(), result, client)) break;
    }
    if (!connected) {
        if (running_) std::fprintf(stderr, "[android] TLS handshake failed\n");
        return;
    }
    std::array<uint8_t, 24> hello{};
    if (!recv_exact(tls.get(), client, hello.data(), hello.size(), running_, deadline) ||
        read_be32(hello.data()) != kMagic || read_be32(hello.data() + 4) != kSecureVersion ||
        CRYPTO_memcmp(hello.data() + 8, pairing_key_.data(), pairing_key_.size()) != 0 ||
        !can_accept_ || !can_accept_()) {
        if (running_) std::fprintf(stderr, "[android] secure pairing rejected\n");
        return;
    }
    if (!video_.set_codec(false)) {
        std::fprintf(stderr, "[android] could not initialise H.264 decoder\n");
        return;
    }
    const uint8_t accepted = 1;
    while (running_ && Clock::now() < deadline) {
        ERR_clear_error();
        const int result = SSL_write(tls.get(), &accepted, sizeof accepted);
        if (result == 1) break;
        if (!wait_for_tls(tls.get(), result, client)) return;
    }
    if (!running_ || Clock::now() >= deadline) return;
    std::fprintf(stderr, "[android] secure pairing accepted (%s)\n", SSL_get_version(tls.get()));
    video_.reset();
    audio_.flush();
    recorder_.reset();

    bool announced = false;
    bool audio_announced = false;
    unsigned video_packets = 0;
    std::array<uint8_t, 4> size_buf{};
    while (running_) {
        uint8_t type = 0;
        if (!recv_exact(tls.get(), client, &type, 1, running_) ||
            !recv_exact(tls.get(), client, size_buf.data(), size_buf.size(), running_)) break;
        uint32_t size = read_be32(size_buf.data());
        if (type == kVisibilityPacket) {
            uint8_t visible = 0;
            if (size != 1 || !recv_exact(tls.get(), client, &visible, 1, running_)) {
                std::fprintf(stderr, "[android] rejected invalid visibility packet\n");
                break;
            }
            if (visible <= 1 && visibility_event_) visibility_event_(visible != 0);
            continue;
        }
        const uint32_t max_size = type == kAudioPacket ? kMaxAudioPacketBytes : kMaxPacketBytes;
        if (size == 0 || size > max_size ||
            (type != kVideoPacket && type != kAudioPacket)) {
            std::fprintf(stderr, "[android] rejected invalid H.264 packet length %u\n", size);
            break;
        }
        if (type == kAudioPacket && size % 4 != 0) {
            std::fprintf(stderr, "[android] rejected misaligned PCM audio packet length %u\n", size);
            break;
        }
        std::vector<uint8_t> packet(size);
        if (!recv_exact(tls.get(), client, packet.data(), packet.size(), running_)) break;

        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        const uint64_t timestamp_ns = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
        if (type == kAudioPacket) {
            if (!audio_announced) {
                audio_announced = true;
                std::fprintf(stderr, "[android] app audio packets received (44.1 kHz stereo PCM)\n");
            }
            audio_.play_pcm(packet.data(), static_cast<int>(packet.size()));
            recorder_.audio_pcm(packet.data(), static_cast<int>(packet.size()), timestamp_ns);
            continue;
        }
        if (video_packets++ < 4) {
            std::fprintf(stderr, "[android] video packet %u: %u bytes\n", video_packets, size);
        }
        recorder_.video(packet.data(), static_cast<int>(packet.size()), timestamp_ns, false);
        if (video_.decode(packet.data(), static_cast<int>(packet.size())) && !announced) {
            announced = true;
            active_stream_ = true;
            event_(true);
        }
    }

    video_.reset();
    audio_.flush();
    recorder_.reset();
    if (active_stream_.exchange(false)) event_(false);
    std::fprintf(stderr, "[android] stream disconnected\n");
}
