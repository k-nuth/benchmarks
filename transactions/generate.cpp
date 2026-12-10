// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// Makes signed transactions for the transaction benchmark, with Knuth's
// library.
//
//     generate key
//         Prints the public key hash every output is paid to, in hexadecimal.
//
//     generate spend <outputs> <coins in> <transactions out> <coins out>
//         For every line of <coins in>, "<transaction hash> <index> <satoshis>",
//         an output paid to that key, writes to <transactions out> one
//         transaction that spends it and pays <outputs> equal outputs to the
//         same key, less a fee of one satoshi a byte, and to <coins out> one
//         line for each of those outputs.
//
// The transactions are pay-to-public-key-hash with ECDSA signatures. No
// transaction spends from another of the same file, so they can be sent in any
// order and over any number of connections.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <kth/domain/chain/script.hpp>
#include <kth/domain/chain/transaction.hpp>
#include <kth/domain/machine/operation.hpp>
#include <kth/domain/machine/script_flags.hpp>
#include <kth/infrastructure/formats/base_16.hpp>
#include <kth/infrastructure/machine/sighash_algorithm.hpp>
#include <kth/infrastructure/math/elliptic_curve.hpp>
#include <kth/infrastructure/math/hash.hpp>
#include <kth/infrastructure/utility/byte_writer.hpp>

using namespace kth;
using namespace kth::domain;
using namespace kth::domain::machine;
using namespace kth::infrastructure::machine;

namespace {

// A key for the test network only.
constexpr ec_secret secret = {{
    0x4b, 0x6e, 0x75, 0x74, 0x68, 0x20, 0x62, 0x65, 0x6e, 0x63, 0x68, 0x6d, 0x61, 0x72, 0x6b, 0x20,
    0x74, 0x72, 0x61, 0x6e, 0x73, 0x61, 0x63, 0x74, 0x69, 0x6f, 0x6e, 0x73, 0x20, 0x6b, 0x65, 0x79}};

int fail(char const* what) {
    std::fprintf(stderr, "%s\n", what);
    return 1;
}

chain::transaction make(chain::output_point const& coin, chain::script const& input_script,
                        chain::script const& paid, uint64_t each, size_t outputs) {
    chain::input::list ins;
    ins.emplace_back(coin, input_script, 0xffffffffu);
    chain::output::list outs;
    outs.reserve(outputs);
    for (size_t i = 0; i < outputs; ++i) {
        outs.emplace_back(each, paid, std::nullopt);
    }
    return chain::transaction(2, 0, std::move(ins), std::move(outs));
}

} // namespace

int main(int argc, char** argv) {
    ec_compressed point;
    if ( ! secret_to_public(point, secret)) return fail("the key is not valid");
    auto const key_hash = bitcoin_short_hash(point);
    chain::script const paid(chain::script::to_pay_public_key_hash_pattern(key_hash));

    std::string const command = argc > 1 ? argv[1] : "";
    if (command == "key") {
        std::printf("%s\n", encode_base16(key_hash).c_str());
        return 0;
    }
    if (command != "spend" || argc != 6) {
        return fail("usage: generate key | generate spend <outputs> <coins in> <transactions out> <coins out>");
    }

    auto const outputs = size_t(std::strtoull(argv[2], nullptr, 10));
    auto* const coins_in = std::fopen(argv[3], "r");
    auto* const transactions_out = std::fopen(argv[4], "w");
    auto* const coins_out = std::fopen(argv[5], "w");
    if (outputs == 0 || coins_in == nullptr || transactions_out == nullptr || coins_out == nullptr) {
        return fail("a file could not be opened, or no outputs were asked for");
    }

    static constexpr script_flags_t active_flags = to_flags(upgrade::bch_uahf);
    auto const sighash_type = uint8_t(sighash_algorithm::all | sighash_algorithm::forkid);
    data_chunk const key(point.begin(), point.end());

    char hash_text[65];
    unsigned long index = 0;
    unsigned long long value = 0;
    size_t made = 0;
    std::vector<uint8_t> bytes;
    while (std::fscanf(coins_in, "%64s %lu %llu", hash_text, &index, &value) == 3) {
        auto const hash = decode_hash(hash_text);
        if ( ! hash) return fail("a line of the coins file does not start with a hash");
        chain::output_point const coin(*hash, uint32_t(index));

        // The size is that of the signed transaction with the longest
        // signature, so the fee never falls under one satoshi a byte.
        auto const size = 4 + 1 + (36 + 1 + (1 + 73) + (1 + 33) + 4) + 3 + outputs * 34 + 4;
        if (value <= size + outputs * 546) return fail("a coin is too small for the outputs asked for");
        auto const each = (uint64_t(value) - size) / outputs;

        auto const unsigned_tx = make(coin, chain::script(), paid, each, outputs);
        auto const endorsement = chain::script::create_endorsement(secret, paid, unsigned_tx, 0,
            sighash_type, active_flags, uint64_t(value));
        if ( ! endorsement) return fail("a transaction could not be signed");
        chain::script const input_script(operation::list{operation(*endorsement), operation(key)});
        auto const tx = make(coin, input_script, paid, each, outputs);

        bytes.resize(tx.serialized_size(true));
        byte_writer writer(bytes);
        if ( ! tx.to_data(writer, true)) return fail("a transaction could not be written");
        std::fprintf(transactions_out, "%s\n", encode_base16(bytes).c_str());
        auto const made_hash = encode_hash(tx.hash());
        for (size_t i = 0; i < outputs; ++i) {
            std::fprintf(coins_out, "%s %zu %llu\n", made_hash.c_str(), i, (unsigned long long)(each));
        }
        ++made;
    }
    std::fclose(coins_in);
    if (std::fclose(transactions_out) != 0 || std::fclose(coins_out) != 0) return fail("a file could not be written");
    std::fprintf(stderr, "%zu transactions of %zu outputs\n", made, outputs);
    return 0;
}
