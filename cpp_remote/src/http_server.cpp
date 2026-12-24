#include "raspi0/http_server.hpp"

#include "raspi0/json_utils.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cctype>
#include <cstring>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace raspi0 {
namespace {

constexpr std::size_t kMaxRequestBytes = 1024 * 1024;

HttpRequest read_request(int client) {
    std::string data;
    std::array<char, 4096> buffer{};
    std::size_t header_end = std::string::npos;
    std::size_t content_length = 0;
    while ((header_end = data.find("\r\n\r\n")) == std::string::npos) {
        const ssize_t received = recv(client, buffer.data(), buffer.size(), 0);
        if (received <= 0) throw std::runtime_error("incomplete request headers");
        data.append(buffer.data(), static_cast<std::size_t>(received));
        if (data.size() > kMaxRequestBytes) throw std::runtime_error("request headers too large");
    }

    const std::string headers = data.substr(0, header_end);
    std::istringstream lines(headers);
    HttpRequest request;
    std::string first_line;
    if (!std::getline(lines, first_line)) throw std::runtime_error("missing request line");
    if (!first_line.empty() && first_line.back() == '\r') first_line.pop_back();
    std::istringstream request_line(first_line);
    std::string version;
    if (!(request_line >> request.method >> request.path >> version) ||
        (version != "HTTP/1.0" && version != "HTTP/1.1")) {
        throw std::runtime_error("malformed request line");
    }

    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string name = line.substr(0, colon);
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (name == "content-length") {
            try {
                content_length = std::stoul(line.substr(colon + 1));
            } catch (...) {
                throw std::runtime_error("invalid Content-Length");
            }
        } else if (name == "transfer-encoding") {
            throw std::runtime_error("chunked request bodies are not supported");
        }
    }

    if (content_length > kMaxRequestBytes) throw std::runtime_error("request body too large");
    const std::size_t body_start = header_end + 4;
    while (data.size() - body_start < content_length) {
        const ssize_t received = recv(client, buffer.data(), buffer.size(), 0);
        if (received <= 0) throw std::runtime_error("incomplete request body");
        data.append(buffer.data(), static_cast<std::size_t>(received));
        if (data.size() > kMaxRequestBytes + body_start) throw std::runtime_error("request body too large");
    }
    request.body = data.substr(body_start, content_length);
    const auto query = request.path.find('?');
    if (query != std::string::npos) request.path.erase(query);
    return request;
}

const char* reason_phrase(int status) {
    switch (status) {
        case 200: return "OK";
        case 202: return "Accepted";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 409: return "Conflict";
        case 422: return "Unprocessable Entity";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "Error";
    }
}

void send_response(int client, const HttpResponse& response) {
    std::ostringstream header;
    header << "HTTP/1.1 " << response.status << ' ' << reason_phrase(response.status) << "\r\n"
           << "Content-Type: " << response.content_type << "\r\n"
           << "Content-Length: " << response.body.size() << "\r\n"
           << "Cache-Control: no-store\r\n"
           << "X-Content-Type-Options: nosniff\r\n"
           << "Connection: close\r\n\r\n";
    const std::string bytes = header.str() + response.body;
    std::size_t sent = 0;
    while (sent < bytes.size()) {
        const ssize_t count = send(client, bytes.data() + sent, bytes.size() - sent, MSG_NOSIGNAL);
        if (count <= 0) return;
        sent += static_cast<std::size_t>(count);
    }
}

void handle_client(int client, const HttpServer::Handler& handler) {
    try {
        send_response(client, handler(read_request(client)));
    } catch (const std::exception& error) {
        send_response(client, error_response(400, error.what()));
    }
    close(client);
}

}  // namespace

void HttpServer::run(int port, const Handler& handler) const {
    signal(SIGPIPE, SIG_IGN);
    const int server = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (server < 0) throw std::runtime_error(std::string("socket: ") + std::strerror(errno));
    int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    if (bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        const std::string error = std::strerror(errno);
        close(server);
        throw std::runtime_error("bind: " + error);
    }
    if (listen(server, 16) < 0) {
        const std::string error = std::strerror(errno);
        close(server);
        throw std::runtime_error("listen: " + error);
    }

    std::cout << "Serving on 0.0.0.0:" << port << '\n';
    while (true) {
        const int client = accept4(server, nullptr, nullptr, SOCK_CLOEXEC);
        if (client < 0) {
            if (errno == EINTR) continue;
            close(server);
            throw std::runtime_error(std::string("accept: ") + std::strerror(errno));
        }
        std::thread(handle_client, client, std::cref(handler)).detach();
    }
}

}  // namespace raspi0
