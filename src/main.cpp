// Simple CLI (REPL) for the key-value store.
#include <algorithm>
#include <iostream>
#include <sstream>
#include <string>

#include "kv_store.hpp"

static void print_help() {
    std::cout << "Commands:\n"
                 "  SET <key> <value> [ttl_seconds]   store a value (optional expiry)\n"
                 "  GET <key>                         fetch a value\n"
                 "  DEL <key>                         delete a key\n"
                 "  TTL <key>                         seconds left (-1 no expiry, -2 missing)\n"
                 "  SIZE                              number of stored entries\n"
                 "  HELP                              show this help\n"
                 "  EXIT                              quit\n";
}

int main() {
    kv::KVStore store(std::chrono::milliseconds(500));
    std::cout << "kvstore ready. Type HELP for commands.\n";

    std::string line;
    while (std::cout << "> " && std::getline(std::cin, line)) {
        std::istringstream in(line);
        std::string cmd;
        if (!(in >> cmd)) continue;
        std::transform(cmd.begin(), cmd.end(), cmd.begin(), ::toupper);

        if (cmd == "SET") {
            std::string key, value;
            long ttl = 0;
            if (!(in >> key >> value)) {
                std::cout << "ERR usage: SET <key> <value> [ttl_seconds]\n";
                continue;
            }
            if (in >> ttl && ttl < 0) {
                std::cout << "ERR ttl must be >= 0\n";
                continue;
            }
            store.set(key, value, ttl);
            std::cout << "OK\n";
        } else if (cmd == "GET") {
            std::string key;
            if (!(in >> key)) { std::cout << "ERR usage: GET <key>\n"; continue; }
            auto v = store.get(key);
            std::cout << (v ? *v : "(nil)") << "\n";
        } else if (cmd == "DEL") {
            std::string key;
            if (!(in >> key)) { std::cout << "ERR usage: DEL <key>\n"; continue; }
            std::cout << (store.del(key) ? "1" : "0") << "\n";
        } else if (cmd == "TTL") {
            std::string key;
            if (!(in >> key)) { std::cout << "ERR usage: TTL <key>\n"; continue; }
            std::cout << store.ttl(key) << "\n";
        } else if (cmd == "SIZE") {
            std::cout << store.size() << "\n";
        } else if (cmd == "HELP") {
            print_help();
        } else if (cmd == "EXIT" || cmd == "QUIT") {
            break;
        } else {
            std::cout << "ERR unknown command (try HELP)\n";
        }
    }
    return 0;
}
