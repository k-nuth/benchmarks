// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// bench [distinct signatures [graphics card batch sizes...]]
//
// Times the post-quantum signature scheme of Knuth, SLH-DSA-SHA2-128s of
// FIPS 205 (the standard name of SPHINCS+): making a key pair, signing and verifying on one core of the
// processor, verifying on every core, and verifying on the graphics card a
// batch at a time.
//
// `distinct signatures` (512 when not given) are made first, each of its own
// key and message, and one in eight is then damaged; every verification has
// to give the verdict its signature deserves, or the program fails. A batch
// for the graphics card names them in turn. They have to be many more than
// the threads the device runs side by side: signatures that are all the same
// walk the same chains and verify faster than real ones.

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <system_error>
#include <thread>
#include <vector>

#include <kth/infrastructure/math/slhdsa.hpp>

#include <secp256k1_turbo/gpu_slhdsa128s.hpp>

namespace {

namespace slhdsa128s = kth::slhdsa128s;
namespace gpu = secp256k1_turbo::gpu_slhdsa128s;

constexpr size_t timed_on_one_core = 8;
constexpr size_t rounds = 5;

struct seeds {
    std::array<uint8_t, slhdsa128s::seed_size> secret_seed, secret_prf, public_seed;
};

struct sample {
    slhdsa128s::key_pair keys;
    std::array<uint8_t, gpu::message_size> message;
    slhdsa128s::signature_bytes signature;
    bool valid;
};

[[noreturn]] void fail(char const* what) {
    std::fprintf(stderr, "%s\n", what);
    std::exit(1);
}

double seconds_since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

double median(std::vector<double> values) {
    std::ranges::sort(values);
    auto const middle = values.size() / 2;
    return values.size() % 2 == 1 ? values[middle] : (values[middle - 1] + values[middle]) / 2;
}

// A count given to the program: a positive whole number, or the program fails.
size_t count_of(char const* text) {
    size_t value = 0;
    auto const last = text + std::strlen(text);
    auto const [end, error] = std::from_chars(text, last, value);
    if (error != std::errc{} || end != last || value == 0) fail("a count has to be a positive whole number");
    return value;
}

seeds seeds_of(size_t index, std::array<uint8_t, gpu::message_size>& message) {
    uint64_t x = 0x9e3779b97f4a7c15ULL * (index + 1);
    auto const next = [&] {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        return uint8_t(x >> 24);
    };
    seeds out;
    std::ranges::generate(out.secret_seed, next);
    std::ranges::generate(out.secret_prf, next);
    std::ranges::generate(out.public_seed, next);
    std::ranges::generate(message, next);
    return out;
}

// Fills samples[index] and says how long the key pair and the signature took.
void make_sample(std::vector<sample>& samples, size_t index, double* key_seconds, double* sign_seconds) {
    auto& out = samples[index];
    auto const from = seeds_of(index, out.message);
    auto start = std::chrono::steady_clock::now();
    out.keys = slhdsa128s::generate_key_pair(from.secret_seed, from.secret_prf, from.public_seed);
    if (key_seconds != nullptr) *key_seconds = seconds_since(start);
    start = std::chrono::steady_clock::now();
    auto const signature = slhdsa128s::sign(out.keys.secret_key, out.message);
    if (sign_seconds != nullptr) *sign_seconds = seconds_since(start);
    if ( ! signature) fail("no signature");
    out.signature = *signature;
    out.valid = true;
}

void report(char const* operation, char const* where, size_t batch, double seconds_each) {
    std::printf("%s\t%s\t%zu\t%.3f\t%.3f\n", operation, where, batch, seconds_each * 1e6, 1.0 / seconds_each);
}

// Verifies samples[first], samples[first + step], ... and counts the wrong verdicts.
size_t verify_some(std::vector<sample> const& samples, size_t first, size_t step) {
    size_t wrong = 0;
    for (size_t i = first; i < samples.size(); i += step) {
        auto const& s = samples[i];
        wrong += slhdsa128s::verify(s.keys.public_key, s.signature, s.message) != s.valid ? 1 : 0;
    }
    return wrong;
}

} // namespace

