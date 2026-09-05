#include "protocol.hpp"
#include <string>
#include <climits>
#include <sstream>

Command parse_command(const std::string& raw_msg) {
    std::stringstream ss(raw_msg);
    std::string action, extra;
    Command cmd;
    if (!(ss >> action)) { cmd.status = "ERROR: Empty command"; return cmd; }
    if (action == "LOGIN") {
        cmd.type = CmdType::LOGIN;
        if (!(ss >> cmd.username) || (ss >> extra)) { cmd.status = "ERROR: Invalid LOGIN command"; return cmd; }
    } else if (action == "BUY" || action == "SELL") {
        long long temp_qty, temp_price;
        cmd.type = (action == "BUY") ? CmdType::BUY : CmdType::SELL;
        if (!(ss >> cmd.instrument >> temp_qty >> temp_price) || (ss >> extra)) { cmd.status = "ERROR: Invalid " + action + " command"; return cmd; }
        if (temp_qty > INT_MAX || temp_price > INT_MAX) { cmd.status = "ERROR: Quantity or price exceeds maximum allowed limits"; return cmd; }
        if (temp_qty <= 0 || temp_price <= 0) { cmd.status = "ERROR: Invalid quantity or price"; return cmd; }
        cmd.quantity = static_cast<int>(temp_qty);
        cmd.price = static_cast<int>(temp_price);
    } else if (action == "CANCEL") {
        cmd.type = CmdType::CANCEL;
        if (!(ss >> cmd.id) || (ss >> extra)) { cmd.status = "ERROR: Invalid CANCEL command"; return cmd; }
        if (cmd.id < 0) { cmd.status = "ERROR: Invalid order ID"; return cmd; }
    } else if (action == "QUIT") {
        cmd.type = CmdType::QUIT;
        if(ss >> extra) { cmd.status = "ERROR: Invalid QUIT command"; return cmd; }
    } else if (action == "SUBSCRIBE" || action == "UNSUBSCRIBE") {
        cmd.type = (action == "SUBSCRIBE") ? CmdType::SUBSCRIBE : CmdType::UNSUBSCRIBE;
        if (!(ss >> cmd.instrument) || (ss >> extra)) { cmd.status = "ERROR: Invalid " + action + " command"; return cmd; }
        if (cmd.instrument != "JNST" && cmd.instrument != "IMCT") { cmd.status = "ERROR: Invalid instrument"; return cmd; }
    } else { cmd.status = "ERROR: Invalid command"; return cmd; }
    cmd.status = "OK";
    return cmd;
}