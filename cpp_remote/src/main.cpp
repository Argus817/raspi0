#include "raspi0/application.hpp"
#include "raspi0/config.hpp"
#include "raspi0/hid.hpp"
#include "raspi0/http_server.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) {
    try {
        const raspi0::Options options = raspi0::parse_options(argc, argv);
        if (!std::filesystem::is_directory(options.data_dir)) {
            throw std::runtime_error("data directory does not exist: " + options.data_dir.string());
        }
        if (!std::filesystem::is_directory(options.web_root)) {
            throw std::runtime_error("web root does not exist: " + options.web_root.string());
        }

        raspi0::hid::HidDevice device;
        raspi0::Application application(options, device);
        raspi0::HttpServer server;
        server.run(options.port, [&application](const raspi0::HttpRequest& request) {
            return application.handle(request);
        });
    } catch (const std::exception& error) {
        std::cerr << "raspi0-remote: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
