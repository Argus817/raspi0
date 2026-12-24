#include "raspi0/hid.hpp"

#include <array>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void initialize_file(const std::string& path, std::size_t size) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << std::string(size, '\0');
    if (!output) throw std::runtime_error("could not initialize test device file");
}

std::vector<unsigned char> read_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void expect(const std::vector<unsigned char>& actual,
            const std::vector<unsigned char>& expected,
            const char* message) {
    if (actual != expected) throw std::runtime_error(message);
}

void expect_text(const std::string& actual, const std::string& expected, const char* message) {
    if (actual != expected) throw std::runtime_error(message);
}

}  // namespace

int main() {
    const std::string keyboard_path = "hid_test_keyboard.bin";
    const std::string mouse_path = "hid_test_mouse.bin";
    try {
        initialize_file(keyboard_path, 8);
        initialize_file(mouse_path, 6);
        raspi0::hid::HidDevice device(keyboard_path, mouse_path);

        device.send_key(raspi0::hid::Key::E, raspi0::hid::Modifier::None, false);
        expect(read_file(keyboard_path), {0, 0, 0x08, 0, 0, 0, 0, 0},
               "letter key report did not match the HID usage enum");

        device.send_key(raspi0::hid::Key::LeftShift, raspi0::hid::Modifier::None, false);
        expect(read_file(keyboard_path), {0x02, 0, 0, 0, 0, 0, 0, 0},
               "modifier key was not encoded in the modifier byte");

        device.send_keys(raspi0::hid::Key::F1, raspi0::hid::Key::Num1,
                         raspi0::hid::Modifier::None, false);
        expect(read_file(keyboard_path), {0, 0, 0x3a, 0x1e, 0, 0, 0, 0},
               "simultaneous key report did not preserve both typed usages");

        device.send_inputs(raspi0::hid::Input{raspi0::hid::Key::E},
                           raspi0::hid::Input{raspi0::hid::MouseButton::Right},
                           raspi0::hid::Modifier::None, false);
        expect(read_file(keyboard_path), {0, 0, 0x08, 0, 0, 0, 0, 0},
               "mixed input keyboard report was incorrect");
        expect(read_file(mouse_path), {0x01, 0x02, 0, 0, 0, 0},
               "mouse button report was incorrect");

        device.release_keys();
        device.release_mouse();
        expect(read_file(keyboard_path), {0, 0, 0, 0, 0, 0, 0, 0},
               "keyboard release report was not zeroed");
        expect(read_file(mouse_path), {0x01, 0, 0, 0, 0, 0},
               "mouse release report was not zeroed");

        const std::string missing_keyboard = "hid_test_missing_keyboard.bin";
        std::remove(missing_keyboard.c_str());
        raspi0::hid::HidDevice fallback(missing_keyboard, mouse_path);
        std::ostringstream output;
        std::streambuf* previous_output = std::cout.rdbuf(output.rdbuf());
        try {
            fallback.send_key(raspi0::hid::Key::E);
        } catch (...) {
            std::cout.rdbuf(previous_output);
            throw;
        }
        std::cout.rdbuf(previous_output);
        expect_text(output.str(),
                    "[" + missing_keyboard + "] 0000080000000000\n[" + missing_keyboard +
                        "] 0000000000000000\n",
                    "missing keyboard device did not print press and release reports");
    } catch (...) {
        std::remove(keyboard_path.c_str());
        std::remove(mouse_path.c_str());
        throw;
    }
    std::remove(keyboard_path.c_str());
    std::remove(mouse_path.c_str());
    return 0;
}