int main(int argc, char** argv) {
    auto const distinct = argc > 1 ? count_of(argv[1]) : size_t(512);
    auto batches = std::vector<size_t>{};
    for (int i = 2; i < argc; ++i) batches.push_back(count_of(argv[i]));
    if (batches.empty()) batches = {64, 1024, 16384, 262144};
    if (distinct < 2 * timed_on_one_core) fail("too few signatures");
    auto const cores = std::max<size_t>(1, std::thread::hardware_concurrency());

    std::printf("operation\twhere\tbatch\tmicroseconds each\tper second\n");
    auto samples = std::vector<sample>(distinct);

    // Key pairs and signatures on one core, one at a time.
    {
        auto key_seconds = std::vector<double>(timed_on_one_core);
        auto sign_seconds = std::vector<double>(timed_on_one_core);
        for (size_t i = 0; i < timed_on_one_core; ++i) make_sample(samples, i, &key_seconds[i], &sign_seconds[i]);
        report("make a key pair", "processor, one core", 1, median(key_seconds));
        report("sign", "processor, one core", 1, median(sign_seconds));
    }

    // The rest of the signatures on every core, which also says how many the
    // whole processor signs in a second.
    {
        auto const start = std::chrono::steady_clock::now();
        auto pool = std::vector<std::thread>{};
        auto next = std::atomic<size_t>(timed_on_one_core);
        for (size_t w = 0; w < cores; ++w) {
            pool.emplace_back([&] {
                for (auto i = next.fetch_add(1); i < distinct; i = next.fetch_add(1)) make_sample(samples, i, nullptr, nullptr);
            });
        }
        for (auto& thread : pool) thread.join();
        report("make a key pair and sign", "processor, every core", 1, seconds_since(start) / double(distinct - timed_on_one_core));
    }

    // One in eight is damaged, so that a verifier that accepts everything fails.
    for (size_t i = 7; i < distinct; i += 8) {
        samples[i].signature[(i * 131) % samples[i].signature.size()] ^= 0x01;
        samples[i].valid = false;
    }

    // Verification on one core.
    {
        auto per_signature = std::vector<double>{};
        for (size_t round = 0; round < rounds; ++round) {
            auto const start = std::chrono::steady_clock::now();
            if (verify_some(samples, 0, 1) != 0) fail("a wrong verdict on the processor");
            per_signature.push_back(seconds_since(start) / double(distinct));
        }
        report("verify", "processor, one core", 1, median(per_signature));
    }

    // Verification on every core.
    {
        auto per_signature = std::vector<double>{};
        for (size_t round = 0; round < rounds; ++round) {
            auto wrong = std::atomic<size_t>(0);
            auto const start = std::chrono::steady_clock::now();
            auto pool = std::vector<std::thread>{};
            for (size_t w = 0; w < cores; ++w) {
                pool.emplace_back([&, w] {
                    // Each thread goes over the whole set, from its own start, so
                    // that the round lasts long enough to time.
                    for (size_t pass = 0; pass < 4; ++pass) wrong += verify_some(samples, (w + pass) % 2, 1);
                });
            }
            for (auto& thread : pool) thread.join();
            if (wrong != 0) fail("a wrong verdict on the processor");
            auto const verified = cores * (4 * distinct - 2);
            per_signature.push_back(seconds_since(start) / double(verified));
        }
        report("verify", "processor, every core", 1, median(per_signature));
    }

    if ( ! gpu::available()) {
        std::fprintf(stderr, "no graphics card: its rows are left out\n");
        return 0;
    }
    auto const where = "graphics card, " + gpu::device_name();
    // A valid signature and a damaged one, before any batch: a batch under 8
    // has no damaged signature, and a card that accepts everything would pass.
    {
        auto const& good = samples[0];
        auto const& bad = samples[7];
        auto const pair = std::vector<gpu::signature_input>{
            {good.keys.public_key.data(), good.message.data(), good.signature.data()},
            {bad.keys.public_key.data(), bad.message.data(), bad.signature.data()}};
        auto verdicts = std::vector<uint8_t>(pair.size());
        if ( ! gpu::verify(pair, verdicts)) fail("the graphics card failed");
        if (verdicts[0] != 1 || verdicts[1] != 0) fail("a wrong verdict on the graphics card");
    }
    for (auto const batch : batches) {
        auto inputs = std::vector<gpu::signature_input>(batch);
        for (size_t i = 0; i < batch; ++i) {
            auto const& s = samples[i % distinct];
            inputs[i] = {s.keys.public_key.data(), s.message.data(), s.signature.data()};
        }
        auto results = std::vector<uint8_t>(batch);
        // The first batch pays for the buffers of the device.
        if ( ! gpu::verify(inputs, results)) fail("the graphics card failed");
        auto per_signature = std::vector<double>{};
        for (size_t round = 0; round < rounds; ++round) {
            auto const start = std::chrono::steady_clock::now();
            if ( ! gpu::verify(inputs, results)) fail("the graphics card failed");
            per_signature.push_back(seconds_since(start) / double(batch));
            for (size_t i = 0; i < batch; ++i) {
                if ((results[i] == 1) != samples[i % distinct].valid) fail("a wrong verdict on the graphics card");
            }
        }
        report("verify", where.c_str(), batch, median(per_signature));
    }
    return 0;
}
