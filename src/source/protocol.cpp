#include "protocol.hpp"
#include <string>
#include <climits>
#include <sstream>

// digits only
static bool parse_number(const std::string& token, long long& out) {
    if (token.empty()) return false;
    out = 0;
    for (char c : token) {
        if (c < '0' || c > '9') return false;
        if (out <= INT_MAX) out = out * 10 + (c - '0');
    }
    return true;
}

static bool is_valid_instrument(const std::string& instrument) {
    return instrument == "JNST" || instrument == "IMCT";
}

Command parse_command(const std::string& raw_msg) {
    std::stringstream ss(raw_msg);
    std::string action, extra;
    Command cmd;
    if (!(ss >> action)) { cmd.status = "ERROR Empty command"; return cmd; }
    if (action == "LOGIN") {
        cmd.type = CmdType::LOGIN;
        if (!(ss >> cmd.username) || (ss >> extra)) { cmd.status = "ERROR Invalid LOGIN command"; return cmd; }
    } else if (action == "BUY" || action == "SELL") {
        std::string qty_token, price_token;
        long long temp_qty, temp_price;
        cmd.type = (action == "BUY") ? CmdType::BUY : CmdType::SELL;
        if (!(ss >> cmd.instrument >> qty_token >> price_token) || (ss >> extra)) { cmd.status = "ERROR Invalid " + action + " command"; return cmd; }
        if (!is_valid_instrument(cmd.instrument)) { cmd.status = "ERROR Invalid instrument"; return cmd; }
        if (!parse_number(qty_token, temp_qty) || !parse_number(price_token, temp_price) ||
            temp_qty < 1 || temp_qty > INT_MAX || temp_price < 1 || temp_price > INT_MAX) {
            cmd.status = "ERROR Quantity and price must be integers from 1 to 2147483647"; return cmd;
        }
        cmd.quantity = static_cast<int>(temp_qty);
        cmd.price = static_cast<int>(temp_price);
    } else if (action == "CANCEL") {
        cmd.type = CmdType::CANCEL;
        std::string id_token;
        long long temp_id;
        if (!(ss >> id_token) || (ss >> extra)) { cmd.status = "ERROR Invalid CANCEL command"; return cmd; }
        if (!parse_number(id_token, temp_id) || temp_id > INT_MAX) { cmd.status = "ERROR Invalid order ID"; return cmd; }
        cmd.id = static_cast<int>(temp_id);
    } else if (action == "QUIT") {
        cmd.type = CmdType::QUIT;
        if(ss >> extra) { cmd.status = "ERROR Invalid QUIT command"; return cmd; }
    } else if (action == "SUBSCRIBE" || action == "UNSUBSCRIBE") {
        cmd.type = (action == "SUBSCRIBE") ? CmdType::SUBSCRIBE : CmdType::UNSUBSCRIBE;
        if (!(ss >> cmd.instrument) || (ss >> extra)) { cmd.status = "ERROR Invalid " + action + " command"; return cmd; }
        if (!is_valid_instrument(cmd.instrument)) { cmd.status = "ERROR Invalid instrument"; return cmd; }
    } else { cmd.status = "ERROR Invalid command"; return cmd; }
    cmd.status = "OK";
    return cmd;
}
