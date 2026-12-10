// libauth-rs on the inputs of the Knuth / libauth benchmark.
//
//   cargo run --release -- ../fixtures.tsv
//
// The same work as benchmarks/libauth in js-wasm: verifying spends (decode the
// transaction, run the scripts), debugging them, and turning a wallet seed
// into its first address. Median of seven rounds after one untimed round.

use std::collections::BTreeMap;
use std::hint::black_box;
use std::time::Instant;

use libauth::{
    create_virtual_machine_bch_2023, create_virtual_machine_bch_2026, decode_transaction, derive_hd_path,
    derive_hd_private_node_from_seed, hex_to_bin, public_key_to_p2pkh_cash_address, secp256k1,
    AuthenticationProgramCommon, HdNodeValid, HdPrivateNode, Output, ResolvedTransactionCommon,
};

struct Spend {
    encoded: Vec<u8>,
    locking: Vec<u8>,
    satoshis: u64,
}

fn median(mut values: Vec<f64>) -> f64 {
    values.sort_by(|a, b| a.partial_cmp(b).unwrap());
    values[values.len() / 2]
}

fn time(items: usize, mut run: impl FnMut()) -> f64 {
    run();
    let mut rounds = Vec::new();
    for _ in 0..7 {
        let start = Instant::now();
        run();
        rounds.push(start.elapsed().as_nanos() as f64 / items as f64);
    }
    median(rounds)
}

fn resolved(spend: &Spend) -> ResolvedTransactionCommon {
    ResolvedTransactionCommon {
        source_outputs: vec![Output { locking_bytecode: spend.locking.clone(), token: None, value_satoshis: spend.satoshis }],
        transaction: decode_transaction(&spend.encoded).expect("transaction decodes"),
    }
}

fn address(seed: &[u8]) -> String {
    let master = match derive_hd_private_node_from_seed(seed, None, None, None) {
        HdPrivateNode::Valid(node) => node,
        HdPrivateNode::Invalid(_) => panic!("invalid master node"),
    };
    let child = match derive_hd_path(&HdNodeValid::Private(master), "m/44'/145'/0'/0/0", None).expect("derives") {
        HdNodeValid::Private(node) => node,
        HdNodeValid::Public(_) => panic!("expected a private node"),
    };
    let public_key = secp256k1.derive_public_key_compressed(&child.private_key).expect("public key");
    public_key_to_p2pkh_cash_address(&public_key, None, None).expect("address").address
}

fn main() {
    let path = std::env::args().nth(1).expect("usage: <fixtures.tsv>");
    let text = std::fs::read_to_string(path).expect("fixtures");
    let mut groups: Vec<(String, String)> = Vec::new();
    let mut spends: BTreeMap<String, Vec<Spend>> = BTreeMap::new();
    let mut seeds: Vec<(Vec<u8>, String)> = Vec::new();
    for line in text.lines() {
        let fields: Vec<&str> = line.split('\t').collect();
        match fields[0] {
            "spend" => {
                if !spends.contains_key(fields[1]) {
                    groups.push((fields[1].to_string(), fields[2].to_string()));
                }
                spends.entry(fields[1].to_string()).or_default().push(Spend {
                    encoded: hex_to_bin(fields[3]),
                    locking: hex_to_bin(fields[4]),
                    satoshis: fields[5].parse().expect("satoshis"),
                });
            }
            "seed" => seeds.push((hex_to_bin(fields[1]), fields[2].to_string())),
            _ => {}
        }
    }

    println!("operation\trules\tlibauth-rs ns/op");
    for (seed, expected) in &seeds {
        assert_eq!(&address(seed), expected, "address differs from libauth's");
    }
    let ns = time(seeds.len(), || {
        for (seed, _) in &seeds {
            black_box(address(seed));
        }
    });
    println!("wallet seed to first address\t-\t{ns:.0}");

    let vm2023 = create_virtual_machine_bch_2023(Some(false));
    let vm2026 = create_virtual_machine_bch_2026(Some(false));
    for (name, rules) in &groups {
        let set = &spends[name];
        for target in ["2023", "2026"] {
            if rules.as_str() > target {
                continue;
            }
            // Evaluate: handed encoded bytes, like the other harnesses.
            let verify = |spend: &Spend| -> Result<(), String> {
                let resolved = resolved(spend);
                if target == "2023" { vm2023.verify(&resolved) } else { vm2026.verify(&resolved) }
            };
            if let Some(error) = set.iter().find_map(|spend| verify(spend).err()) {
                println!("evaluate: {name}\t{target}\tdoes not accept the spend: {error}");
                continue;
            }
            // A bit of the signature flipped: byte 60 is inside the first push
            // of the unlocking script of a P2PKH spend. It has to be refused.
            if name.starts_with("verify P2PKH spend") {
                let mut encoded = set[0].encoded.clone();
                encoded[60] ^= 0x01;
                let damaged = Spend { encoded, locking: set[0].locking.clone(), satoshis: set[0].satoshis };
                assert!(verify(&damaged).is_err(), "{name}: accepted a damaged signature");
            }
            let ns = time(set.len(), || {
                for spend in set {
                    black_box(verify(spend).is_ok());
                }
            });
            println!("evaluate: {name}\t{target}\t{ns:.0}");

            // Debug: from a parsed transaction, the state after every operation.
            let programs: Vec<AuthenticationProgramCommon> = set
                .iter()
                .map(|spend| {
                    let resolved = resolved(spend);
                    AuthenticationProgramCommon { input_index: 0, source_outputs: resolved.source_outputs, transaction: resolved.transaction }
                })
                .collect();
            let ns = time(programs.len(), || {
                for program in &programs {
                    if target == "2023" {
                        black_box(vm2023.debug(program, None).len());
                    } else {
                        black_box(vm2026.debug(program, None).len());
                    }
                }
            });
            println!("debug: {name}\t{target}\t{ns:.0}");
        }
    }
}
