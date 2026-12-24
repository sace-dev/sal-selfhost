// @sace-calls insert
// @sace-calls with
// @sace-calls remove
// @sace-calls len
#[test]
fn concurrent_inserts_reads_and_removes_are_consistent() {
    const THREADS: i64 = 8;
    const PER_THREAD: i64 = 500;
    let table = Arc::new(HandleTable::new());
    let workers: Vec<_> = (0..THREADS)
        .map(|t| {
            let table = Arc::clone(&table);
            thread::spawn(move || {
                let mut kept = Vec::new();
                for i in 0..PER_THREAD {
                    let value = t * PER_THREAD + i;
                    let h = table.insert(value);
                    assert_eq!(table.with(h, |v| *v), Some(value));
                    if i % 2 == 0 {
                        assert_eq!(table.remove(h), Some(value));
                        assert_eq!(table.remove(h), None);
                    } else {
                        kept.push((h, value));
                    }
                }
                kept
            })
        })
        .collect();
    let mut kept = Vec::new();
    for worker in workers {
        kept.extend(worker.join().unwrap_or_default());
    }
    let unique: BTreeSet<i64> = kept.iter().map(|(h, _)| *h).collect();
    assert_eq!(unique.len(), kept.len(), "no handle was handed out twice");
    assert_eq!(kept.len(), usize::try_from(THREADS * PER_THREAD / 2).unwrap_or_default());
    assert_eq!(table.len(), kept.len());
    for (h, value) in &kept {
        assert_eq!(table.with(*h, |v| *v), Some(*value));
    }
    assert_eq!(table.insert(-1), THREADS * PER_THREAD + 1, "handles stay dense and monotonic");
}
// @sace-calls error_name
#[test]
fn error_codes_are_stable_and_named() {
    use sal_stdlib_ffi::handles::{ERR_HTTP_CONNECT, ERR_HTTP_INVALID_URL, ERR_HTTP_NO_POST_QUANTUM, ERR_HTTP_PROTOCOL, ERR_HTTP_TLS};
    let codes = [
        ERR_OK, ERR_INVALID_HANDLE, ERR_INVALID_ARG, ERR_IO, ERR_NOT_FOUND, ERR_PERMISSION, ERR_TIMEOUT, ERR_EOF, ERR_CRYPTO,
        ERR_POLICY, ERR_SQL, ERR_LIMIT, ERR_HTTP_INVALID_URL, ERR_HTTP_CONNECT, ERR_HTTP_TLS, ERR_HTTP_PROTOCOL,
        ERR_HTTP_NO_POST_QUANTUM,
    ];
    assert_eq!(codes, [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 20, 21, 22, 23, 24]);
    assert_eq!(ERROR_CODES.map(|(c, _)| c), codes);
    assert_eq!(error_name(ERR_INVALID_HANDLE), "invalid_handle");
    assert_eq!(error_name(ERR_LIMIT), "limit");
    assert_eq!(error_name(ERR_HTTP_TLS), "http_tls");
    assert_eq!(error_name(99), "unknown");
}
// @sace-calls stdlib_jit_symbols
// @sace-calls sal_std_version
// @sace-calls link_runtime
#[test]
fn jit_symbols_export_the_version() {
    common::link_runtime();
    assert_eq!(sal_std_version(), 10105);
    let symbols = stdlib_jit_symbols();
    let names: BTreeSet<&str> = symbols.iter().map(|(name, _)| *name).collect();
    assert_eq!(names.len(), symbols.len(), "names are unique");
    assert!(symbols.iter().all(|(name, addr)| name.starts_with("sal_std_") && !addr.is_null()));
    assert!(symbols.iter().any(|(name, addr)| *name == "sal_std_version" && *addr == sal_std_version as *const u8));
}
fn collect_sal_std_externs(dir: &std::path::Path, out: &mut BTreeSet<String>) {
    let entries = std::fs::read_dir(dir).expect("read stdlib dir");
    for entry in entries.filter_map(Result::ok) {
        let path = entry.path();
        if path.is_dir() {
            collect_sal_std_externs(&path, out);
        } else if path.extension().is_some_and(|e| e == "sal") {
            let src = std::fs::read_to_string(&path).expect("read stdlib .sal");
            for line in src.lines() {
                let decl = line.trim_start();
                if let Some(rest) = decl.strip_prefix("private ").unwrap_or(decl).strip_prefix("extern function ")
                    && let Some(name) = rest.split('(').next()
                    && name.starts_with("sal_std_")
                {
                    out.insert(name.to_owned());
                }
            }
        }
    }
}
// @sace-calls collect_sal_std_externs
// @sace-calls stdlib_jit_symbols
// @sace-calls stdlib_root
#[test]
fn stdlib_jit_symbols_match_every_sal_std_extern_bijectively() {
    let mut declared = BTreeSet::new();
    collect_sal_std_externs(&common::stdlib_root(), &mut declared);
    assert!(declared.len() >= 160, "expected full stdlib extern surface, got {}", declared.len());
    assert!(declared.contains("sal_std_http_request"), "HTTP exports must be covered");

    let registered: BTreeSet<String> = stdlib_jit_symbols()
        .iter()
        .map(|(name, _)| (*name).to_owned())
        .filter(|name| name != "sal_std_version")
        .collect();
    let missing_from_jit: Vec<&String> = declared.difference(&registered).collect();
    let extra_in_jit: Vec<&String> = registered.difference(&declared).collect();
    assert!(missing_from_jit.is_empty(), "declared in stdlib/*.sal but missing from JIT registry: {missing_from_jit:?}");
    assert!(extra_in_jit.is_empty(), "registered in JIT registry but not declared in stdlib/*.sal: {extra_in_jit:?}");
}
