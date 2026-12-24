#include "raspi0/harp_controller.hpp"

#include "raspi0/json_utils.hpp"

#include <json-c/json.h>

#include <algorithm>
#include <chrono>
#include <cctype>
#include <map>
#include <stdexcept>
#include <thread>

namespace raspi0 {
namespace {

hid::Input parse_harp_input(std::string name) {
    static const std::map<std::string, hid::Input> inputs = {
        {"R1", hid::Key::E},
        {"CROSS", hid::Key::Space},
        {"CIRCLE", hid::Key::LeftShift},
        {"SQUARE", hid::MouseButton::Left},
        {"TRIANGLE", hid::MouseButton::Right},
        {"NONE", hid::Key::Reserved}
    };
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    const auto found = inputs.find(name);
    if (found == inputs.end()) {
        throw std::runtime_error("unknown harp key: " + name);
    }
    return found->second;
}

}  // namespace

HarpController::HarpController(hid::IHidDevice& device, std::filesystem::path sequence_path)
    : device_(device), sequence_path_(std::move(sequence_path)) {}

HarpController::~HarpController() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_requested_ = true;
        state_.expected_index = 0;
    }
    input_cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

std::vector<HarpController::Step> HarpController::load_sequence() const {
    JsonObject sequence = load_json(sequence_path_.string());
    if (!json_object_is_type(sequence.get(), json_type_array)) {
        throw std::runtime_error("harp_sequence.json must contain an array");
    }
    std::vector<Step> steps;
    const auto count = json_object_array_length(sequence.get());
    steps.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        json_object* item = json_object_array_get_idx(sequence.get(), i);
        json_object *key1 = nullptr, *key2 = nullptr, *delay = nullptr;
        if (!json_object_is_type(item, json_type_object) ||
            !json_object_object_get_ex(item, "key1", &key1) ||
            !json_object_object_get_ex(item, "key2", &key2) ||
            !json_object_object_get_ex(item, "delay", &delay) ||
            !json_object_is_type(key1, json_type_string) ||
            !json_object_is_type(key2, json_type_string) ||
            (!json_object_is_type(delay, json_type_double) &&
             !json_object_is_type(delay, json_type_int))) {
            throw std::runtime_error("invalid harp sequence item at index " + std::to_string(i));
        }
        const double seconds = json_object_get_double(delay);
        if (seconds < 0.0 || seconds > 3600.0) {
            throw std::runtime_error("harp delay is outside the allowed range");
        }

        const std::string first_name = json_object_get_string(key1);
        const std::string second_name = json_object_get_string(key2);
        hid::Input first = parse_harp_input(first_name);
        std::optional<hid::Input> second;
        std::string label = first_name;
        if (second_name != "NONE") {
            second = parse_harp_input(second_name);
            label += " + " + second_name;
        }
        steps.push_back({std::move(first), std::move(second), seconds, std::move(label)});
    }
    return steps;
}

HttpResponse HarpController::state_response() const {
    std::lock_guard<std::mutex> lock(mutex_);
    json_object* state = json_object_new_object();
    json_object_object_add(state, "active", json_object_new_boolean(state_.active));
    json_object_object_add(state, "manual", json_object_new_boolean(state_.manual));
    json_object_object_add(state, "index", json_object_new_int(state_.index));
    json_object_object_add(state, "total", json_object_new_int(state_.total));
    json_object_object_add(state, "key", json_object_new_string(state_.key.c_str()));
    json_object_object_add(state, "status", json_object_new_string(state_.status.c_str()));
    json_object_object_add(state, "message", json_object_new_string(state_.message.c_str()));
    return json_response(200, state);
}

HttpResponse HarpController::start(const HttpRequest& request) {
    bool manual = false;
    std::vector<Step> steps;
    try {
        JsonObject input = parse_json(request.body);
        json_object* mode = nullptr;
        if (json_object_object_get_ex(input.get(), "mode", &mode) &&
            json_object_is_type(mode, json_type_string)) {
            manual = std::string(json_object_get_string(mode)) == "manual";
        }
        steps = load_sequence();
    } catch (const std::exception& error) {
        return error_response(400, error.what());
    }
    if (steps.empty()) return error_response(422, "harp sequence is empty");

    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.active) return error_response(409, "a harp sequence is already running");
    if (worker_.joinable()) worker_.join();
    stop_requested_ = false;
    state_.active = true;
    state_.manual = manual;
    state_.index = 0;
    state_.total = static_cast<int>(steps.size());
    state_.expected_index = 0;
    state_.key = "-";
    state_.status = "starting";
    state_.message = "Starting harp sequence...";
    try {
        worker_ = std::thread(&HarpController::run, this, manual, std::move(steps));
    } catch (const std::exception& error) {
        state_.active = false;
        state_.status = "error";
        state_.message = "Could not start the harp sequence.";
        return error_response(500, error.what());
    }
    json_object* result = json_object_new_object();
    json_object_object_add(result, "ok", json_object_new_boolean(true));
    return json_response(202, result);
}

