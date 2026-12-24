#include "raspi0/config.hpp"

#include <iostream>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace raspi0 {

Options parse_options(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--help") {
            std::cout << "Usage: raspi0-remote [--port PORT] [--data-dir DIR] [--web-root DIR]\n";
            std::exit(0);
        }
        if (i + 1 >= argc) {
            throw std::runtime_error("missing value for " + argument);
        }
        const std::string value = argv[++i];
        if (argument == "--port") {
            options.port = std::stoi(value);
            if (options.port < 1 || options.port > 65535) {
                throw std::runtime_error("port must be 1..65535");
            }
        } else if (argument == "--data-dir") {
            options.data_dir = value;
        } else if (argument == "--web-root") {
            options.web_root = value;
        } else {
            throw std::runtime_error("unknown option: " + argument);
        }
    }
    return options;
}

}  // namespace raspi0
