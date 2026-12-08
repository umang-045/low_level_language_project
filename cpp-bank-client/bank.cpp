#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

class RedisTcpClient {
public:
    RedisTcpClient(std::string host, int port) : host_(std::move(host)), port_(port) {}

    ~RedisTcpClient() {
        if (fd_ >= 0) close(fd_);
    }

    bool connect_server() {
        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (fd_ < 0) {
            perror("socket");
            return false;
        }

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<uint16_t>(port_));
        if (inet_pton(AF_INET, host_.c_str(), &addr.sin_addr) <= 0) {
            std::cerr << "Invalid IP: " << host_ << "\n";
            return false;
        }

        if (connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
            perror("connect");
            return false;
        }
        return true;
    }

    std::string send_cmd(const std::vector<std::string>& args) {
        std::string req = "*" + std::to_string(args.size()) + "\r\n";
        for (const auto& a : args) {
            req += "$" + std::to_string(a.size()) + "\r\n" + a + "\r\n";
        }

        size_t sent = 0;
        while (sent < req.size()) {
            ssize_t n = send(fd_, req.data() + sent, req.size() - sent, 0);
            if (n <= 0) {
                perror("send");
                return "";
            }
            sent += static_cast<size_t>(n);
        }

        char buf[4096];
        ssize_t n = recv(fd_, buf, sizeof(buf) - 1, 0);
        if (n <= 0) return "";
        buf[n] = '\0';
        return std::string(buf, static_cast<size_t>(n));
    }

    static bool parse_bulk(const std::string& resp, std::string& out) {
        if (resp.rfind("$-1\r\n", 0) == 0) {
            out.clear();
            return false;
        }
        if (resp.empty() || resp[0] != '$') return false;
        auto crlf1 = resp.find("\r\n");
        if (crlf1 == std::string::npos) return false;
        int len = std::atoi(resp.substr(1, crlf1 - 1).c_str());
        size_t start = crlf1 + 2;
        if (len < 0 || start + static_cast<size_t>(len) > resp.size()) return false;
        out = resp.substr(start, static_cast<size_t>(len));
        return true;
    }

private:
    std::string host_;
    int port_;
    int fd_ = -1;
};

static bool account_exists(RedisTcpClient& r, const std::string& acct) {
    std::string raw = r.send_cmd({"EXISTS", "acct:" + acct});
    return raw.find(":1") != std::string::npos;
}

static long long get_balance(RedisTcpClient& r, const std::string& acct) {
    std::string raw = r.send_cmd({"GET", "acct:" + acct});
    std::string val;
    if (!RedisTcpClient::parse_bulk(raw, val) || val.empty()) return 0;
    return std::atoll(val.c_str());
}

static void print_help() {
    std::cout << "Commands:\n"
              << "  open <acct> <initial_balance>\n"
              << "  deposit <acct> <amount>\n"
              << "  withdraw <acct> <amount>\n"
              << "  transfer <from_acct> <to_acct> <amount>\n"
              << "  balance <acct>\n"
              << "  raw <REDIS_CMD...>\n"
              << "  help\n"
              << "  exit / quit\n";
}

int main() {
    RedisTcpClient redis("127.0.0.1", 6379);
    if (!redis.connect_server()) {
        std::cerr << "Make sure ./mini_redis is running on 127.0.0.1:6379\n";
        return 1;
    }

    std::cout << "Connected to mini_redis over TCP (127.0.0.1:6379). Type 'help' for commands.\n";

    std::string line;
    while (true) {
        std::cout << "bank> " << std::flush;
        if (!std::getline(std::cin, line)) break;

        std::istringstream iss(line);
        std::string op;
        if (!(iss >> op)) continue;

        if (op == "exit" || op == "quit") {
            break;
        } else if (op == "help") {
            print_help();
        } else if (op == "open") {
            std::string acct;
            long long amt = 0;
            if (!(iss >> acct >> amt) || amt < 0) {
                std::cout << "Usage: open <acct> <non_negative_amount>\n";
                continue;
            }
            redis.send_cmd({"SET", "acct:" + acct, std::to_string(amt)});
            std::cout << "Opened " << acct << " with balance " << amt << "\n";
        } else if (op == "deposit") {
            std::string acct;
            long long amt = 0;
            if (!(iss >> acct >> amt) || amt <= 0) {
                std::cout << "Usage: deposit <acct> <positive_amount>\n";
                continue;
            }
            if (!account_exists(redis, acct)) {
                std::cout << "Account " << acct << " does not exist.\n";
                continue;
            }
            long long next = get_balance(redis, acct) + amt;
            redis.send_cmd({"SET", "acct:" + acct, std::to_string(next)});
            redis.send_cmd({"INCR", "tx:count"});
            std::cout << "Deposited +" << amt << " -> " << acct << " (balance: " << next << ")\n";
        } else if (op == "withdraw") {
            std::string acct;
            long long amt = 0;
            if (!(iss >> acct >> amt) || amt <= 0) {
                std::cout << "Usage: withdraw <acct> <positive_amount>\n";
                continue;
            }
            if (!account_exists(redis, acct)) {
                std::cout << "Account " << acct << " does not exist.\n";
                continue;
            }
            long long cur = get_balance(redis, acct);
            if (cur < amt) {
                std::cout << "Insufficient funds in " << acct << " (balance: " << cur << ")\n";
                continue;
            }
            long long next = cur - amt;
            redis.send_cmd({"SET", "acct:" + acct, std::to_string(next)});
            redis.send_cmd({"INCR", "tx:count"});
            std::cout << "Withdrew -" << amt << " <- " << acct << " (balance: " << next << ")\n";
        } else if (op == "transfer") {
            std::string from, to;
            long long amt = 0;
            if (!(iss >> from >> to >> amt) || amt <= 0 || from == to) {
                std::cout << "Usage: transfer <from_acct> <to_acct> <positive_amount>\n";
                continue;
            }
            if (!account_exists(redis, from) || !account_exists(redis, to)) {
                std::cout << "Both source and destination accounts must exist.\n";
                continue;
            }
            long long from_bal = get_balance(redis, from);
            if (from_bal < amt) {
                std::cout << "Insufficient funds in " << from << " (balance: " << from_bal << ")\n";
                continue;
            }
            long long to_bal = get_balance(redis, to);
            redis.send_cmd({"SET", "acct:" + from, std::to_string(from_bal - amt)});
            redis.send_cmd({"SET", "acct:" + to, std::to_string(to_bal + amt)});
            redis.send_cmd({"INCR", "tx:count"});
            redis.send_cmd({"SET", "tx:last", from + "->" + to + ":" + std::to_string(amt)});
            std::cout << "Transferred " << amt << " from " << from << " to " << to << "\n";
        } else if (op == "balance") {
            std::string acct;
            if (!(iss >> acct)) {
                std::cout << "Usage: balance <acct>\n";
                continue;
            }
            if (!account_exists(redis, acct)) {
                std::cout << "Account " << acct << " does not exist.\n";
                continue;
            }
            std::cout << "Balance [" << acct << "] = " << get_balance(redis, acct) << "\n";
        } else if (op == "raw") {
            std::vector<std::string> args;
            std::string tok;
            while (iss >> tok) args.push_back(tok);
            if (args.empty()) {
                std::cout << "Usage: raw <COMMAND> [args...]\n";
                continue;
            }
            std::cout << redis.send_cmd(args);
        } else {
            std::cout << "Unknown command '" << op << "'. Type 'help'.\n";
        }
    }

    return 0;
}
