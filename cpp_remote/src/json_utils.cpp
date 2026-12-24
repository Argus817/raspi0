#include "raspi0/json_utils.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>

namespace raspi0 {

JsonObject parse_json(const std::string& text) {
    json_tokener* tokener = json_tokener_new();
    if (!tokener) {
        throw std::runtime_error("unable to allocate JSON parser");
    }
    json_tokener_set_flags(tokener, JSON_TOKENER_STRICT);
    json_object* value = json_tokener_parse_ex(tokener, text.data(), static_cast<int>(text.size()));
    const auto error = json_tokener_get_error(tokener);
    json_tokener_free(tokener);
    if (error != json_tokener_success || !value) {
        if (value) json_object_put(value);
        throw std::runtime_error("invalid JSON");
    }
    return JsonObject(value, json_object_put);
}

JsonObject load_json(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open " + path);
    }
    const std::string contents{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    return parse_json(contents);
}

std::string json_string(json_object* value) {
    return json_object_to_json_string_ext(value, JSON_C_TO_STRING_PLAIN);
}

HttpResponse json_response(int status, json_object* value) {
    HttpResponse response;
    response.status = status;
    response.content_type = "application/json; charset=utf-8";
    response.body = json_string(value);
    json_object_put(value);
    return response;
}

HttpResponse error_response(int status, const std::string& message) {
    json_object* value = json_object_new_object();
    json_object_object_add(value, "error", json_object_new_string(message.c_str()));
    return json_response(status, value);
}

}  // namespace raspi0
