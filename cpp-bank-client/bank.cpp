#include <arpa/inet.h>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

namespace {

// ANSI colors for a crisp, high-contrast terminal demo
constexpr const char* RESET   = "\033[0m";
constexpr const char* BOLD    = "\033[1m";
constexpr const char* DIM     = "\033[2m";
constexpr const char* CYAN    = "\033[36m";
constexpr const char* GREEN   = "\033[32m";
constexpr const char* YELLOW  = "\033[33m";
constexpr const char* RED     = "\033[31m";
constexpr const char* MAGENTA = "\033[35m";
constexpr const char* BLUE    = "\033[34m";

class RedisClient {
public:
    RedisClient(std::string host, int port)
        : host_(std::move(host)), port_(port), fd_(-1) {}

    ~RedisClient() { disconnect(); }

    bool connectToServer() {
        disconnect();

        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (fd_ < 0) return false;

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<uint16_t>(port_));

        if (inet_pton(AF_INET, host_.c_str(), &addr.sin_addr) <= 0) {
            disconnect();
            return false;
        }

        if (connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
            disconnect();
            return false;
        }

        return true;
    }

    void disconnect() {
        if (fd_ >= 0) {
            close(fd_);
            fd_ = -1;
        }
    }

    bool isConnected() const { return fd_ >= 0; }

    // Sends a RESP array command (e.g. {"SET", "acct:101", "5000"}) and returns raw reply
    bool sendCommand(const std::vector<std::string>& parts, std::string& rawReply) {
        if (fd_ < 0 || parts.empty()) return false;

        std::ostringstream req;
        req << "*" << parts.size() << "\r\n";
        for (const auto& p : parts) {
            req << "$" << p.size() << "\r\n" << p << "\r\n";
        }

        std::string payload = req.str();
        size_t totalSent = 0;
        while (totalSent < payload.size()) {
            ssize_t n = send(fd_, payload.data() + totalSent, payload.size() - totalSent, 0);
            if (n <= 0) {
                disconnect();
                return false;
            }
            totalSent += static_cast<size_t>(n);
        }

        return readReply(rawReply);
    }

private:
    std::string host_;
    int port_;
    int fd_;

    bool readLine(std::string& line) {
        line.clear();
        char ch = 0;
        while (true) {
            ssize_t n = recv(fd_, &ch, 1, 0);
            if (n <= 0) {
                disconnect();
                return false;
            }
            if (ch == '\n') {
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                return true;
            }
            line.push_back(ch);
        }
    }

    bool readExact(size_t len, std::string& out) {
        out.clear();
        out.resize(len);
        size_t got = 0;
        while (got < len) {
            ssize_t n = recv(fd_, &out[got], len - got, 0);
            if (n <= 0) {
                disconnect();
                return false;
            }
            got += static_cast<size_t>(n);
        }
        return true;
    }

    bool readReply(std::string& reply) {
        std::string line;
        if (!readLine(line) || line.empty()) return false;

        char prefix = line[0];
        std::string body = line.substr(1);

        if (prefix == '+' || prefix == '-' || prefix == ':') {
            reply = line;
            return true;
        }

        if (prefix == '$') {
            long len = std::stol(body);
            if (len < 0) {
                reply = "$-1";
                return true;
            }
            std::string bulk, crlf;
            if (!readExact(static_cast<size_t>(len), bulk) || !readLine(crlf)) return false;
            reply = bulk;
            return true;
        }

        if (prefix == '*') {
            long count = std::stol(body);
            if (count < 0) {
                reply = "*-1";
                return true;
            }
            std::ostringstream oss;
            for (long i = 0; i < count; ++i) {
                std::string item;
                if (!readReply(item)) return false;
                if (i > 0) oss << "\n";
                oss << item;
            }
            reply = oss.str();
            return true;
        }

        reply = line;
        return true;
    }
};

std::string toLower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::vector<std::string> splitTokens(const std::string& input) {
    std::istringstream iss(input);
    std::vector<std::string> tokens;
    std::string tok;
    while (iss >> tok) tokens.push_back(tok);
    return tokens;
}

void printBanner() {
    std::cout << "\n"
              << BOLD << CYAN
              << "+--------------------------------------------------------------+\n"
              << "|          C++ BANKING CLIENT  <--->  C MINI-REDIS SERVER      |\n"
              << "|                    Interactive Demo Console\n"
              << "+--------------------------------------------------------------+"
              << RESET << "\n"
              << DIM << "Type 'tour' for a guided walkthrough, 'inspect' for live RAM view,\n"
              << "or 'help' to see all commands." << RESET << "\n\n";
}

