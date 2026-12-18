#ifdef USE_POLL
#include "server_poll.hpp"
#else
#include "server.hpp"
#endif
#include <iostream>
#include <cstdlib>
#include <csignal>

static void handle_shutdown_signal(int) {
    g_shutdown_requested = 1;
}

int main(int argc, char* argv[]) {
    std::cout.setf(std::ios::unitbuf);
    signal(SIGPIPE, SIG_IGN); // don't die when a client disconnects
    signal(SIGINT, handle_shutdown_signal);   
    signal(SIGTERM, handle_shutdown_signal);
    if (argc < 3) {
        std::cerr << "Usage: " << argv[0] << " <host> <port>\n";
        return 1;
    }
    std::string host = argv[1];
    char* end = nullptr;
    long port = std::strtol(argv[2], &end, 10);
    if (end == argv[2] || *end != '\0' || port < 1 || port > 65535) {
        std::cerr << "[Error] Invalid port: " << argv[2] << "\n";
        return 1;
    }
    std::cout << "Starting Exchange Server...\n";
    ExchangeServer server(host, static_cast<int>(port));
    try {
        server.run();
    } catch (const std::exception& e) {
        std::cerr << "[Error] Exception: " << e.what() << "\n";
    }
    return 0;
}
