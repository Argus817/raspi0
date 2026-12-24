#pragma once

#include "raspi0/http_types.hpp"

#include <json-c/json.h>

#include <memory>
#include <string>

namespace raspi0 {

using JsonObject = std::unique_ptr<json_object, decltype(&json_object_put)>;

JsonObject parse_json(const std::string& text);
JsonObject load_json(const std::string& path);
std::string json_string(json_object* value);
HttpResponse json_response(int status, json_object* value);
HttpResponse error_response(int status, const std::string& message);

}  // namespace raspi0
