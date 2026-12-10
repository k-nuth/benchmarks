// Knuth's native C++ library on the inputs of the Knuth / libauth benchmark.
//
//   knuth_native_bench fixtures.tsv
//
// The same work as benchmarks/libauth in js-wasm and as the libauth-rs
// harness: verifying spends (decode the transaction, run the scripts),
// debugging them keeping the machine after every operation, and turning a
// wallet seed into its first address. Median of seven rounds after one untimed
// round.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <kth/domain.hpp>

using namespace kth;
using namespace kth::domain;

struct spend {
    data_chunk encoded;
    data_chunk locking;
    uint64_t satoshis;
};

template <typename F>
double time_ns(size_t items, F run) {
    run();
    std::vector<double> rounds;
    for (int i = 0; i < 7; ++i) {
        auto const start = std::chrono::steady_clock::now();
        run();
        auto const elapsed = std::chrono::steady_clock::now() - start;
        rounds.push_back(double(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()) / double(items));
    }
    std::sort(rounds.begin(), rounds.end());
    return rounds[rounds.size() / 2];
}

data_chunk unhex(std::string const& text) {
    auto decoded = decode_base16(text);
    if ( ! decoded) { std::fprintf(stderr, "bad hex\n"); std::exit(1); }
    return *decoded;
}

chain::transaction parse(spend const& s) {
    byte_reader reader(s.encoded);
    auto tx = chain::transaction::from_data(reader, true);
    if ( ! tx) { std::fprintf(stderr, "transaction does not decode\n"); std::exit(1); }
    return std::move(*tx);
}

std::string address(data_chunk const& seed) {
    auto node = wallet::hd_private::from_seed(seed, wallet::hd_private::mainnet);
    if ( ! node) { std::fprintf(stderr, "bad seed\n"); std::exit(1); }
    auto current = *node;
    for (uint32_t index : {44u | wallet::hd_first_hardened_key, 145u | wallet::hd_first_hardened_key,
                           0u | wallet::hd_first_hardened_key, 0u, 0u}) {
        auto child = current.derive_private(index);
        if ( ! child) { std::fprintf(stderr, "derivation failed\n"); std::exit(1); }
        current = *child;
    }
    auto const out = wallet::payment_address::from_shorthash(bitcoin_short_hash(current.point()), wallet::payment_address::mainnet_p2kh);
    return out->encoded_cashaddr(false);
}

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: %s fixtures.tsv\n", argv[0]); return 1; }
    std::ifstream in(argv[1]);
    std::vector<std::pair<std::string, std::string>> groups;
    std::map<std::string, std::vector<spend>> spends;
    std::vector<std::pair<data_chunk, std::string>> seeds;
    for (std::string line; std::getline(in, line);) {
        std::vector<std::string> f;
        std::stringstream fields(line);
        for (std::string field; std::getline(fields, field, '\t');) f.push_back(field);
        if (f[0] == "spend") {
            if ( ! spends.contains(f[1])) groups.emplace_back(f[1], f[2]);
            spends[f[1]].push_back({unhex(f[3]), unhex(f[4]), std::stoull(f[5])});
        } else if (f[0] == "seed") {
            seeds.emplace_back(unhex(f[1]), f[2]);
        }
    }

    std::printf("operation\trules\tKnuth native ns/op\n");
    for (auto const& [seed, expected] : seeds) {
        if (address(seed) != expected) { std::fprintf(stderr, "address differs: %s\n", address(seed).c_str()); return 1; }
    }
    size_t sink = 0;
    std::printf("wallet seed to first address\t-\t%.0f\n", time_ns(seeds.size(), [&] {
        for (auto const& [seed, expected] : seeds) sink += address(seed).size();
    }));

    using namespace kth::domain::machine;
    auto const base = script_flags::bip16_rule | script_flags::bip65_rule | script_flags::bip66_rule
        | script_flags::bip68_rule | script_flags::bip112_rule | script_flags::bip113_rule;
    std::vector<std::pair<std::string, script_flags_t>> const rule_sets{
        {"2023", base | to_flags(upgrade::bch_descartes)}, {"2026", base | to_flags(upgrade::bch_leibniz)}};

    for (auto const& [name, rules] : groups) {
        auto const& set = spends[name];
        for (auto const& [target, flags] : rule_sets) {
            if (rules > target) continue;
            auto const verify = [&](spend const& s) {
                auto const tx = parse(s);
                chain::script const prevout(s.locking, false);
                return ! chain::script::verify(tx, 0, flags, tx.inputs()[0].script(), prevout, s.satoshis);
            };
            bool valid = true;
            for (auto const& s : set) valid = valid && verify(s);
            if ( ! valid) { std::printf("evaluate: %s\t%s\tdoes not accept the spend\n", name.c_str(), target.c_str()); continue; }
            // A bit of the signature flipped: byte 60 is inside the first push
            // of the unlocking script of a P2PKH spend. It has to be refused.
            if (name.starts_with("verify P2PKH spend")) {
                auto damaged = set.front();
                damaged.encoded[60] ^= 0x01;
                if (verify(damaged)) { std::fprintf(stderr, "%s: accepted a damaged signature\n", name.c_str()); return 1; }
            }
            std::printf("evaluate: %s\t%s\t%.0f\n", name.c_str(), target.c_str(), time_ns(set.size(), [&] {
                for (auto const& s : set) sink += verify(s);
            }));

            std::vector<chain::transaction> txs;
            std::vector<chain::script> prevouts;
            for (auto const& s : set) { txs.push_back(parse(s)); prevouts.emplace_back(s.locking, false); }
            // The whole trace in one call, as libauth's vm.debug gives it:
            // the state after every operation of the unlocking and then the
            // locking bytecode.
            auto const debug = [&](size_t i, bool& ok) {
                auto const first = interpreter::debug_run_traced(interpreter::debug_begin(
                    program(txs[i].inputs()[0].script(), txs[i], 0, flags, set[i].satoshis)));
                auto const second = interpreter::debug_run_traced(interpreter::debug_begin(
                    program(prevouts[i], first.back().prog)));
                ok = second.back().prog.stack_result(true);
                return first.size() + second.size();
            };
            bool debug_ok = true;
            size_t steps = 0;
            for (size_t i = 0; i < set.size() && debug_ok; ++i) steps = debug(i, debug_ok);
            if ( ! debug_ok) { std::printf("debug: %s\t%s\tfails (after %zu steps)\n", name.c_str(), target.c_str(), steps); continue; }
            std::printf("debug: %s\t%s\t%.0f\n", name.c_str(), target.c_str(), time_ns(set.size(), [&] {
                bool ok = true;
                for (size_t i = 0; i < set.size(); ++i) sink += debug(i, ok);
            }));
        }
    }
    return sink == 0;
}
