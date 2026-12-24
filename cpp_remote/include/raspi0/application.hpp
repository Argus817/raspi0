#pragma once

#include "raspi0/config.hpp"
#include "raspi0/harp_controller.hpp"
#include "raspi0/hid.hpp"
#include "raspi0/http_types.hpp"
#include "raspi0/spell_controller.hpp"

namespace raspi0 {

class Application {
public:
    Application(const Options& options, hid::IHidDevice& device);
    HttpResponse handle(const HttpRequest& request);

private:
    HttpResponse static_file(const std::filesystem::path& path) const;

    Options options_;
    HarpController harp_;
    SpellController spells_;
};

}  // namespace raspi0
