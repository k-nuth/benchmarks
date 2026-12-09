// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// knuth <file> [batch sizes...]
//
// Verifies the signatures of a file written by `libsecp256k1 make` with
// Knuth's own verifier (secp256k1_turbo), in batches, with every way of
// verifying this build and this machine have: on the processor and, where
// there is one, on the graphics card. It prints the median time per signature
// of 9 rounds for each batch size; without sizes, for 64, 2048 and the whole
// file.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <span>
#include <string>
#include <vector>

#include <secp256k1_turbo/batch_verify.hpp>

namespace {

using secp256k1_turbo::backend;
using secp256k1_turbo::signature_input;

constexpr size_t rounds = 9;

struct item {
    std::array<uint8_t, 33> pubkey;
    std::array<uint8_t, 32> message;
    std::array<uint8_t, 64> ecdsa;
    std::array<uint8_t, 64> schnorr;
};

[[noreturn]] void fail(char const* what) {
    std::fprintf(stderr, "%s\n", what);
    std::exit(1);
}

uint8_t nibble(char c) {
    if (c >= '0' && c <= '9') return uint8_t(c - '0');
    if (c >= 'a' && c <= 'f') return uint8_t(c - 'a' + 10);
    fail("the file is not what `libsecp256k1 make` writes");
}

template <size_t N>
void read_hex(std::string const& line, size_t& at, std::array<uint8_t, N>& out) {
    if (line.size() < at + 2 * N) fail("the file is not what `libsecp256k1 make` writes");
    for (size_t i = 0; i < N; ++i) out[i] = uint8_t(nibble(line[at + 2 * i]) << 4 | nibble(line[at + 2 * i + 1]));
    at += 2 * N + 1;
}

std::vector<item> load(char const* path) {
    std::ifstream file(path);
    if ( ! file) fail("the file cannot be opened");
    std::vector<item> items;
    for (std::string line; std::getline(file, line);) {
        item it;
        size_t at = 0;
        read_hex(line, at, it.pubkey);
        read_hex(line, at, it.message);
        read_hex(line, at, it.ecdsa);
        read_hex(line, at, it.schnorr);
        items.push_back(it);
    }
    if (items.size() < 2) fail("the file has fewer than two lines");
    return items;
}

std::vector<signature_input> inputs_of(std::vector<item> const& items, bool schnorr) {
    std::vector<signature_input> inputs;
    inputs.reserve(items.size());
    for (auto const& it : items) {
        inputs.push_back({schnorr ? it.schnorr.data() : it.ecdsa.data(), it.message.data(), it.pubkey.data(), it.pubkey.size()});
    }
    return inputs;
}

size_t verify(std::span<signature_input const> inputs, std::span<uint8_t> results, bool schnorr, backend b) {
    return schnorr ? secp256k1_turbo::verify_schnorr_bch(inputs, results, b) : secp256k1_turbo::verify_ecdsa(inputs, results, b);
}

// Every batch of `batch` signatures of the file, one after another.
size_t verify_all(std::vector<signature_input> const& inputs, std::vector<uint8_t>& results, size_t batch, bool schnorr, backend b) {
    size_t valid = 0;
    for (size_t at = 0; at + batch <= inputs.size(); at += batch) {
        valid += verify(std::span(inputs).subspan(at, batch), std::span(results).subspan(at, batch), schnorr, b);
    }
    return valid;
}

void measure(std::vector<item> const& items, size_t batch, bool schnorr, backend b) {
    auto const inputs = inputs_of(items, schnorr);
    auto results = std::vector<uint8_t>(inputs.size());
    auto const whole = inputs.size() / batch * batch;

    // A signature over another message has to be refused, and the rest of its
    // batch accepted, or the figure would be of something that does not verify.
    auto wrong = std::vector<signature_input>(inputs.begin(), inputs.begin() + batch);
    wrong[0].msg32 = items[1].message.data();
    if (verify(wrong, results, schnorr, b) != batch - 1 || results[0] != 0) fail("a wrong signature was accepted");

    if (verify_all(inputs, results, batch, schnorr, b) != whole) fail("a valid signature was not accepted");
    auto per_signature = std::array<double, rounds>{};
    for (auto& ns : per_signature) {
        auto const start = std::chrono::steady_clock::now();
        auto const valid = verify_all(inputs, results, batch, schnorr, b);
        ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / double(whole);
        if (valid != whole) fail("a valid signature was not accepted");
    }
    std::ranges::sort(per_signature);
    auto const name = std::string(secp256k1_turbo::backend_name(b));
    std::printf("Knuth, %s\t%s\t%zu\t%.1f\t%.0f\n", name.c_str(), schnorr ? "Schnorr" : "ECDSA", batch,
                per_signature[rounds / 2], 1e9 / per_signature[rounds / 2]);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) fail("usage: knuth <file> [batch sizes...]");
    auto const items = load(argv[1]);
    auto batches = std::vector<size_t>{};
    for (int i = 2; i < argc; ++i) batches.push_back(size_t(std::strtoull(argv[i], nullptr, 10)));
    if (batches.empty()) batches = {64, 2048, items.size()};
    // Whole batches only: a size that leaves signatures over would leave them unverified.
    for (auto const batch : batches) {
        if (batch == 0 || items.size() % batch != 0) fail("each batch size has to divide the number of signatures of the file");
    }

    // No batch goes to the processor behind our back: the backend asked for
    // is the one that runs.
    secp256k1_turbo::set_gpu_min_batch(1);

    std::printf("verifier\tscheme\tbatch\tns per signature\tsignatures per second\n");
    for (auto const b : {backend::secp256k1_fallback, backend::avx512_ifma, backend::cuda, backend::metal}) {
        if ( ! secp256k1_turbo::backend_available(b)) continue;
        for (auto const schnorr : {false, true}) {
            for (auto const batch : batches) {
                if (batch < 2 || batch > items.size()) continue;
                // A vector backend gives a last group of one or two signatures to
                // libsecp256k1: such a size would not be a figure of the backend.
                auto const lanes = secp256k1_turbo::lanes(b);
                if (lanes > 1 && batch % lanes != 0 && batch % lanes <= 2) continue;
                measure(items, batch, schnorr, b);
            }
        }
    }
    return 0;
}
