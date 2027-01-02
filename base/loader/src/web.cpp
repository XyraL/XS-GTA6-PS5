#include "ol_loader/web.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace ol::loader {

Connection::~Connection() {
    if (isOpen()) {
        close(socket_);
    }
}

int Connection::open(const char *host, uint16_t port, int seconds) {
    addrinfo wanted = {};
    wanted.ai_family = AF_INET;
    wanted.ai_socktype = SOCK_STREAM;
    addrinfo *found = nullptr;
    char service[8];
    std::snprintf(service, sizeof service, "%u", static_cast<unsigned>(port));
    if (getaddrinfo(host, service, &wanted, &found) != 0 || !found) {
        return -1;
    }
    const int opened = socket(AF_INET, SOCK_STREAM, 0);
    const timeval patience = {.tv_sec = seconds, .tv_usec = 0};
    bool isConnected = false;
    if (opened >= 0) {
        setsockopt(opened, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof patience);
        setsockopt(opened, SOL_SOCKET, SO_SNDTIMEO, &patience, sizeof patience);
#ifdef SO_NOSIGPIPE
        const int on = 1;
        setsockopt(opened, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
        sockaddr_in address = {};
        std::memcpy(&address, found->ai_addr, sizeof address);
        address.sin_family = AF_INET;
        address.sin_port = htons(port); /* not every console fills it in */
        isConnected = connect(opened, reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0;
    }
    freeaddrinfo(found);
    if (!isConnected && opened >= 0) {
        close(opened);
    }
    return isConnected ? opened : -1;
}

bool Connection::send(std::string_view bytes) const {
#ifdef MSG_NOSIGNAL
    constexpr int flags = MSG_NOSIGNAL;
#else
    constexpr int flags = 0;
#endif
    while (!bytes.empty()) {
        const ssize_t sent = ::send(socket_, bytes.data(), bytes.size(), flags);
        if (sent <= 0) {
            return false;
        }
        bytes.remove_prefix(static_cast<size_t>(sent));
    }
    return true;
}

long Connection::receive(char *out, size_t size) const {
    return recv(socket_, out, size, 0);
}

void Connection::endSending() const {
    shutdown(socket_, SHUT_WR);
}

namespace {

/* The value of a line in the head of an answer, or nothing. */
std::optional<std::string_view> headLine(std::string_view head, std::string_view name) {
    while (!head.empty()) {
        const size_t end = head.find("\r\n");
        const std::string_view line = head.substr(0, end);
        if (line.size() > name.size() && line[name.size()] == ':' &&
            strncasecmp(line.data(), name.data(), name.size()) == 0) {
            std::string_view value = line.substr(name.size() + 1);
            while (!value.empty() && value.front() == ' ') {
                value.remove_prefix(1);
            }
            return value;
        }
        if (end == std::string_view::npos) {
            break;
        }
        head.remove_prefix(end + 2);
    }
    return std::nullopt;
}

} // namespace

std::optional<std::string> readPage(const std::string &host, uint16_t port, const std::string &path, size_t most) {
    constexpr int patience = 15; /* seconds */
    constexpr size_t longestHead = 16'384;
    constexpr size_t partSize = 16'384;
    const Connection site(Connection::open(host.c_str(), port, patience));
    if (!site.isOpen() ||
        !site.send("GET " + path + " HTTP/1.0\r\nHost: " + host + "\r\nAccept: */*\r\nConnection: close\r\n\r\n")) {
        return std::nullopt;
    }
    std::string all;
    size_t headSize = std::string::npos;
    std::string part(partSize, '\0');
    while (const long size = site.receive(part.data(), part.size())) {
        if (size < 0) {
            return std::nullopt;
        }
        all.append(part, 0, static_cast<size_t>(size));
        if (headSize == std::string::npos) {
            const size_t end = all.find("\r\n\r\n");
            headSize = end == std::string::npos ? end : end + 4;
        }
        if (all.size() > (headSize == std::string::npos ? longestHead : headSize + most)) {
            return std::nullopt;
        }
    }
    constexpr std::string_view good = " 200";
    constexpr size_t statusPlace = 8; /* behind HTTP/1.1 */
    if (headSize == std::string::npos || !all.starts_with("HTTP/1.") ||
        all.compare(statusPlace, good.size(), good) != 0) {
        return std::nullopt;
    }
    const std::string_view head = std::string_view(all).substr(0, headSize);
    const auto length = headLine(head, "Content-Length");
    const bool isCutOff =
        length && std::strtoull(std::string(*length).c_str(), nullptr, 10) != all.size() - headSize; // NOLINT
    if (isCutOff || headLine(head, "Transfer-Encoding")) {
        return std::nullopt;
    }
    all.erase(0, headSize);
    return all;
}

} // namespace ol::loader
