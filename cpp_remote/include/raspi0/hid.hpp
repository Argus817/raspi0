#pragma once

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <variant>

namespace raspi0::hid {

enum class Key : std::uint8_t {
    Reserved = 0x00,
    ErrorRollover = 0x01,
    PostFail = 0x02,
    ErrorUndefined = 0x03,
    A = 0x04, B = 0x05, C = 0x06, D = 0x07, E = 0x08, F = 0x09,
    G = 0x0a, H = 0x0b, I = 0x0c, J = 0x0d, K = 0x0e, L = 0x0f,
    M = 0x10, N = 0x11, O = 0x12, P = 0x13, Q = 0x14, R = 0x15,
    S = 0x16, T = 0x17, U = 0x18, V = 0x19, W = 0x1a, X = 0x1b,
    Y = 0x1c, Z = 0x1d,
    Num1 = 0x1e, Num2 = 0x1f, Num3 = 0x20, Num4 = 0x21, Num5 = 0x22,
    Num6 = 0x23, Num7 = 0x24, Num8 = 0x25, Num9 = 0x26, Num0 = 0x27,
    Enter = 0x28, Escape = 0x29, Backspace = 0x2a, Tab = 0x2b, Space = 0x2c,
    Minus = 0x2d, Equal = 0x2e, LeftBracket = 0x2f, RightBracket = 0x30,
    Backslash = 0x31, NonUsHash = 0x32, Semicolon = 0x33, Apostrophe = 0x34,
    Grave = 0x35, Comma = 0x36, Period = 0x37, Slash = 0x38, CapsLock = 0x39,
    F1 = 0x3a, F2 = 0x3b, F3 = 0x3c, F4 = 0x3d, F5 = 0x3e, F6 = 0x3f,
    F7 = 0x40, F8 = 0x41, F9 = 0x42, F10 = 0x43, F11 = 0x44, F12 = 0x45,
    PrintScreen = 0x46, ScrollLock = 0x47, Pause = 0x48, Insert = 0x49,
    Home = 0x4a, PageUp = 0x4b, Delete = 0x4c, End = 0x4d, PageDown = 0x4e,
    Right = 0x4f, Left = 0x50, Down = 0x51, Up = 0x52, NumLock = 0x53,
    KeypadSlash = 0x54, KeypadAsterisk = 0x55, KeypadMinus = 0x56,
    KeypadPlus = 0x57, KeypadEnter = 0x58, Keypad1 = 0x59, Keypad2 = 0x5a,
    Keypad3 = 0x5b, Keypad4 = 0x5c, Keypad5 = 0x5d, Keypad6 = 0x5e,
    Keypad7 = 0x5f, Keypad8 = 0x60, Keypad9 = 0x61, Keypad0 = 0x62,
    KeypadPeriod = 0x63, NonUsBackslash = 0x64, Application = 0x65,
    Power = 0x66, KeypadEqual = 0x67,
    F13 = 0x68, F14 = 0x69, F15 = 0x6a, F16 = 0x6b, F17 = 0x6c, F18 = 0x6d,
    F19 = 0x6e, F20 = 0x6f, F21 = 0x70, F22 = 0x71, F23 = 0x72, F24 = 0x73,
    Execute = 0x74, Help = 0x75, Menu = 0x76, Select = 0x77, Stop = 0x78,
    Again = 0x79, Undo = 0x7a, Cut = 0x7b, Copy = 0x7c, Paste = 0x7d,
    Find = 0x7e, Mute = 0x7f, VolumeUp = 0x80, VolumeDown = 0x81,
    KeypadComma = 0x85, International1 = 0x87, International2 = 0x88,
    International3 = 0x89, International4 = 0x8a, International5 = 0x8b,
    International6 = 0x8c, Lang1 = 0x90, Lang2 = 0x91, Lang3 = 0x92,
    Lang4 = 0x93, Lang5 = 0x94, KeypadLeftParen = 0xb6, KeypadRightParen = 0xb7,
    LeftControl = 0xe0, LeftShift = 0xe1, LeftAlt = 0xe2, LeftGui = 0xe3,
    RightControl = 0xe4, RightShift = 0xe5, RightAlt = 0xe6, RightGui = 0xe7,
    MediaPlayPause = 0xe8, MediaStopCd = 0xe9, MediaPrevious = 0xea,
    MediaNext = 0xeb, MediaEject = 0xec, MediaVolumeUp = 0xed,
    MediaVolumeDown = 0xee, MediaMute = 0xef, MediaWeb = 0xf0,
    MediaBack = 0xf1, MediaForward = 0xf2, MediaStop = 0xf3,
    MediaFind = 0xf4, MediaScrollUp = 0xf5, MediaScrollDown = 0xf6,
    MediaEdit = 0xf7, MediaSleep = 0xf8, MediaCoffee = 0xf9,
    MediaRefresh = 0xfa, MediaCalculator = 0xfb
};

enum class Modifier : std::uint8_t {
    None = 0x00,
    LeftControl = 0x01, LeftShift = 0x02, LeftAlt = 0x04, LeftGui = 0x08,
    RightControl = 0x10, RightShift = 0x20, RightAlt = 0x40, RightGui = 0x80
};

enum class MouseButton : std::uint8_t {
    Left = 0x01, Right = 0x02, Middle = 0x04, Back = 0x08, Forward = 0x10
};

using Input = std::variant<Key, MouseButton>;

class IHidDevice {
public:
    virtual ~IHidDevice() = default;
    virtual void send_inputs(Input first, std::optional<Input> second = std::nullopt,
                             Modifier modifiers = Modifier::None,
                             bool release = true) = 0;
};

class HidDevice final : public IHidDevice {
public:
    explicit HidDevice(std::string keyboard_path = "/dev/hidg0",
                       std::string mouse_path = "/dev/hidg2");

    void release_keys();
    void release_mouse();
    void send_key(Key key, Modifier modifiers = Modifier::None, bool release = true);
    void send_keys(Key first, Key second, Modifier modifiers = Modifier::None,
                   bool release = true);
    void send_inputs(Input first, std::optional<Input> second = std::nullopt,
                     Modifier modifiers = Modifier::None,
                     bool release = true) override;
    void mouse_scroll(std::int8_t wheel);

private:
    std::string keyboard_path_;
    std::string mouse_path_;
    std::mutex report_mutex_;
};

}  // namespace raspi0::hid
