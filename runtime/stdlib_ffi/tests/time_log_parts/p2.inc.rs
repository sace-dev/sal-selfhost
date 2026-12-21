// @sace-calls sal_bin
// @sace-calls with_app
// @sace-calls run_sal
#[test]
fn secrets_cannot_flow_into_stdlib_log_at_compile_time() {
    let Some(sal) = common::sal_bin("time_log", None) else {
        return;
    };
    let (_d, plain_app) = common::TempDir::with_app("log_plain", PLAIN_USER);
    let (out, text) = common::run_sal(&sal, &["check", &plain_app.to_string_lossy()], None);
    assert!(out.status.success(), "plain strings may be logged:\n{text}");
    for (tag, user) in [("string", SECRET_STRING_USER), ("int", SECRET_INT_USER)] {
        let (_d, app) = common::TempDir::with_app(tag, user);
        let (out, text) = common::run_sal(&sal, &["check", &app.to_string_lossy()], None);
        assert!(!out.status.success(), "Secret<{tag}> into stdlib::log::info must be rejected:\n{text}");
        assert!(text.contains("information-flow violation: cannot pass `Secret<"), "{tag}: {text}");
        assert!(text.contains("into `stdlib::log::info` with effects [alloc, log]"), "{tag}: {text}");
    }
    let (_d, field_app) = common::TempDir::with_app("field", SECRET_FIELD_USER);
    let (out, text) = common::run_sal(&sal, &["check", &field_app.to_string_lossy()], None);
    assert!(!out.status.success() && text.contains("got `Secret<String>`"), "a secret field value is rejected too:\n{text}");
    eprintln!("checked the stdlib::log secret barrier with {}", sal.display());
}
