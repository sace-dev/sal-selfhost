#![forbid(unsafe_code)]

use zed_extension_api as zed;

struct SalExtension;

impl zed::Extension for SalExtension {
    fn new() -> Self {
        Self
    }

    fn language_server_command(
        &mut self,
        _language_server_id: &zed::LanguageServerId,
        worktree: &zed::Worktree,
    ) -> zed::Result<zed::Command> {
        let binary = worktree
            .which("sal")
            .or_else(|| worktree.which("sal3"))
            .ok_or_else(|| {
                "could not find `sal` or `sal3` on PATH; install SAL or add it to PATH".to_string()
            })?;

        Ok(zed::Command {
            command: binary,
            args: vec!["lsp".to_string()],
            env: worktree.shell_env(),
        })
    }
}

zed::register_extension!(SalExtension);
