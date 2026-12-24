#pragma once

#include "raspi0/http_types.hpp"

#include <functional>

namespace raspi0 {

class HttpServer {
public:
    using Handler = std::function<HttpResponse(const HttpRequest&)>;

    void run(int port, const Handler& handler) const;
};

}  // namespace raspi0
