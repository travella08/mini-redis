#include "server.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "commands.h"
#include "resp.h"

namespace {

const size_t kMaxInputBuffer = 1024 * 1024 * 1024;

std::runtime_error sys_error(const std::string& what) {
    return std::runtime_error(what + ": " + std::strerror(errno));
}

void set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        throw sys_error("fcntl");
    }
}

}  // namespace

Server::Server(uint16_t port) : port_(port) {
    std::signal(SIGPIPE, SIG_IGN);

    listen_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd_ < 0) {
        throw sys_error("socket");
    }

    int yes = 1;
    setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port_);

    if (bind(listen_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        close(listen_fd_);
        throw sys_error("bind");
    }
    if (listen(listen_fd_, SOMAXCONN) < 0) {
        close(listen_fd_);
        throw sys_error("listen");
    }
    set_nonblocking(listen_fd_);
}

Server::~Server() {
    for (auto& [fd, client] : clients_) {
        close(fd);
    }
    if (listen_fd_ >= 0) {
        close(listen_fd_);
    }
}

void Server::run() {
    std::cout << "mini-redis listening on port " << port_ << std::endl;

    std::vector<pollfd> fds;
    while (true) {
        fds.clear();
        fds.push_back({listen_fd_, POLLIN, 0});
        for (auto& [fd, client] : clients_) {
            short events = client.closing ? 0 : POLLIN;
            if (!client.out.empty()) {
                events |= POLLOUT;
            }
            fds.push_back({fd, events, 0});
        }

        if (poll(fds.data(), fds.size(), -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw sys_error("poll");
        }

        if (fds[0].revents & POLLIN) {
            accept_clients();
        }

        for (size_t i = 1; i < fds.size(); i++) {
            int fd = fds[i].fd;
            short ready = fds[i].revents;
            if (ready == 0) {
                continue;
            }
            if (ready & (POLLERR | POLLNVAL)) {
                close_client(fd);
                continue;
            }
            if (ready & (POLLIN | POLLHUP)) {
                read_from(fd);
            }
            if (clients_.count(fd)) {
                write_to(fd);
            }
        }
    }
}

void Server::accept_clients() {
    while (true) {
        int fd = accept(listen_fd_, nullptr, nullptr);
        if (fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                std::cerr << "accept: " << std::strerror(errno) << "\n";
            }
            return;
        }
        set_nonblocking(fd);
        clients_.emplace(fd, Client{});
    }
}

void Server::read_from(int fd) {
    Client& client = clients_.at(fd);
    bool peer_closed = false;
    char buf[16 * 1024];

    while (true) {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n > 0) {
            client.in.append(buf, static_cast<size_t>(n));
            if (client.in.size() > kMaxInputBuffer) {
                close_client(fd);
                return;
            }
        } else if (n == 0) {
            peer_closed = true;
            break;
        } else if (errno == EINTR) {
            continue;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;
        } else {
            close_client(fd);
            return;
        }
    }

    handle_commands(client);

    if (peer_closed) {
        client.closing = true;
    }
}

void Server::handle_commands(Client& client) {
    while (!client.closing && !client.in.empty()) {
        resp::ParseResult parsed = resp::parse_command(client.in);
        if (parsed.status == resp::ParseStatus::Incomplete) {
            break;
        }
        if (parsed.status == resp::ParseStatus::Error) {
            client.out += resp::error("ERR " + parsed.error);
            client.closing = true;
            break;
        }
        client.in.erase(0, parsed.consumed);
        if (!parsed.args.empty()) {
            client.out += execute(store_, parsed.args);
        }
    }
}

void Server::write_to(int fd) {
    Client& client = clients_.at(fd);
    while (!client.out.empty()) {
        ssize_t n = write(fd, client.out.data(), client.out.size());
        if (n > 0) {
            client.out.erase(0, static_cast<size_t>(n));
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return;
        } else {
            close_client(fd);
            return;
        }
    }
    if (client.closing) {
        close_client(fd);
    }
}

void Server::close_client(int fd) {
    close(fd);
    clients_.erase(fd);
}