HttpResponse HarpController::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_requested_ = true;
        state_.expected_index = 0;
    }
    input_cv_.notify_all();
    json_object* result = json_object_new_object();
    json_object_object_add(result, "ok", json_object_new_boolean(true));
    return json_response(200, result);
}

HttpResponse HarpController::press(const HttpRequest& request) {
    try {
        JsonObject input = parse_json(request.body);
        json_object* index_value = nullptr;
        if (!json_object_object_get_ex(input.get(), "index", &index_value) ||
            !json_object_is_type(index_value, json_type_int)) {
            return error_response(400, "index must be an integer");
        }
        const int index = json_object_get_int(index_value);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!state_.active || !state_.manual || state_.expected_index != index) {
                return error_response(409, "this is not the currently requested step");
            }
            state_.expected_index = 0;
        }
        input_cv_.notify_all();
        json_object* result = json_object_new_object();
        json_object_object_add(result, "ok", json_object_new_boolean(true));
        return json_response(200, result);
    } catch (const std::exception& error) {
        return error_response(400, error.what());
    }
}

HttpResponse HarpController::handle(const HttpRequest& request) {
    if (request.method == "GET" && request.path == "/api/gow3/state") {
        return state_response();
    }
    if (request.method == "POST" && request.path == "/api/gow3/play") {
        return start(request);
    }
    if (request.method == "POST" && request.path == "/api/gow3/stop") {
        return stop();
    }
    if (request.method == "POST" && request.path == "/api/gow3/press") {
        return press(request);
    }
    return error_response(404, "not found");
}

void HarpController::run(bool manual, std::vector<Step> steps) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.active = true;
        state_.manual = manual;
        state_.total = static_cast<int>(steps.size());
        state_.index = 0;
        state_.expected_index = 0;
        state_.key = "-";
        state_.status = "running";
        state_.message = "Starting harp sequence...";
    }

    for (std::size_t i = 0; i < steps.size(); ++i) {
        const int index = static_cast<int>(i + 1);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stop_requested_) {
                state_.active = false;
                state_.status = "stopped";
                state_.message = "Sequence stopped by user.";
                state_.key = "-";
                state_.expected_index = 0;
                return;
            }
            state_.index = index;
            state_.key = steps[i].label;
            state_.message = manual ? "Waiting for your input..." : "Playing sequence...";
            state_.expected_index = manual ? index : 0;
        }

        if (manual) {
            std::unique_lock<std::mutex> lock(mutex_);
            input_cv_.wait(lock, [this, index] {
                return stop_requested_ || state_.expected_index != index;
            });
            if (stop_requested_) {
                state_.active = false;
                state_.status = "stopped";
                state_.message = "Sequence stopped by user.";
                state_.key = "-";
                state_.expected_index = 0;
                return;
            }
        }

        try {
            device_.send_inputs(steps[i].first, steps[i].second);
        } catch (const std::exception& error) {
            finish("error", std::string("Could not write to the USB HID device: ") + error.what());
            return;
        }

        if (!manual) {
            const auto deadline = std::chrono::steady_clock::now() +
                                  std::chrono::duration<double>(steps[i].delay_seconds);
            while (std::chrono::steady_clock::now() < deadline) {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (stop_requested_) {
                        state_.active = false;
                        state_.status = "stopped";
                        state_.message = "Sequence stopped by user.";
                        state_.key = "-";
                        state_.expected_index = 0;
                        return;
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        }
    }
    finish("completed", "Sequence completed successfully!");
}

void HarpController::finish(const std::string& status, const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.active = false;
    state_.expected_index = 0;
    state_.status = status;
    state_.message = message;
    if (status != "completed") state_.key = "-";
}

}  // namespace raspi0