void printHelp() {
    std::cout << "\n" << BOLD << YELLOW << "Available Banking & Demo Commands:" << RESET << "\n"
              << "  " << GREEN << "open <id> <amount>" << RESET
              << "          Create account with initial balance\n"
              << "  " << GREEN << "deposit <id> <amount>" << RESET
              << "       Add money to an account\n"
              << "  " << GREEN << "withdraw <id> <amount>" << RESET
              << "      Withdraw money if balance is enough\n"
              << "  " << GREEN << "transfer <from> <to> <amt>" << RESET
              << "  Move money between two accounts\n"
              << "  " << GREEN << "balance <id>" << RESET
              << "                Check current account balance\n"
              << "  " << CYAN << "inspect" << RESET
              << "                     Show a live table of keys & values in Redis\n"
              << "  " << MAGENTA << "tour" << RESET
              << "                        Run a guided step-by-step demo for juniors\n"
              << "  " << BLUE << "raw <REDIS_CMD...>" << RESET
              << "          Send a raw Redis command (e.g. raw PING, raw DBSIZE)\n"
              << "  " << DIM << "help | exit" << RESET
              << "                 Show help or close client\n\n";
}

void printTrace(const std::string& actionDesc,
                const std::vector<std::string>& redisCmd,
                const std::string& serverReply,
                bool ok = true) {
    std::ostringstream cmdStr;
    for (size_t i = 0; i < redisCmd.size(); ++i) {
        if (i > 0) cmdStr << " ";
        cmdStr << redisCmd[i];
    }

    std::cout << "  " << DIM << "[Action] " << RESET << BOLD << actionDesc << RESET << "\n"
              << "  " << CYAN << "[TCP ->] " << RESET << cmdStr.str() << "\n"
              << "  " << (ok ? GREEN : RED) << "[<- DB] " << RESET << serverReply << "\n\n";
}

bool parseLong(const std::string& s, long long& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    errno = 0;
    long long val = std::strtoll(s.c_str(), &end, 10);
    if (errno != 0 || end == s.c_str() || *end != '\0') return false;
    out = val;
    return true;
}

void cmdOpen(RedisClient& client, const std::string& id, const std::string& amtStr) {
    long long amount = 0;
    if (!parseLong(amtStr, amount) || amount < 0) {
        std::cout << RED << "  Invalid amount. Use a non-negative number.\n\n" << RESET;
        return;
    }

    std::string key = "acct:" + id;
    std::string existsReply;
    if (!client.sendCommand({"EXISTS", key}, existsReply)) {
        std::cout << RED << "  Connection lost to server.\n\n" << RESET;
        return;
    }

    if (existsReply == ":1") {
        std::cout << YELLOW << "  Account #" << id << " already exists.\n\n" << RESET;
        return;
    }

    std::string reply;
    client.sendCommand({"SET", key, std::to_string(amount)}, reply);
    client.sendCommand({"INCR", "tx:count"}, existsReply);

    printTrace("Open Account #" + id + " with Rs. " + std::to_string(amount),
               {"SET", key, std::to_string(amount)},
               reply + "  (Stored in server hash table)",
               reply.rfind("+", 0) == 0);
}

void cmdBalance(RedisClient& client, const std::string& id) {
    std::string key = "acct:" + id;
    std::string reply;
    if (!client.sendCommand({"GET", key}, reply)) {
        std::cout << RED << "  Connection lost to server.\n\n" << RESET;
        return;
    }

    if (reply == "$-1") {
        printTrace("Check balance for Account #" + id,
                   {"GET", key},
                   "Account not found in Redis",
                   false);
    } else {
        printTrace("Check balance for Account #" + id,
                   {"GET", key},
                   "Balance = Rs. " + reply,
                   true);
    }
}

void cmdDeposit(RedisClient& client, const std::string& id, const std::string& amtStr) {
    long long amount = 0;
    if (!parseLong(amtStr, amount) || amount <= 0) {
        std::cout << RED << "  Deposit amount must be greater than 0.\n\n" << RESET;
        return;
    }

    std::string key = "acct:" + id;
    std::string cur;
    if (!client.sendCommand({"GET", key}, cur) || cur == "$-1") {
        printTrace("Deposit Rs. " + std::to_string(amount) + " into Account #" + id,
                   {"GET", key},
                   "Account does not exist",
                   false);
        return;
    }

    long long currentBal = 0;
    parseLong(cur, currentBal);
    long long nextBal = currentBal + amount;

    std::string reply, txReply;
    client.sendCommand({"SET", key, std::to_string(nextBal)}, reply);
    client.sendCommand({"INCR", "tx:count"}, txReply);

    printTrace("Deposit Rs. " + std::to_string(amount) + " into Account #" + id,
               {"SET", key, std::to_string(nextBal)},
               reply + "  (New Balance: Rs. " + std::to_string(nextBal) + ")",
               reply.rfind("+", 0) == 0);
}

