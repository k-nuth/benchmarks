// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// libsecp256k1 make <count>            > signatures.tsv
// libsecp256k1 verify <file> <name of the library> [threads]
//
// `make` writes <count> lines from a fixed seed, each a public key (33
// bytes), a message hash, an ECDSA signature of it (r || s) and a Bitcoin
// Cash Schnorr signature of it, in hexadecimal, separated by tabs.
//
// `verify` takes the lines of such a file and verifies them one at a time
// through the public interface of whichever libsecp256k1 it was linked with,
// as a node that uses the library does: parse the key, parse the signature,
// verify. It prints the median time per signature of 9 rounds.
//
// With <threads>, that many threads verify at once, each one every line of
// the file, as a node does with the inputs of a block. The rate is of all of
// them together, and the time per signature is that of one thread.

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <secp256k1.h>
#include <secp256k1_schnorr.h>

#define ROUNDS 9

typedef struct {
    unsigned char pubkey[33];
    unsigned char message[32];
    unsigned char ecdsa[64];
    unsigned char schnorr[64];
} item;

static item* items = NULL;
static size_t count = 0;

static void fail(char const* what) {
    fprintf(stderr, "%s\n", what);
    exit(1);
}

static uint64_t state = 0x9e3779b97f4a7c15ULL;

static void fill(unsigned char* out) {
    for (size_t i = 0; i < 32; ++i) {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        out[i] = (unsigned char)(state >> 32);
    }
}

static void print_hex(unsigned char const* data, size_t size, char end) {
    for (size_t i = 0; i < size; ++i) printf("%02x", data[i]);
    putchar(end);
}

static int make(secp256k1_context const* ctx, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        item it;
        unsigned char secret[32];
        secp256k1_pubkey key;
        secp256k1_ecdsa_signature signature;
        size_t size = sizeof(it.pubkey);
        do fill(secret); while ( ! secp256k1_ec_seckey_verify(ctx, secret));
        fill(it.message);
        if ( ! secp256k1_ec_pubkey_create(ctx, &key, secret)) fail("no public key");
        secp256k1_ec_pubkey_serialize(ctx, it.pubkey, &size, &key, SECP256K1_EC_COMPRESSED);
        if ( ! secp256k1_ecdsa_sign(ctx, &signature, it.message, secret, NULL, NULL)) fail("no ECDSA signature");
        secp256k1_ecdsa_signature_serialize_compact(ctx, it.ecdsa, &signature);
        if ( ! secp256k1_schnorr_sign(ctx, it.schnorr, it.message, secret, NULL, NULL)) fail("no Schnorr signature");
        print_hex(it.pubkey, 33, '\t');
        print_hex(it.message, 32, '\t');
        print_hex(it.ecdsa, 64, '\t');
        print_hex(it.schnorr, 64, '\n');
    }
    return 0;
}

static void read_hex(char const** cursor, unsigned char* out, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        unsigned int byte;
        if (sscanf(*cursor, "%2x", &byte) != 1) fail("the file is not what `make` writes");
        out[i] = (unsigned char)byte;
        *cursor += 2;
    }
    ++*cursor;
}

static void load(char const* path) {
    char line[512];
    size_t capacity = 0;
    FILE* file = fopen(path, "r");
    if (file == NULL) fail("the file cannot be opened");
    while (fgets(line, sizeof(line), file) != NULL) {
        char const* cursor = line;
        if (count == capacity) {
            capacity = capacity == 0 ? 1024 : capacity * 2;
            items = realloc(items, capacity * sizeof(item));
            if (items == NULL) fail("out of memory");
        }
        read_hex(&cursor, items[count].pubkey, 33);
        read_hex(&cursor, items[count].message, 32);
        read_hex(&cursor, items[count].ecdsa, 64);
        read_hex(&cursor, items[count].schnorr, 64);
        ++count;
    }
    fclose(file);
    if (count < 2) fail("the file has fewer than two lines");
}

static int ecdsa_one(secp256k1_context const* ctx, item const* it, unsigned char const* message) {
    secp256k1_pubkey key;
    secp256k1_ecdsa_signature signature;
    if ( ! secp256k1_ec_pubkey_parse(ctx, &key, it->pubkey, sizeof(it->pubkey))) return 0;
    if ( ! secp256k1_ecdsa_signature_parse_compact(ctx, &signature, it->ecdsa)) return 0;
    return secp256k1_ecdsa_verify(ctx, &signature, message, &key);
}

static int schnorr_one(secp256k1_context const* ctx, item const* it, unsigned char const* message) {
    secp256k1_pubkey key;
    if ( ! secp256k1_ec_pubkey_parse(ctx, &key, it->pubkey, sizeof(it->pubkey))) return 0;
    return secp256k1_schnorr_verify(ctx, it->schnorr, message, &key);
}

typedef int (*verify_one)(secp256k1_context const*, item const*, unsigned char const*);

