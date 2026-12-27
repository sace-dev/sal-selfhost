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
// @sace-calls sal_std_version
// @sace-calls link_runtime
#[test]
fn std_version_is_current() {
    common::link_runtime();
    assert_eq!(sal_std_version(), 10105);
}
fn collect_sal_std_externs(dir: &std::path::Path, out: &mut BTreeSet<String>) {
    for entry in std::fs::read_dir(dir).expect("read stdlib dir").filter_map(Result::ok) {
        let path = entry.path();
        if path.is_dir() {
            collect_sal_std_externs(&path, out);
        } else if path.extension().is_some_and(|e| e == "sal") {
            let src = std::fs::read_to_string(&path).expect("read stdlib .sal");
            for line in src.lines().map(str::trim_start) {
                if let Some(rest) = line.strip_prefix("private ").unwrap_or(line).strip_prefix("extern function ")
                    && let Some(name) = rest.split('(').next()
                    && name.starts_with("sal_std_")
                {
                    out.insert(name.to_owned());
                }
            }
        }
    }
}
fn collect_rust_sal_std_exports(dir: &std::path::Path, out: &mut BTreeSet<String>) {
    for entry in std::fs::read_dir(dir).expect("read src dir").filter_map(Result::ok) {
        let path = entry.path();
        if path.is_dir() {
            collect_rust_sal_std_exports(&path, out);
        } else if path.extension().is_some_and(|e| e == "rs") {
            let src = std::fs::read_to_string(&path).expect("read src .rs");
            for line in src.lines().map(str::trim_start) {
                let rest = line.strip_prefix("pub unsafe extern \"C\" fn ").or_else(|| line.strip_prefix("pub extern \"C\" fn "));
                if let Some(name) = rest.and_then(|r| r.split('(').next())
                    && name.starts_with("sal_std_")
                {
                    assert!(out.insert(name.to_owned()), "duplicate Rust export: {name}");
                }
            }
        }
    }
}
// @sace-calls collect_sal_std_externs
// @sace-calls collect_rust_sal_std_exports
// @sace-calls stdlib_root
#[test]
fn rust_exports_match_every_sal_std_extern_bijectively() {
    let mut declared = BTreeSet::new();
    collect_sal_std_externs(&common::stdlib_root(), &mut declared);
    assert!(declared.len() >= 160, "expected full stdlib extern surface, got {}", declared.len());
    assert!(declared.contains("sal_std_http_request"), "HTTP exports must be covered");
    let mut exported = BTreeSet::new();
    collect_rust_sal_std_exports(&std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("src"), &mut exported);
    exported.remove("sal_std_version");
    let missing: Vec<&String> = declared.difference(&exported).collect();
    let extra: Vec<&String> = exported.difference(&declared).collect();
    assert!(missing.is_empty(), "declared in stdlib/*.sal but missing from Rust exports: {missing:?}");
    assert!(extra.is_empty(), "exported in Rust but not declared in stdlib/*.sal: {extra:?}");
}