void cmdWithdraw(RedisClient& client, const std::string& id, const std::string& amtStr) {
    long long amount = 0;
    if (!parseLong(amtStr, amount) || amount <= 0) {
        std::cout << RED << "  Withdraw amount must be greater than 0.\n\n" << RESET;
        return;
    }

    std::string key = "acct:" + id;
    std::string cur;
    if (!client.sendCommand({"GET", key}, cur) || cur == "$-1") {
        printTrace("Withdraw Rs. " + std::to_string(amount) + " from Account #" + id,
                   {"GET", key},
                   "Account does not exist",
                   false);
        return;
    }

    long long currentBal = 0;
    parseLong(cur, currentBal);
    if (currentBal < amount) {
        printTrace("Withdraw Rs. " + std::to_string(amount) + " from Account #" + id,
                   {"GET", key},
                   "Insufficient balance (Available: Rs. " + std::to_string(currentBal) + ")",
                   false);
        return;
    }

    long long nextBal = currentBal - amount;
    std::string reply, txReply;
    client.sendCommand({"SET", key, std::to_string(nextBal)}, reply);
    client.sendCommand({"INCR", "tx:count"}, txReply);

    printTrace("Withdraw Rs. " + std::to_string(amount) + " from Account #" + id,
               {"SET", key, std::to_string(nextBal)},
               reply + "  (New Balance: Rs. " + std::to_string(nextBal) + ")",
               reply.rfind("+", 0) == 0);
}

void cmdTransfer(RedisClient& client, const std::string& fromId,
                 const std::string& toId, const std::string& amtStr) {
    long long amount = 0;
    if (!parseLong(amtStr, amount) || amount <= 0) {
        std::cout << RED << "  Transfer amount must be greater than 0.\n\n" << RESET;
        return;
    }

    std::string fromKey = "acct:" + fromId;
    std::string toKey = "acct:" + toId;
    std::string fromCur, toCur;

    if (!client.sendCommand({"GET", fromKey}, fromCur) || fromCur == "$-1" ||
        !client.sendCommand({"GET", toKey}, toCur) || toCur == "$-1") {
        printTrace("Transfer Rs. " + std::to_string(amount) + " (#" + fromId + " -> #" + toId + ")",
                   {"GET", fromKey, toKey},
                   "One or both accounts do not exist",
                   false);
        return;
    }

    long long fromBal = 0, toBal = 0;
    parseLong(fromCur, fromBal);
    parseLong(toCur, toBal);

    if (fromBal < amount) {
        printTrace("Transfer Rs. " + std::to_string(amount) + " (#" + fromId + " -> #" + toId + ")",
                   {"GET", fromKey},
                   "Insufficient balance in #" + fromId + " (Has Rs. " + std::to_string(fromBal) + ")",
                   false);
        return;
    }

    std::string r1, r2, txReply;
    client.sendCommand({"SET", fromKey, std::to_string(fromBal - amount)}, r1);
    client.sendCommand({"SET", toKey, std::to_string(toBal + amount)}, r2);
    client.sendCommand({"INCR", "tx:count"}, txReply);

    printTrace("Transfer Rs. " + std::to_string(amount) + " (#" + fromId + " -> #" + toId + ")",
               {"SET " + fromKey + " " + std::to_string(fromBal - amount),
                "SET " + toKey + " " + std::to_string(toBal + amount)},
               "Done! #" + fromId + " -> Rs. " + std::to_string(fromBal - amount) +
                   " | #" + toId + " -> Rs. " + std::to_string(toBal + amount),
               true);
}

void cmdInspect(RedisClient& client) {
    std::string keysRaw;
    if (!client.sendCommand({"KEYS", "*"}, keysRaw)) {
        std::cout << RED << "  Could not read keys from Redis server.\n\n" << RESET;
        return;
    }

    std::vector<std::string> keys;
    std::istringstream iss(keysRaw);
    std::string k;
    while (std::getline(iss, k)) {
        if (!k.empty() && k != "*-1") keys.push_back(k);
    }

    std::cout << "\n" << BOLD << CYAN
              << "=== LIVE REDIS IN-MEMORY SNAPSHOT ===" << RESET << "\n";
    if (keys.empty()) {
        std::cout << DIM << "  (No keys currently stored in Redis)" << RESET << "\n\n";
        return;
    }

    std::cout << "  " << BOLD << std::left << std::setw(18) << "KEY"
              << "| " << "VALUE IN RAM" << RESET << "\n"
              << "  ------------------+----------------------\n";

    for (const auto& key : keys) {
        std::string val;
        client.sendCommand({"GET", key}, val);
        std::cout << "  " << YELLOW << std::left << std::setw(18) << key << RESET
                  << "| " << GREEN << val << RESET << "\n";
    }
    std::cout << "\n";
}