static size_t verify_all(secp256k1_context const* ctx, verify_one one) {
    size_t valid = 0;
    for (size_t i = 0; i < count; ++i) valid += (size_t)one(ctx, &items[i], items[i].message);
    return valid;
}

static double now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}

static int compare(void const* a, void const* b) {
    double const x = *(double const*)a;
    double const y = *(double const*)b;
    return (x > y) - (x < y);
}

typedef struct {
    secp256k1_context const* ctx;
    verify_one one;
    pthread_barrier_t* start;
    size_t valid;
} share;

static void* verify_share(void* argument) {
    share* const s = argument;
    pthread_barrier_wait(s->start);
    s->valid = verify_all(s->ctx, s->one);
    return NULL;
}

// Every thread verifies the whole file. The time is from the moment all of
// them are let go until the last one ends.
static double verify_threads(secp256k1_context const* ctx, verify_one one, size_t threads) {
    pthread_t* const handles = malloc(threads * sizeof(pthread_t));
    share* const shares = malloc(threads * sizeof(share));
    pthread_barrier_t start;
    if (handles == NULL || shares == NULL) fail("out of memory");
    if (pthread_barrier_init(&start, NULL, (unsigned)threads + 1) != 0) fail("no barrier");
    for (size_t t = 0; t < threads; ++t) {
        shares[t] = (share){ctx, one, &start, 0};
        if (pthread_create(&handles[t], NULL, verify_share, &shares[t]) != 0) fail("no thread");
    }
    pthread_barrier_wait(&start);
    double const begin = now_ns();
    for (size_t t = 0; t < threads; ++t) pthread_join(handles[t], NULL);
    double const elapsed = now_ns() - begin;
    for (size_t t = 0; t < threads; ++t) {
        if (shares[t].valid != count) fail("a valid signature was not accepted");
    }
    pthread_barrier_destroy(&start);
    free(shares);
    free(handles);
    return elapsed;
}

static void measure_threads(char const* library, char const* scheme, secp256k1_context const* ctx, verify_one one,
                            size_t threads) {
    double elapsed[ROUNDS];
    if (one(ctx, &items[0], items[1].message)) fail("a wrong signature was accepted");
    verify_threads(ctx, one, threads);
    for (size_t round = 0; round < ROUNDS; ++round) elapsed[round] = verify_threads(ctx, one, threads);
    qsort(elapsed, ROUNDS, sizeof(double), compare);
    printf("%s\t%s\tone at a time, %zu threads\t%.1f\t%.0f\n", library, scheme, threads,
           elapsed[ROUNDS / 2] / (double)count, 1e9 * (double)(threads * count) / elapsed[ROUNDS / 2]);
}

static void measure(char const* library, char const* scheme, secp256k1_context const* ctx, verify_one one) {
    double per_signature[ROUNDS];
    // A signature over another message has to be refused, or the figure would
    // be of something that does not verify.
    if (one(ctx, &items[0], items[1].message)) fail("a wrong signature was accepted");
    if (verify_all(ctx, one) != count) fail("a valid signature was not accepted");
    for (size_t round = 0; round < ROUNDS; ++round) {
        double const start = now_ns();
        size_t const valid = verify_all(ctx, one);
        per_signature[round] = (now_ns() - start) / (double)count;
        if (valid != count) fail("a valid signature was not accepted");
    }
    qsort(per_signature, ROUNDS, sizeof(double), compare);
    printf("%s\t%s\tone at a time\t%.1f\t%.0f\n", library, scheme, per_signature[ROUNDS / 2], 1e9 / per_signature[ROUNDS / 2]);
}

int main(int argc, char** argv) {
    secp256k1_context* ctx = secp256k1_context_create(SECP256K1_CONTEXT_SIGN | SECP256K1_CONTEXT_VERIFY);
    if (argc == 3 && strcmp(argv[1], "make") == 0) return make(ctx, (size_t)strtoull(argv[2], NULL, 10));
    if ((argc != 4 && argc != 5) || strcmp(argv[1], "verify") != 0) {
        fail("usage: libsecp256k1 make <count> | libsecp256k1 verify <file> <name of the library> [threads]");
    }
    load(argv[2]);
    printf("verifier\tscheme\tbatch\tns per signature\tsignatures per second\n");
    if (argc == 5) {
        size_t const threads = (size_t)strtoull(argv[4], NULL, 10);
        if (threads == 0) fail("the number of threads has to be at least 1");
        measure_threads(argv[3], "ECDSA", ctx, ecdsa_one, threads);
        measure_threads(argv[3], "Schnorr", ctx, schnorr_one, threads);
        secp256k1_context_destroy(ctx);
        return 0;
    }
    measure(argv[3], "ECDSA", ctx, ecdsa_one);
    measure(argv[3], "Schnorr", ctx, schnorr_one);
    secp256k1_context_destroy(ctx);
    return 0;
}
