// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// Sends transactions to a Knuth node through its gRPC interface and times how
// fast it takes them.
//
//     submit_grpc <port> <cookie file> <transactions file>
//
// The file has one transaction per line, in hexadecimal. Each goes in its own
// SubmitTransaction call over one channel, a call after the answer to the one
// before. The transactions are decoded before the clock starts.

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include <grpcpp/grpcpp.h>

#include <kth/rpc/v1/node.grpc.pb.h>

namespace v1 = ::kth::rpc::v1;

namespace {

int digit(char c) {
    return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10;
}

std::string base64(std::string const& input) {
    static constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    for (; i + 2 < input.size(); i += 3) {
        auto const n = (uint8_t(input[i]) << 16) | (uint8_t(input[i + 1]) << 8) | uint8_t(input[i + 2]);
        out += alphabet[(n >> 18) & 63]; out += alphabet[(n >> 12) & 63];
        out += alphabet[(n >> 6) & 63]; out += alphabet[n & 63];
    }
    if (i + 1 == input.size()) {
        auto const n = uint8_t(input[i]) << 16;
        out += alphabet[(n >> 18) & 63]; out += alphabet[(n >> 12) & 63]; out += "==";
    } else if (i + 2 == input.size()) {
        auto const n = (uint8_t(input[i]) << 16) | (uint8_t(input[i + 1]) << 8);
        out += alphabet[(n >> 18) & 63]; out += alphabet[(n >> 12) & 63];
        out += alphabet[(n >> 6) & 63]; out += '=';
    }
    return out;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: %s <port> <cookie file> <transactions file>\n", argv[0]);
        return 2;
    }
    std::string cookie;
    std::getline(std::ifstream(argv[2]), cookie);
    if (cookie.empty()) {
        std::fprintf(stderr, "the cookie file is empty\n");
        return 2;
    }
    auto const authorization = "Basic " + base64(cookie);
    std::vector<v1::SubmitTransactionRequest> requests;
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
            std::string raw(line.size() / 2, '\0');
            for (size_t i = 0; i < raw.size(); ++i) {
                raw[i] = char(digit(line[2 * i]) * 16 + digit(line[2 * i + 1]));
            }
            bytes += raw.size();
            requests.emplace_back().set_raw_transaction(std::move(raw));
        }
        if (file.bad() || requests.empty()) {
            std::fprintf(stderr, "%s could not be read, or has no transactions\n", argv[3]);
            return 2;
        }
    }
    // A node that stops answering ends the run instead of holding it for ever.
    auto const silence = std::chrono::seconds(120);

    auto stub = v1::NodeService::NewStub(
        grpc::CreateChannel(std::string("127.0.0.1:") + argv[1], grpc::InsecureChannelCredentials()));
    {
        // The first call opens the connection; it is not timed.
        grpc::ClientContext context;
        context.AddMetadata("authorization", authorization);
        context.set_deadline(std::chrono::system_clock::now() + silence);
        v1::GetChainInfoResponse info;
        if (auto const status = stub->GetChainInfo(&context, v1::GetChainInfoRequest{}, &info); ! status.ok()) {
            std::fprintf(stderr, "GetChainInfo failed: %s\n", status.error_message().c_str());
            return 1;
        }
    }

    size_t refused = 0;
    double slowest = 0;
    std::string first_refusal;
    auto const began = std::chrono::steady_clock::now();
    for (auto const& request : requests) {
        auto const sent = std::chrono::steady_clock::now();
        grpc::ClientContext context;
        context.AddMetadata("authorization", authorization);
        context.set_deadline(std::chrono::system_clock::now() + silence);
        v1::SubmitTransactionResponse response;
        auto const status = stub->SubmitTransaction(&context, request, &response);
        auto const took = std::chrono::duration<double>(std::chrono::steady_clock::now() - sent).count();
        if (took > slowest) slowest = took;
        if (status.error_code() == grpc::StatusCode::DEADLINE_EXCEEDED || status.error_code() == grpc::StatusCode::UNAVAILABLE) {
            // The node did not answer: that is not a refusal, and the run has no figure.
            std::fprintf(stderr, "the node stopped answering: %s\n", status.error_message().c_str());
            return 1;
        }
        if ( ! status.ok()) {
            if (refused++ == 0) first_refusal = status.error_message();
        }
    }
    auto const seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    auto const accepted = requests.size() - refused;
    std::printf("{\"interface\": \"gRPC\", \"connections\": 1, \"transactions\": %zu, \"bytes\": %zu, "
                "\"accepted\": %zu, \"refused\": %zu, \"seconds\": %.6f, \"accepted per second\": %.3f, "
                "\"slowest call, ms\": %.3f}\n",
                requests.size(), bytes, accepted, refused, seconds, double(accepted) / seconds, slowest * 1000);
    if (refused != 0) std::fprintf(stderr, "refused: %s\n", first_refusal.c_str());
    return 0;
}
