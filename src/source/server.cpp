#include "server.hpp"
#include "protocol.hpp"
#include "order_book.hpp"
#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>

static const int MAX_EVENTS = 1024;
volatile sig_atomic_t g_shutdown_requested = 0;

void ExchangeServer::set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        std::cerr << "[Error] fcntl non-blocking failed for FD " << fd << "\n";
    }
}

ExchangeServer::ExchangeServer(const std::string& host, int port) {
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) { std::cerr << "Failed to create socket.\n"; exit(1); }
    set_nonblocking(server_fd);
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    if (inet_pton(AF_INET, host.c_str(), &address.sin_addr) <= 0) {
        std::cerr << "[Error] Invalid host address: " << host << "\n";
        exit(1);
    }
    address.sin_port = htons(port);
    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) { std::cerr << "[Error] Bind failed.\n"; exit(1); }
    if (listen(server_fd, 4096) < 0) { std::cerr << "[Error] Listen failed.\n"; exit(1); }

    kq = kqueue();
    if (kq < 0) { std::cerr << "[Error] kqueue() failed.\n"; exit(1); }
    struct kevent change;
    EV_SET(&change, server_fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
    if (kevent(kq, &change, 1, NULL, 0, NULL) < 0) { std::cerr << "[Error] Failed to register server_fd.\n"; exit(1); }
    std::cout << "Exchange Server running on " << host << ":" << port << "...\n";
}

void ExchangeServer::run() {
    struct kevent events[MAX_EVENTS];
    while (!g_shutdown_requested) {
        struct timespec timeout = {1, 0}; // 1sec + 0nsec timeout to allow periodic shutdown checks
        int n = kevent(kq, NULL, 0, events, MAX_EVENTS, &timeout);
        if (n < 0) {
            if (errno == EINTR) continue;   // interrupted by a signal, just retry so we can check g_shutdown_requested
            std::cerr << "[Error] kevent() wait failed\n";
            break;
        }
        for (int i = 0; i < n; ++i) {
            int fd = (int)events[i].ident;

            if (fd == server_fd) {
                int pending = (int)events[i].data;
                for (int j = 0; j < pending; ++j) accept_connection();
                continue;
            }
            try {
                // Guard: this fd may have already been disconnected earlier in this
                // same batch (e.g. a READ event closed it before we reach its WRITE
                // event later in `events[]`). client_buffers presence == "still active".
                if (client_buffers.find(fd) == client_buffers.end()) continue;
                if (events[i].filter == EVFILT_READ)  handle_client(fd);
                // Re-check: handle_client above may have just disconnected this fd.
                if (client_buffers.find(fd) == client_buffers.end()) continue;
                if (events[i].filter == EVFILT_WRITE) flush_outbound(fd);
            } catch (const std::exception& e) {
                std::cerr << "[Error] Exception while handling FD " << fd << ": " << e.what() << "\n";
                if (client_buffers.find(fd) != client_buffers.end()) disconnect_client(fd);
            }
        }
    }
    shutdown_server();
}

void ExchangeServer::shutdown_server() {   // NEW
    std::cout << "\n[Shutdown] Closing " << client_buffers.size() << " client connection(s)...\n";
    std::vector<int> live_fds;
    live_fds.reserve(client_buffers.size());
    for (const auto& [fd, _] : client_buffers) live_fds.push_back(fd);
    for (int fd : live_fds) disconnect_client(fd); 
    close(server_fd);
    close(kq);
    std::cout << "[Shutdown] Cleanup complete.\n";
}

void ExchangeServer::accept_connection() {
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);
    int client_fd = accept(server_fd, (struct sockaddr*)&client_addr, &client_len);
    if (client_fd < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) return;  // queue drained, not an error
        std::cerr << "[Error] accept() failed, errno=" << errno << "\n";
        return;
    }

    int small_buf = 4096;
    if (setsockopt(client_fd, SOL_SOCKET, SO_RCVBUF, &small_buf, sizeof(small_buf)) < 0 ||
        setsockopt(client_fd, SOL_SOCKET, SO_SNDBUF, &small_buf, sizeof(small_buf)) < 0) {
        std::cerr << "[WARNING] Could not shrink buffers for FD " << client_fd << "\n";
    }
    set_nonblocking(client_fd);

    struct kevent change;
    EV_SET(&change, client_fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
    if (kevent(kq, &change, 1, NULL, 0, NULL) < 0) {
        std::cerr << "[Error] Failed to register client FD " << client_fd << " with kqueue.\n";
        close(client_fd);
        return;
    }

    client_buffers[client_fd] = "";
    outbound_buffers[client_fd] = "";
    session_manager.add_client(client_fd, next_connection_id++);
    std::cout << "Client connected. FD: " << client_fd << "\n";
}

// Toggle whether we're watching this fd for writability.
void ExchangeServer::watch_write(int client_fd, bool enable) {
    struct kevent change;
    EV_SET(&change, client_fd, EVFILT_WRITE, enable ? EV_ADD : EV_DELETE, 0, 0, NULL);
    // EV_DELETE on a filter that isn't registered returns ENOENT — harmless, ignore it.
    kevent(kq, &change, 1, NULL, 0, NULL);
}

void ExchangeServer::disconnect_client(int client_fd) {
    // Closing the fd automatically removes ALL its kqueue registrations
    // (both EVFILT_READ and EVFILT_WRITE, if present) — no explicit EV_DELETE needed.
    shutdown(client_fd, SHUT_RDWR);
    close(client_fd);
    client_buffers.erase(client_fd);
    outbound_buffers.erase(client_fd);
    session_manager.remove_client(client_fd);
}

