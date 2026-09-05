#include "session.hpp"
#include <iostream>

void SessionManager::add_client(int fd, long long connection_id) {
    clients[fd] = Session{fd, ClientRole::UNKNOWN, connection_id, "", {}};
}

void SessionManager::remove_client(int fd) {
    auto it = clients.find(fd);
    if (it == clients.end()) { std::cerr << "[WARNING] Attempted to remove non-existent client FD: " << fd << "\n"; return; }
    if (it->second.role == ClientRole::TRADER && !it->second.username.empty()) active_usernames.erase(it->second.username);
    if (it->second.role == ClientRole::MARKET_DATA) {
        for (const auto& instrument : it->second.subscriptions) {
            auto subs = instrument_subscribers.find(instrument);
            if(subs != instrument_subscribers.end()) subs->second.erase(fd);
        }
    }
    clients.erase(it);
}

std::string SessionManager::login_trader(Session* session, const std::string& username) {
    if (!session) return "ERROR Invalid session";
    if (session->role == ClientRole::TRADER) { return "ERROR Already logged in"; }
    if (session->role == ClientRole::MARKET_DATA) { return "ERROR Already subscribed as market data client"; }
    if (username.empty()) { return "ERROR Username cannot be empty"; }
    if (active_usernames.find(username) != active_usernames.end()) { return "ERROR Username already in use"; }
    session->role = ClientRole::TRADER;
    session->username = username;
    active_usernames.insert(username);
    return "OK";
}

std::string SessionManager::subscribe(Session* session, const std::string& instrument) {
    if (!session) return "ERROR Invalid session";
    if (session->role == ClientRole::UNKNOWN) { session->role = ClientRole::MARKET_DATA; }
    else if (session->role != ClientRole::MARKET_DATA) { return "ERROR Not a market data client"; }
    session->subscriptions.insert(instrument);
    instrument_subscribers[instrument].insert(session->fd);
    return "OK";
}

std::string SessionManager::unsubscribe(Session* session, const std::string& instrument) {
    if (!session) return "ERROR Invalid session";
    if (session->role != ClientRole::MARKET_DATA) { return "ERROR Not a market data client"; }
    auto sub_it = session->subscriptions.find(instrument);
    if(sub_it == session->subscriptions.end()) { return "ERROR Not subscribed to instrument"; }
    session->subscriptions.erase(sub_it);
    auto it = instrument_subscribers.find(instrument);
    if (it != instrument_subscribers.end()) it->second.erase(session->fd);
    return "OK";
}

Session* SessionManager::get_session(int fd) {
    auto it = clients.find(fd);
    return (it != clients.end()) ? &(it->second) : nullptr;
}

std::unordered_set<int>* SessionManager::get_subscribers(const std::string& instrument) {
    auto it = instrument_subscribers.find(instrument);
    if (it == instrument_subscribers.end()) return nullptr;
    return &(it->second);
}