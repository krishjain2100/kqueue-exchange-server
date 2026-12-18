#include "client_common.hpp"
#include <iostream>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <poll.h>

// handles partial sends
static bool send_all(int sock, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        ssize_t n = send(sock, data.data() + sent, data.size() - sent, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { perror("send"); return false; }
        sent += n;
    }
    return true;
}

static bool is_quit(const std::string& line) {
    size_t start = line.find_first_not_of(" \t\r");
    if (start == std::string::npos) return false;
    size_t end = line.find_last_not_of(" \t\r");
    return line.substr(start, end - start + 1) == "QUIT";
}

int run_client(int argc, char* argv[], const std::string& arg_name, const std::string& first_command) {
    if (argc < 3) { std::cerr << "Usage: " << argv[0] << " <IP> <PORT> [" << arg_name << "]\n"; return 1; }
    signal(SIGPIPE, SIG_IGN);
    char* end = nullptr;
    long port = std::strtol(argv[2], &end, 10);
    if (end == argv[2] || *end != '\0' || port < 1 || port > 65535) { std::cerr << "Invalid port: " << argv[2] << "\n"; return 1; }
    struct sockaddr_in serv_addr = {};
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, argv[1], &serv_addr.sin_addr) <= 0) { std::cerr << "Invalid IP address: " << argv[1] << "\n"; return 1; }
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { perror("socket"); return 1; }
    if (connect(sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) { perror("connect"); close(sock); return 1; }
    if (argc >= 4 && !send_all(sock, first_command + " " + argv[3] + "\n")) { close(sock); return 1; }

    struct pollfd fds[2];
    fds[0].fd = STDIN_FILENO;
    fds[0].events = POLLIN;
    fds[1].fd = sock;
    fds[1].events = POLLIN;
    char buffer[4096];
    std::string pending_input;
    while (true) {
        if (poll(fds, 2, -1) < 0) {
            if (errno == EINTR) continue;
            perror("poll");
            break;
        }
        if (fds[1].revents) {
            ssize_t bytes_read = recv(sock, buffer, sizeof(buffer), 0);
            if (bytes_read <= 0) { std::cout << "\n[Server disconnected]\n"; break; }
            std::cout.write(buffer, bytes_read);
            std::cout.flush();
        }
        if (fds[0].fd >= 0 && fds[0].revents) {
            ssize_t bytes_read = read(STDIN_FILENO, buffer, sizeof(buffer));
            bool quitting = false;
            if (bytes_read > 0) {
                pending_input.append(buffer, bytes_read);
            } else {
                fds[0].fd = -1; // EOF
                if (!pending_input.empty()) pending_input += "\n";
                // Ctrl+D quits, piped input stays connected
                if (isatty(STDIN_FILENO)) pending_input += "QUIT\n";
            }
            size_t pos;
            while (!quitting && (pos = pending_input.find('\n')) != std::string::npos) {
                std::string line = pending_input.substr(0, pos);
                pending_input.erase(0, pos + 1);
                if (!send_all(sock, line + "\n")) { close(sock); return 1; }
                quitting = is_quit(line);
            }
            if (quitting) {
                fds[0].fd = -1;
                shutdown(sock, SHUT_WR); // half close
            }
        }
    }
    close(sock);
    return 0;
}