void ExchangeServer::handle_client(int client_fd) {
    char temp_buf[2048];
    int bytes_read = recv(client_fd, temp_buf, sizeof(temp_buf), 0);
    if (bytes_read < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) return;
        if (errno == ECONNRESET) std::cout << "Client sent RST (connection reset). FD: " << client_fd << "\n";
        else std::cout << "Client connection error (errno=" << errno << "). FD: " << client_fd << "\n";
        disconnect_client(client_fd);
        return;
    }
    if (bytes_read == 0) {
        std::cout << "Client closed connection (FIN received). FD: " << client_fd << "\n";
        disconnect_client(client_fd);
        return;
    }
    client_buffers[client_fd].append(temp_buf, bytes_read);
    size_t pos;
    while ((pos = client_buffers[client_fd].find('\n')) != std::string::npos) {
        std::string msg = client_buffers[client_fd].substr(0, pos);
        client_buffers[client_fd].erase(0, pos + 1);
        if (!process_message(client_fd, msg)) {
            std::cout << "Graceful disconnect. FD: " << client_fd << "\n";
            disconnect_client(client_fd);
            return;
        }
    }
    if (client_buffers[client_fd].length() > 8192) {
        std::cout << "Oversized unterminated message. Booting FD: " << client_fd << "\n";
        disconnect_client(client_fd);
        return;
    }
}

void ExchangeServer::handle_buy_sell(Session* session, int client_fd, Command* cmd) {
    if (!session || session->role == ClientRole::UNKNOWN) {
        send_response(client_fd, "ERROR Not logged in as trader");
    } else if (session->role == ClientRole::MARKET_DATA) {
        send_response(client_fd, "ERROR Market data clients cannot place orders");
    } else {
        bool is_buy = (cmd->type == CmdType::BUY);
        Order* order = order_book.add_order(client_fd, session->connection_id, is_buy, cmd->instrument, cmd->quantity, cmd->price);
        send_response(client_fd, "ORDER_ACCEPTED " + std::to_string(order->order_id));
        auto trades = order_book.match_orders(order);
        for (const auto& trade : trades) {
            std::string suffix = trade.instrument + " " + std::to_string(trade.quantity) + " " + std::to_string(trade.price);
            Session* buyer = session_manager.get_session(trade.buyer_fd);
            Session* seller = session_manager.get_session(trade.seller_fd);
            if (buyer && buyer->connection_id == trade.buyer_connection_id) send_response(trade.buyer_fd, "BOUGHT " + suffix);
            if (seller && seller->connection_id == trade.seller_connection_id) send_response(trade.seller_fd, "SOLD " + suffix);
            std::string trade_msg = "TRADE " + suffix;
            if (auto subscribers = session_manager.get_subscribers(trade.instrument)) {
                for (auto sub_fd : *subscribers) send_response(sub_fd, trade_msg);
            }
        }
    }
}

bool ExchangeServer::process_message(int client_fd, const std::string& msg) {
    // std::cout << "[FD: " << client_fd << "] Reassembled message: \"" << msg << "\"\n";
    Command cmd = parse_command(msg);
    if (cmd.status != "OK") {
        send_response(client_fd, cmd.status);
        return true;
    }
    Session* session = session_manager.get_session(client_fd);
    if (!session) {
        std::cerr << "[WARNING] This should not happen. FD: " << client_fd << "\n";
        return true;
    }
    switch (cmd.type) {
        case CmdType::LOGIN:
            send_response(client_fd, session_manager.login_trader(session, cmd.username)); break;
        case CmdType::CANCEL:
            send_response(client_fd, order_book.cancel_order(session, cmd.id)); break;
        case CmdType::SUBSCRIBE:
            send_response(client_fd, session_manager.subscribe(session, cmd.instrument)); break;
        case CmdType::UNSUBSCRIBE:
            send_response(client_fd, session_manager.unsubscribe(session, cmd.instrument)); break;
        case CmdType::BUY:
        case CmdType::SELL:
            handle_buy_sell(session, client_fd, &cmd); break;
        case CmdType::QUIT:
            send_response(client_fd, "OK"); return false;
    }
    return true;
}

void ExchangeServer::flush_outbound(int client_fd) {
    auto it = outbound_buffers.find(client_fd);
    if (it == outbound_buffers.end() || it->second.empty()) {
        watch_write(client_fd, false);
        return;
    }
    std::string& buf = it->second;
    size_t sent_total = 0;
    while (sent_total < buf.size()) {
        ssize_t n = send(client_fd, buf.data() + sent_total, buf.size() - sent_total, 0);
        if (n > 0) { sent_total += n; continue; }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        // n == 0 or a real error — dead connection. Let the next recv() confirm and clean up.
        buf.erase(0, sent_total);
        watch_write(client_fd, false);
        return;
    }
    buf.erase(0, sent_total);
    watch_write(client_fd, !buf.empty());   // keep watching only if bytes remain
}

void ExchangeServer::send_response(int client_fd, const std::string& msg) {
    if (msg.empty() || client_fd < 0) return;
    auto buf_it = outbound_buffers.find(client_fd);
    if (buf_it == outbound_buffers.end()) return;   // client gone, ignore
    buf_it->second += msg + "\n";
    flush_outbound(client_fd);   // opportunistic immediate attempt; kqueue tells us later if more is needed
}