class Sal < Formula
  desc "SAL systems programming language compiler, verifier, and LSP server"
  homepage "https://sal-lang.org"
  version "0.1.0"
  license "MIT"

  on_macos do
    on_arm do
      url "https://github.com/sace-dev/sal-selfhost/releases/download/v#{version}/sal-#{version}-macos-arm64.tar.gz"
      sha256 "REPLACE_WITH_MACOS_ARM64_SHA256"
    end
  end

  on_linux do
    on_intel do
      url "https://github.com/sace-dev/sal-selfhost/releases/download/v#{version}/sal-#{version}-linux-x86_64.tar.gz"
      sha256 "REPLACE_WITH_LINUX_X86_64_SHA256"
    end

    on_arm do
      url "https://github.com/sace-dev/sal-selfhost/releases/download/v#{version}/sal-#{version}-linux-arm64.tar.gz"
      sha256 "REPLACE_WITH_LINUX_ARM64_SHA256"
    end
  end

  def install
    libexec.install Dir["*"]

    bin.install_symlink libexec/"bin/sal"
    bin.install_symlink libexec/"bin/sal" => "sal3"

    (bin/"sal-lsp").write <<~SH
      #!/bin/sh
      exec "#{libexec}/bin/sal" lsp "$@"
    SH
    chmod 0755, bin/"sal-lsp"
  end

  def caveats
    <<~EOS
      Native builds (`sal build`, `sal test --native`, and `sal bindgen`) require Clang:
        - macOS: install Xcode Command Line Tools (`xcode-select --install`)
        - Linux: install `clang` and `lld` via your distribution package manager

      `sal check`, `sal fmt`, `sal run`, `sal prove`, `sal lsp`, and `sal test --vm`
      work with zero external toolchain dependencies.
    EOS
  end

  test do
    assert_match version.to_s, shell_output("#{bin}/sal --version")
    (testpath/"hello.sal").write <<~SAL
      function answer() returns Int
      do
        return 42
      end
    SAL
    system bin/"sal", "check", testpath/"hello.sal"
  end
end
