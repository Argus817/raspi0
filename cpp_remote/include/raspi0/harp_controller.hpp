#pragma once

#include "raspi0/hid.hpp"
#include "raspi0/http_types.hpp"

#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace raspi0 {

class HarpController {
public:
    HarpController(hid::IHidDevice& device, std::filesystem::path sequence_path);
    ~HarpController();

    HttpResponse handle(const HttpRequest& request);

private:
    struct Step {
        hid::Input first;
        std::optional<hid::Input> second;
        double delay_seconds;
        std::string label;
    };

    struct State {
        bool active = false;
        bool manual = false;
        int index = 0;
        int total = 0;
        int expected_index = 0;
        std::string key = "-";
        std::string status = "idle";
        std::string message = "Status: Idle";
    };

    std::vector<Step> load_sequence() const;
    HttpResponse state_response() const;
    HttpResponse start(const HttpRequest& request);
    HttpResponse stop();
    HttpResponse press(const HttpRequest& request);
    void run(bool manual, std::vector<Step> steps);
    void finish(const std::string& status, const std::string& message);

    hid::IHidDevice& device_;
    std::filesystem::path sequence_path_;
    mutable std::mutex mutex_;
    std::condition_variable input_cv_;
    State state_;
    bool stop_requested_ = false;
    std::thread worker_;
};

}  // namespace raspi0
