#pragma once

#include "raspi0/hid.hpp"
#include "raspi0/http_types.hpp"

#include <filesystem>
#include <mutex>

namespace raspi0 {

class SpellController {
public:
    SpellController(hid::IHidDevice& device, std::filesystem::path data_path);
    HttpResponse handle(const HttpRequest& request);

private:
    HttpResponse get_data() const;
    HttpResponse cast(const HttpRequest& request);
    HttpResponse save_layout(const HttpRequest& request);

    hid::IHidDevice& device_;
    std::filesystem::path data_path_;
    std::mutex write_mutex_;
};

}  // namespace raspi0
