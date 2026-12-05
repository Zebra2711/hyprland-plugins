/*
 * SPDX-FileCopyrightText: 2026 Nguyen Hoang Ky <nhktmdzhg@gmail.com>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/**
 * @file main.cpp
 * @brief Hyprland plugin that forwards pointer clicks to fcitx5-lotus.
 *
 * Hyprland already owns the input devices, so a plugin can observe button
 * presses without the @c input group, udev rules or /dev/uinput. Each press is
 * forwarded as one byte over the abstract socket the addon binds, and the addon
 * treats it as a passive click hint.
 *
 * The plugin never consumes or modifies the event: the listener only observes
 * the event bus and lets Hyprland handle the click normally.
 */

#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>

#include "globals.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <pwd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
    constexpr const char* kPluginName        = "lotus-click-forwarder";
    constexpr const char* kPluginDescription = "Forward Hyprland pointer clicks to fcitx5-lotus";
    constexpr const char* kPluginAuthor      = "fcitx5-lotus contributors";
    constexpr const char* kPluginVersion     = "0.1.0";

    /// Do not reconnect on every click while the addon is not running.
    constexpr int64_t kReconnectIntervalMs = 1000;

    int64_t nowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    std::string currentUsername() {
        struct passwd  pwd{};
        struct passwd* result  = nullptr;
        long           bufSize = sysconf(_SC_GETPW_R_SIZE_MAX);
        if (bufSize == -1) {
            bufSize = 16384;
        }

        std::vector<char> buffer(static_cast<std::size_t>(bufSize));
        if (getpwuid_r(getuid(), &pwd, buffer.data(), buffer.size(), &result) == 0 && result != nullptr) {
            return result->pw_name;
        }
        return "unknown";
    }

    /**
     * @brief Resolves the user segment of the Lotus socket name.
     *
     * Mirrors lotusSocketNamespace() in the addon's common/common-socket-name.h
     * so the plugin stays self-contained.
     */
    std::string socketNamespace(std::string_view username) {
        const char* overrideValue = std::getenv("LOTUS_SOCKET_NAMESPACE");
        if (overrideValue != nullptr && *overrideValue != '\0') {
            return overrideValue;
        }
        return std::string(username);
    }

    /**
     * @brief Builds the addon's abstract click socket name.
     *
     * Mirrors buildSocketPath("clickSocket") in src/lotus-utils.cpp. The name
     * is truncated the same way so both sides agree on very long usernames.
     */
    std::string clickSocketName() {
        std::string name = "lotussocket-";
        name += socketNamespace(currentUsername());
        name += "-clickSocket";

        sockaddr_un address{};
        const std::size_t maxLength = sizeof(address.sun_path) - 2U;
        if (name.size() > maxLength) {
            name.resize(maxLength);
        }
        return name;
    }

    /**
     * @brief Persistent, best-effort client for the addon click socket.
     *
     * A failed connection or send is never fatal: the next click retries, at
     * most once per second, and Hyprland keeps processing the event.
     */
    class ClickForwarder {
      public:
        ClickForwarder() : name_(clickSocketName()) {}

        ~ClickForwarder() {
            disconnect();
        }

        ClickForwarder(const ClickForwarder&)            = delete;
        ClickForwarder& operator=(const ClickForwarder&) = delete;

        void sendClick() {
            if (fd_ < 0) {
                const int64_t currentMs = nowMs();
                if (lastConnectAttemptMs_ != 0 && currentMs - lastConnectAttemptMs_ < kReconnectIntervalMs) {
                    return;
                }
                lastConnectAttemptMs_ = currentMs;
                if (!connectToAddon()) {
                    return;
                }
            }

            const char    message = 1;
            const ssize_t sent    = ::send(fd_, &message, sizeof(message), MSG_NOSIGNAL | MSG_DONTWAIT);
            if (sent == static_cast<ssize_t>(sizeof(message))) {
                return;
            }
            if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
                return;
            }

            // The addon restarted or its socket went away; reconnect next click.
            disconnect();
        }

      private:
        bool connectToAddon() {
            const int fd = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
            if (fd < 0) {
                return false;
            }

            sockaddr_un address{};
            address.sun_family       = AF_UNIX;
            address.sun_path[0]      = '\0';
            const std::size_t length = std::min(name_.size(), sizeof(address.sun_path) - 2U);
            std::memcpy(&address.sun_path[1], name_.data(), length);
            const socklen_t addressLength = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + length + 1U);

            if (::connect(fd, reinterpret_cast<const sockaddr*>(&address), addressLength) != 0 && errno != EINPROGRESS) {
                ::close(fd);
                return false;
            }

            fd_ = fd;
            return true;
        }

        void disconnect() {
            if (fd_ >= 0) {
                ::close(fd_);
                fd_ = -1;
            }
        }

        std::string name_;
        int         fd_                   = -1;
        int64_t     lastConnectAttemptMs_ = 0;
    };

    ClickForwarder      g_forwarder;
    CHyprSignalListener g_buttonListener;
} // namespace

// Do NOT change this function.
APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;

    g_buttonListener = Event::bus()->m_events.input.mouse.button.listen([](IPointer::SButtonEvent event, Event::SCallbackInfo&) {
        if (event.state == WL_POINTER_BUTTON_STATE_PRESSED) {
            g_forwarder.sendClick();
        }
    });

    return {
        .name        = kPluginName,
        .description = kPluginDescription,
        .author      = kPluginAuthor,
        .version     = kPluginVersion,
    };
}

APICALL EXPORT void PLUGIN_EXIT() {
    g_buttonListener.reset();
}