void pauseForNext(const std::string& stepTitle) {
    std::cout << BOLD << MAGENTA << "--- " << stepTitle << " ---" << RESET
              << DIM << " (Press Enter to run next step)" << RESET;
    std::string dummy;
    std::getline(std::cin, dummy);
}

void runGuidedTour(RedisClient& client) {
    std::cout << "\n" << BOLD << MAGENTA
              << "Starting Guided Junior Walkthrough (5 Steps)\n\n" << RESET;

    pauseForNext("Step 1: Ping Server Over TCP");
    std::string pong;
    client.sendCommand({"PING"}, pong);
    printTrace("Verify TCP connection is alive", {"PING"}, pong, true);

    pauseForNext("Step 2: Create Two Bank Accounts");
    cmdOpen(client, "101", "5000");
    cmdOpen(client, "102", "2000");

    pauseForNext("Step 3: Transfer Rs. 1200 From #101 to #102");
    cmdTransfer(client, "101", "102", "1200");

    pauseForNext("Step 4: Inspect All Keys Stored in Mini-Redis RAM");
    cmdInspect(client);

    pauseForNext("Step 5: Test Invalid Withdrawal (Edge Case)");
    cmdWithdraw(client, "102", "99999");

    std::cout << BOLD << GREEN
              << "Tour complete! Notice that all data lives in mini_redis, not inside bank.\n"
              << "Try typing 'exit', restarting './bank', and typing 'inspect' to prove it!\n\n"
              << RESET;
}

} // namespace

int main() {
    RedisClient client("127.0.0.1", 6379);
    if (!client.connectToServer()) {
        std::cerr << RED << "Could not connect to mini_redis at 127.0.0.1:6379.\n"
                  << "Start ./mini_redis in another terminal first.\n" << RESET;
        return 1;
    }

    printBanner();

    std::string line;
    while (true) {
        if (!client.isConnected()) {
            std::cout << YELLOW << "Reconnecting to mini_redis at 127.0.0.1:6379...\n" << RESET;
            if (!client.connectToServer()) {
                std::cout << RED << "Server unreachable. Type 'exit' to quit or press Enter to retry.\n" << RESET;
                if (!std::getline(std::cin, line)) break;
                if (toLower(splitTokens(line).empty() ? "" : splitTokens(line)[0]) == "exit") break;
                continue;
            }
        }

        std::cout << BOLD << "bank> " << RESET << std::flush;
        if (!std::getline(std::cin, line)) break;

        auto tokens = splitTokens(line);
        if (tokens.empty()) continue;

        std::string cmd = toLower(tokens[0]);

        if (cmd == "exit" || cmd == "quit") {
            std::cout << DIM << "Closing client connection...\n" << RESET;
            break;
        } else if (cmd == "help") {
            printHelp();
        } else if (cmd == "tour") {
            runGuidedTour(client);
        } else if (cmd == "inspect") {
            cmdInspect(client);
        } else if (cmd == "open" && tokens.size() == 3) {
            cmdOpen(client, tokens[1], tokens[2]);
        } else if (cmd == "balance" && tokens.size() == 2) {
            cmdBalance(client, tokens[1]);
        } else if (cmd == "deposit" && tokens.size() == 3) {
            cmdDeposit(client, tokens[1], tokens[2]);
        } else if (cmd == "withdraw" && tokens.size() == 3) {
            cmdWithdraw(client, tokens[1], tokens[2]);
        } else if (cmd == "transfer" && tokens.size() == 4) {
            cmdTransfer(client, tokens[1], tokens[2], tokens[3]);
        } else if (cmd == "raw" && tokens.size() >= 2) {
            std::vector<std::string> rawCmd(tokens.begin() + 1, tokens.end());
            std::string reply;
            if (!client.sendCommand(rawCmd, reply)) {
                std::cout << RED << "  Failed to send raw command.\n\n" << RESET;
            } else {
                printTrace("Direct Redis command", rawCmd, reply, reply.rfind("-", 0) != 0);
            }
        } else {
            std::cout << RED << "  Unknown or incomplete command. Type 'help' to see usage.\n\n" << RESET;
        }
    }

    client.disconnect();
    return 0;
}