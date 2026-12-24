#include "raspi0/application.hpp"

#include "raspi0/json_utils.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace raspi0 {
namespace {

std::string content_type(const std::filesystem::path& path) {
    const auto extension = path.extension().string();
    if (extension == ".html") return "text/html; charset=utf-8";
    if (extension == ".css") return "text/css; charset=utf-8";
    if (extension == ".js") return "application/javascript; charset=utf-8";
    if (extension == ".png") return "image/png";
    return "application/octet-stream";
}

bool safe_asset_name(const std::string& name) {
    return !name.empty() &&
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") ==
            std::string::npos;
}

}  // namespace

Application::Application(const Options& options, hid::IHidDevice& device)
    : options_(options),
      harp_(device, options.data_dir / "harp_sequence.json"),
      spells_(device, options.data_dir / "spells.json") {}

HttpResponse Application::handle(const HttpRequest& request) {
    if (request.method == "GET") {
        if (request.path == "/") return static_file(options_.web_root / "index.html");
        if (request.path == "/gow3") return static_file(options_.web_root / "gow3.html");
        if (request.path == "/hogwarts-legacy") return static_file(options_.web_root / "hogwarts.html");
        if (request.path == "/hogwarts-legacy/edit") return static_file(options_.web_root / "edit.html");
        if (request.path == "/app.js") return static_file(options_.web_root / "app.js");
        if (request.path == "/style.css") return static_file(options_.web_root / "style.css");
        constexpr char icon_prefix[] = "/static/icons/";
        if (request.path.rfind(icon_prefix, 0) == 0) {
            const std::string name = request.path.substr(sizeof(icon_prefix) - 1);
            if (!safe_asset_name(name)) return error_response(400, "invalid asset path");
            return static_file(options_.web_root / "static/icons" / name);
        }
    }

    if (request.path.rfind("/api/gow3/", 0) == 0) {
        return harp_.handle(request);
    }
    if (request.path.rfind("/api/hogwarts-legacy/", 0) == 0) {
        return spells_.handle(request);
    }
    return error_response(404, "not found");
}

HttpResponse Application::static_file(const std::filesystem::path& path) const {
    std::ifstream input(path, std::ios::binary);
    if (!input) return error_response(404, "not found");
    HttpResponse response;
    response.content_type = content_type(path);
    response.body = {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    return response;
}

}  // namespace raspi0
