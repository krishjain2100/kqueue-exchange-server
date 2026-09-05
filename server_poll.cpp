#include "server.hpp"
#include "protocol.hpp"
#include "order_book.hpp"
#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>

ExchangeServer::ExchangeServer(int port) {
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) { std::cerr << "Failed to create socket.\n";  exit(1); }
    int flags = fcntl(server_fd, F_GETFL, 0);
    if (flags == -1 || fcntl(server_fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        std::cerr << "[Error] Failed to set server_fd non-blocking.\n"; exit(1);
    }
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);
    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) { std::cerr << "[Error] Bind failed.\n";  exit(1); }
    if (listen(server_fd, 4096) < 0) {  std::cerr << "[Error] Listen failed.\n"; exit(1); }
    fds.push_back({server_fd, POLLIN, 0});
    std::cout << "Exchange Server running on port " << port << "...\n";
}

void ExchangeServer::run() {
    while (true) {
        int count = poll(fds.data(), fds.size(), -1);
        if (count < 0) { std::cerr << "[Error] Poll error\n"; break; }
        for (int i = fds.size() - 1; i >= 1; --i) {
            if (fds[i].revents & POLLOUT) flush_outbound(i);
            if (fds[i].revents & POLLIN) handle_client(i);
        }
        if (fds[0].revents & POLLIN) accept_connection();
    }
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
    if (client_fd >= 0) {
        int small_buf = 4096;
        // Shrink OS buffers to 4KB each (8KB total per client)
        // 70,000 connections * 8KB = ~560 MB of RAM (Easily fits in a 2GB VM)
        if (setsockopt(client_fd, SOL_SOCKET, SO_RCVBUF, &small_buf, sizeof(small_buf)) < 0 ||
            setsockopt(client_fd, SOL_SOCKET, SO_SNDBUF, &small_buf, sizeof(small_buf)) < 0) {
            std::cerr << "[WARNING] Could not shrink buffers for FD " << client_fd << "\n";
        }
        int flags = fcntl(client_fd, F_GETFL, 0);
        if (flags == -1 || fcntl(client_fd, F_SETFL, flags | O_NONBLOCK) == -1) {
            std::cerr << "[Error] fcntl failed for FD " << client_fd << ", closing.\n";
            close(client_fd);
            return;
        }
        fds.push_back({client_fd, POLLIN, 0});
        fd_to_index[client_fd] = fds.size() - 1;   
        client_buffers[client_fd] = "";
        outbound_buffers[client_fd] = "";   
        session_manager.add_client(client_fd, next_connection_id++);
        std::cout << "Client connected. FD: " << client_fd << "\n";
    }
}

void ExchangeServer::disconnect_client(int fd_index) {
    int client_fd = fds[fd_index].fd;
    shutdown(client_fd, SHUT_RDWR);
    close(client_fd);
    client_buffers.erase(client_fd);
    outbound_buffers.erase(client_fd); 
    session_manager.remove_client(client_fd);
    size_t last = fds.size() - 1;
    if (fd_index != (int)last) {
        fds[fd_index] = fds[last];
        fd_to_index[fds[fd_index].fd] = fd_index;   
    }
    fds.pop_back();
    fd_to_index.erase(client_fd);
}

void ExchangeServer::handle_client(int fd_index) {
    int client_fd = fds[fd_index].fd;
    char temp_buf[2048];
    int bytes_read = recv(client_fd, temp_buf, sizeof(temp_buf), 0);
    if (bytes_read < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) { return; } // spurious wakeup / nothing actually available right now, not a disconnect
        std::cout << "Client disconnected abnormally (recv error). FD: " << client_fd << "\n";
        disconnect_client(fd_index);
        return;
    }
    if (bytes_read == 0) {
        std::cout << "Client disconnected abnormally. FD: " << client_fd << "\n";
        disconnect_client(fd_index);
        return;
    }
    client_buffers[client_fd].append(temp_buf, bytes_read);
    size_t pos;
    while ((pos = client_buffers[client_fd].find('\n')) != std::string::npos) {
        std::string msg = client_buffers[client_fd].substr(0, pos);
        client_buffers[client_fd].erase(0, pos + 1);
        if (!process_message(client_fd, msg)) {
            std::cout << "Graceful disconnect. FD: " << client_fd << "\n";
            disconnect_client(fd_index);
            return;
        }
    }
    if (client_buffers[client_fd].length() > 8192) {
        std::cout << "Buffer overflow. Booting FD: " << client_fd << "\n";
        disconnect_client(fd_index);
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
            std::string qty = std::to_string(trade.quantity);
            std::string price = std::to_string(trade.price);
            std::string suffix = trade.instrument + " " + qty + " " + price;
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
    Command cmd = parse_command(msg);
    if (cmd.status != "OK") {
        send_response(client_fd, cmd.status);
        return true; // Continue processing further messages
    }
    Session* session = session_manager.get_session(client_fd);
    if (!session) {
        std::cerr << "[WARNING] This should not happen. FD: " << client_fd << "\n";
        return true; // Ignore messages from disconnected clients
    }
    switch (cmd.type) {
        case CmdType::LOGIN:
            send_response(client_fd, session_manager.login_trader(session, cmd.username));  break;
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

void ExchangeServer::flush_outbound(int fd_index) {
    int client_fd = fds[fd_index].fd;
    auto it = outbound_buffers.find(client_fd);
    if (it == outbound_buffers.end() || it->second.empty()) { fds[fd_index].events &= ~POLLOUT;  return; } // no data to send
    std::string& buf = it->second;
    size_t sent_total = 0;
    while (sent_total < buf.size()) {
        ssize_t n = send(client_fd, buf.data() + sent_total, buf.size() - sent_total, 0);
        if (n > 0) {sent_total += n; continue; }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) { break; }  // kernel buffer full — stop for now, rest stays queued
        // n == 0, or a real error (EPIPE, ECONNRESET, etc.) — treat as dead connection
        buf.erase(0, sent_total);
        fds[fd_index].events &= ~POLLOUT;
        // caller loop will pick up the failure on the next recv() and disconnect;
        // we don't disconnect_client() directly here since fds[] indices can shift
        return;
    }
    buf.erase(0, sent_total);
    if (buf.empty()) fds[fd_index].events &= ~POLLOUT;
    else fds[fd_index].events |= POLLOUT; // still have bytes left — ask poll() to tell us when writable again
}

void ExchangeServer::send_response(int client_fd, const std::string& msg) {
    if (msg.empty()) return;
    if (client_fd < 0) { std::cerr << "[WARNING] Attempted to send to invalid FD: " << client_fd << "\n"; return; }
    auto buf_it = outbound_buffers.find(client_fd);
    if (buf_it == outbound_buffers.end()) return; // client gone, ignore
    buf_it->second += msg + "\n";
    auto idx_it = fd_to_index.find(client_fd);
    if (idx_it != fd_to_index.end())  flush_outbound(idx_it->second); 
}