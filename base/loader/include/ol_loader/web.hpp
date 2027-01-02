#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ol::loader {

/* A connection that closes itself. */
class Connection {
  public:
    explicit Connection(int socket) : socket_(socket) {}
    Connection(const Connection &) = delete;
    Connection &operator=(const Connection &) = delete;
    ~Connection();

    /* By name or address. It may take a while, also to fail. */
    static int open(const char *host, uint16_t port, int seconds);

    [[nodiscard]] bool isOpen() const { return socket_ >= 0; }
    [[nodiscard]] bool send(std::string_view bytes) const;
    /* Returns how much came, 0 at the end and less when it failed. */
    [[nodiscard]] long receive(char *out, size_t size) const;
    void endSending() const;

  private:
    int socket_;
};

/* What a website answers, without encryption. Nothing when it fails, or when there is more than `most`. */
std::optional<std::string> readPage(const std::string &host, uint16_t port, const std::string &path, size_t most);

} // namespace ol::loader
