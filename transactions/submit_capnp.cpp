// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// Sends transactions to a Knuth node through its Cap'n Proto interface and
// times how fast it takes them.
//
//     submit_capnp <port> <cookie file> <transactions file>
//
// The file has one transaction per line, in hexadecimal. Each goes in its own
// submitTransaction call over one connection, a call after the answer to the
// one before. The transactions are decoded before the clock starts.

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include <capnp/rpc-twoparty.h>
#include <kj/async-io.h>

#include <kth/rpc/v1/chain.capnp.h>

namespace v1 = kth::rpc::v1;

namespace {

int digit(char c) {
    return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: %s <port> <cookie file> <transactions file>\n", argv[0]);
        return 2;
    }
    std::string cookie;
    std::getline(std::ifstream(argv[2]), cookie);
    auto const colon = cookie.find(':');
    if (colon == std::string::npos) {
        std::fprintf(stderr, "the cookie file has no user and password\n");
        return 2;
    }
    std::vector<std::vector<kj::byte>> transactions;
    size_t bytes = 0;
    {
        std::ifstream file(argv[3]);
        if ( ! file) {
            std::fprintf(stderr, "cannot open %s\n", argv[3]);
            return 2;
        }
        std::string line;
        while (std::getline(file, line)) {
            if (line.empty()) continue;
            std::vector<kj::byte> raw(line.size() / 2);
            for (size_t i = 0; i < raw.size(); ++i) {
                raw[i] = kj::byte(digit(line[2 * i]) * 16 + digit(line[2 * i + 1]));
            }
            bytes += raw.size();
            transactions.push_back(std::move(raw));
        }
        if (file.bad() || transactions.empty()) {
            std::fprintf(stderr, "%s could not be read, or has no transactions\n", argv[3]);
            return 2;
        }
    }

    try {
        auto io = kj::setupAsyncIo();
        auto& scope = io.waitScope;
        // A node that stops answering ends the run instead of holding it for ever.
        auto& timer = io.provider->getTimer();
        auto const silence = 120 * kj::SECONDS;
        auto address = io.provider->getNetwork().parseAddress("127.0.0.1", uint16_t(std::stoi(argv[1]))).wait(scope);
        auto stream = timer.timeoutAfter(silence, address->connect()).wait(scope);
        capnp::TwoPartyClient client(*stream);
        auto gateway = client.bootstrap().castAs<v1::Gateway>();
        auto login = gateway.loginRequest();
        login.setUser(cookie.substr(0, colon));
        login.setPassword(cookie.substr(colon + 1));
        auto session = timer.timeoutAfter(silence, kj::Promise<capnp::Response<v1::Gateway::LoginResults>>(login.send())).wait(scope);
        if (session.getResult().isError()) {
            std::fprintf(stderr, "login refused: %s\n", session.getResult().getError().getMessage().cStr());
            return 1;
        }
        auto chain = session.getResult().getChain();

        size_t refused = 0;
        double slowest = 0;
        std::string first_refusal;
        auto const began = std::chrono::steady_clock::now();
        for (auto const& raw : transactions) {
            auto const sent = std::chrono::steady_clock::now();
            auto request = chain.submitTransactionRequest();
            request.setWire(kj::arrayPtr(raw.data(), raw.size()));
            auto response = timer.timeoutAfter(silence,
                kj::Promise<capnp::Response<v1::Chain::SubmitTransactionResults>>(request.send())).wait(scope);
            auto const took = std::chrono::duration<double>(std::chrono::steady_clock::now() - sent).count();
            if (took > slowest) slowest = took;
            if (response.getResult().isError()) {
                if (refused++ == 0) first_refusal = response.getResult().getError().getMessage().cStr();
            }
        }
        auto const seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        auto const accepted = transactions.size() - refused;
        std::printf("{\"interface\": \"Cap'n Proto\", \"connections\": 1, \"transactions\": %zu, \"bytes\": %zu, "
                    "\"accepted\": %zu, \"refused\": %zu, \"seconds\": %.6f, \"accepted per second\": %.3f, "
                    "\"slowest call, ms\": %.3f}\n",
                    transactions.size(), bytes, accepted, refused, seconds, double(accepted) / seconds, slowest * 1000);
        if (refused != 0) std::fprintf(stderr, "refused: %s\n", first_refusal.c_str());
    } catch (kj::Exception const& e) {
        std::fprintf(stderr, "rpc failed: %s\n", e.getDescription().cStr());
        return 1;
    }
    return 0;
}
