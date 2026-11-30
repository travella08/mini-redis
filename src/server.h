#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

#include "store.h"

class Server {
public:
    explicit Server(uint16_t port);
    ~Server();

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    void run();

private:
    struct Client {
        std::string in;
        std::string out;
        bool closing = false;
    };

    void accept_clients();
    void read_from(int fd);
    void write_to(int fd);
    void handle_commands(Client& client);
    void close_client(int fd);

    uint16_t port_;
    int listen_fd_ = -1;
    Store store_;
    std::unordered_map<int, Client> clients_;
};
