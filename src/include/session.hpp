#pragma once
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "protocol.hpp"

struct Session {
    int fd = -1;
    ClientRole role = ClientRole::UNKNOWN;
    long long connection_id = 0;
    std::string username = ""; 
    std::unordered_set<std::string> subscriptions;
};

class SessionManager {
public:
    void add_client(int fd, long long connection_id);
    void remove_client(int fd);
    std::string login_trader(Session* session, const std::string& username);
    std::string subscribe(Session* session, const std::string& instrument);
    std::string unsubscribe(Session* session, const std::string& instrument);
    Session* get_session(int fd);
    std::unordered_set<int>* get_subscribers(const std::string& instrument);
private:
    std::unordered_map<int, Session> clients;
    std::unordered_set<std::string> active_usernames;
    std::unordered_map<std::string, std::unordered_set<int>> instrument_subscribers;
};