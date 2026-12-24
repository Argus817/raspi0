#include "raspi0/hid.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <exception>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace raspi0::hid {
namespace {

std::uint8_t modifier_mask(Modifier modifier) {
    return static_cast<std::uint8_t>(modifier);
}

void write_report(const std::string& path, const unsigned char* report, std::size_t length) {
    const int fd = open(path.c_str(), O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        const int error = errno;
        if (error == ENOENT) {
            std::ostringstream hex_report;
            for (std::size_t i = 0; i < length; ++i) {
                hex_report << std::hex << std::setw(2) << std::setfill('0')
                           << static_cast<unsigned int>(report[i]);
            }
            static std::mutex output_mutex;
            std::lock_guard<std::mutex> lock(output_mutex);
            std::cout << '[' << path << "] " << hex_report.str() << std::endl;
            return;
        }
        throw std::runtime_error("cannot open " + path + ": " + std::strerror(error));
    }
    const ssize_t written = write(fd, report, length);
    const int saved_errno = errno;
    close(fd);
    if (written != static_cast<ssize_t>(length)) {
        throw std::runtime_error("incomplete HID report to " + path + ": " +
                                 (written < 0 ? std::strerror(saved_errno) : "short write"));
    }
}

std::uint8_t modifier_bit(Key key) {
    const auto code = static_cast<std::uint8_t>(key);
    if (code < static_cast<std::uint8_t>(Key::LeftControl) ||
        code > static_cast<std::uint8_t>(Key::RightGui)) {
        return 0;
    }
    return static_cast<std::uint8_t>(1U << (code - static_cast<std::uint8_t>(Key::LeftControl)));
}

}  // namespace

HidDevice::HidDevice(std::string keyboard_path, std::string mouse_path)
    : keyboard_path_(std::move(keyboard_path)), mouse_path_(std::move(mouse_path)) {}

void HidDevice::release_keys() {
    std::lock_guard<std::mutex> lock(report_mutex_);
    const std::array<unsigned char, 8> report{};
    write_report(keyboard_path_, report.data(), report.size());
}

void HidDevice::release_mouse() {
    std::lock_guard<std::mutex> lock(report_mutex_);
    const std::array<unsigned char, 6> report{0x01, 0, 0, 0, 0, 0};
    write_report(mouse_path_, report.data(), report.size());
}

void HidDevice::send_key(Key key, Modifier modifiers, bool release) {
    send_inputs(Input{key}, std::nullopt, modifiers, release);
}

void HidDevice::send_keys(Key first, Key second, Modifier modifiers, bool release) {
    send_inputs(Input{first}, Input{second}, modifiers, release);
}

void HidDevice::send_inputs(Input first, std::optional<Input> second,
                            Modifier modifiers, bool release) {
    std::lock_guard<std::mutex> lock(report_mutex_);
    std::array<unsigned char, 8> keyboard_report{};
    std::uint8_t button_mask = 0;
    std::size_t key_count = 0;
    bool has_keyboard_input = modifier_mask(modifiers) != 0;

    const auto append = [&](const Input& input) {
        if (const auto* key = std::get_if<Key>(&input)) {
            has_keyboard_input = true;
            const std::uint8_t bit = modifier_bit(*key);
            if (bit != 0) {
                keyboard_report[0] |= bit;
            } else if (key_count < 6) {
                keyboard_report[2 + key_count++] = static_cast<std::uint8_t>(*key);
            } else {
                throw std::invalid_argument("USB boot keyboard reports support at most six keys");
            }
        } else {
            button_mask |= static_cast<std::uint8_t>(std::get<MouseButton>(input));
        }
    };

    keyboard_report[0] = modifier_mask(modifiers);
    append(first);
    if (second) append(*second);

    const bool has_mouse_input = button_mask != 0;
    bool keyboard_written = false;
    bool mouse_written = false;
    try {
        if (has_keyboard_input) {
            write_report(keyboard_path_, keyboard_report.data(), keyboard_report.size());
            keyboard_written = true;
        }
        if (has_mouse_input) {
            const std::array<unsigned char, 6> report{
                0x01, button_mask, 0, 0, 0, 0
            };
            write_report(mouse_path_, report.data(), report.size());
            mouse_written = true;
        }
    } catch (...) {
        if (keyboard_written) {
            const std::array<unsigned char, 8> report{};
            try { write_report(keyboard_path_, report.data(), report.size()); } catch (...) {}
        }
        if (mouse_written) {
            const std::array<unsigned char, 6> report{0x01, 0, 0, 0, 0, 0};
            try { write_report(mouse_path_, report.data(), report.size()); } catch (...) {}
        }
        throw;
    }

    if (!release || (!keyboard_written && !mouse_written)) return;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::exception_ptr release_error;
    if (keyboard_written) {
        const std::array<unsigned char, 8> report{};
        try {
            write_report(keyboard_path_, report.data(), report.size());
        } catch (...) {
            release_error = std::current_exception();
        }
    }
    if (mouse_written) {
        const std::array<unsigned char, 6> report{0x01, 0, 0, 0, 0, 0};
        try {
            write_report(mouse_path_, report.data(), report.size());
        } catch (...) {
            if (!release_error) release_error = std::current_exception();
        }
    }
    if (release_error) std::rethrow_exception(release_error);
}

void HidDevice::mouse_scroll(std::int8_t wheel) {
    std::lock_guard<std::mutex> lock(report_mutex_);
    const std::array<unsigned char, 6> report{
        0x01, 0, 0, 0, static_cast<unsigned char>(wheel), 0
    };
    write_report(mouse_path_, report.data(), report.size());
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const std::array<unsigned char, 6> released{0x01, 0, 0, 0, 0, 0};
    write_report(mouse_path_, released.data(), released.size());
}

}  // namespace raspi0::hid
