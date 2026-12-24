#pragma once

#include <filesystem>

namespace raspi0 {

struct Options {
    int port = 8080;
    std::filesystem::path data_dir = "./data";
    std::filesystem::path web_root = "./web";
};

Options parse_options(int argc, char** argv);

}  // namespace raspi0
