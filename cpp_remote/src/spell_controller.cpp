#include "raspi0/spell_controller.hpp"

#include "raspi0/json_utils.hpp"

#include <json-c/json.h>

#include <chrono>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace raspi0 {
namespace {

bool valid_id(const std::string& value) {
    return value.size() == 1 && value[0] >= '1' && value[0] <= '4';
}

bool validate_spell_data(json_object* data, std::string& reason) {
    json_object *all_spells = nullptr, *spell_sets = nullptr, *spell_order = nullptr;
    if (!json_object_is_type(data, json_type_object) ||
        !json_object_object_get_ex(data, "all_spells", &all_spells) ||
        !json_object_is_type(all_spells, json_type_object) ||
        !json_object_object_get_ex(data, "spell_sets", &spell_sets) ||
        !json_object_is_type(spell_sets, json_type_object) ||
        !json_object_object_get_ex(data, "spell_order", &spell_order) ||
        !json_object_is_type(spell_order, json_type_array)) {
        reason = "expected all_spells, spell_sets, and spell_order";
        return false;
    }

    for (int set = 1; set <= 4; ++set) {
        const std::string set_name = std::to_string(set);
        json_object* slots = nullptr;
        if (!json_object_object_get_ex(spell_sets, set_name.c_str(), &slots) ||
            !json_object_is_type(slots, json_type_object)) {
            reason = "each of the four spell sets must be an object";
            return false;
        }
        for (int slot = 1; slot <= 4; ++slot) {
            const std::string slot_name = std::to_string(slot);
            json_object* spell = nullptr;
            if (json_object_object_get_ex(slots, slot_name.c_str(), &spell)) {
                json_object* spell_info = nullptr;
                if (!json_object_is_type(spell, json_type_string) ||
                    !json_object_object_get_ex(all_spells, json_object_get_string(spell), &spell_info)) {
                    reason = "spell slots must reference a known spell";
                    return false;
                }
            }
        }
    }
    return true;
}

void atomic_write(const std::filesystem::path& path, const std::string& contents) {
    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output || !(output << contents) || !output.flush()) {
            throw std::runtime_error("cannot write " + temporary.string());
        }
    }
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(temporary);
        throw std::runtime_error("cannot replace " + path.string() + ": " + error.message());
    }
}

}  // namespace

SpellController::SpellController(hid::IHidDevice& device, std::filesystem::path data_path)
    : device_(device), data_path_(std::move(data_path)) {}

HttpResponse SpellController::handle(const HttpRequest& request) {
    if (request.method == "GET" && request.path == "/api/hogwarts-legacy/data") {
        return get_data();
    }
    if (request.method == "POST" && request.path == "/api/hogwarts-legacy/cast") {
        return cast(request);
    }
    if (request.method == "POST" && request.path == "/api/hogwarts-legacy/save-layout") {
        return save_layout(request);
    }
    return error_response(404, "not found");
}

HttpResponse SpellController::get_data() const {
    try {
        JsonObject data = load_json(data_path_.string());
        return json_response(200, json_object_get(data.get()));
    } catch (const std::exception& error) {
        return error_response(500, error.what());
    }
}

HttpResponse SpellController::cast(const HttpRequest& request) {
    JsonObject input(nullptr, json_object_put);
    try {
        input = parse_json(request.body);
    } catch (const std::exception& error) {
        return error_response(400, error.what());
    }

    json_object *set_value = nullptr, *slot_value = nullptr;
    if (!json_object_object_get_ex(input.get(), "spellset", &set_value) ||
        !json_object_object_get_ex(input.get(), "slot", &slot_value) ||
        !json_object_is_type(set_value, json_type_string) ||
        !json_object_is_type(slot_value, json_type_string)) {
        return error_response(400, "spellset and slot are required");
    }
    const std::string set = json_object_get_string(set_value);
    const std::string slot = json_object_get_string(slot_value);
    if (!valid_id(set) || !valid_id(slot)) {
        return error_response(400, "invalid spell set or slot");
    }

    JsonObject data(nullptr, json_object_put);
    try {
        data = load_json(data_path_.string());
    } catch (const std::exception& error) {
        return error_response(500, error.what());
    }
    json_object *spell_sets = nullptr, *set_slots = nullptr, *spell_name = nullptr;
    if (!json_object_object_get_ex(data.get(), "spell_sets", &spell_sets) ||
        !json_object_object_get_ex(spell_sets, set.c_str(), &set_slots) ||
        !json_object_object_get_ex(set_slots, slot.c_str(), &spell_name)) {
        return error_response(404, "spell slot is empty");
    }

    static constexpr hid::Key spell_set_keys[] = {
        hid::Key::F1, hid::Key::F2, hid::Key::F3, hid::Key::F4
    };
    static constexpr hid::Key spell_slot_keys[] = {
        hid::Key::Num1, hid::Key::Num2, hid::Key::Num3, hid::Key::Num4
    };
    const auto set_index = static_cast<std::size_t>(set[0] - '1');
    const auto slot_index = static_cast<std::size_t>(slot[0] - '1');
    try {
        device_.send_inputs(hid::Input{spell_set_keys[set_index]});
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        device_.send_inputs(hid::Input{spell_slot_keys[slot_index]});
    } catch (const std::exception& error) {
        return error_response(503, error.what());
    }

    json_object* result = json_object_new_object();
    json_object_object_add(result, "ok", json_object_new_boolean(true));
    return json_response(200, result);
}

HttpResponse SpellController::save_layout(const HttpRequest& request) {
    try {
        JsonObject data = parse_json(request.body);
        std::string reason;
        if (!validate_spell_data(data.get(), reason)) {
            return error_response(400, reason);
        }
        const std::string serialized = json_object_to_json_string_ext(
            data.get(), JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_SPACED);
        std::lock_guard<std::mutex> lock(write_mutex_);
        atomic_write(data_path_, serialized + "\n");
        json_object* result = json_object_new_object();
        json_object_object_add(result, "ok", json_object_new_boolean(true));
        return json_response(200, result);
    } catch (const std::exception& error) {
        return error_response(400, error.what());
    }
}

}  // namespace raspi0
