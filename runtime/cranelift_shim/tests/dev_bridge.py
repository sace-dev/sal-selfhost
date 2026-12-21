"""Exercise the compiler's real C entry symbol and its borrowed UTF-8 ABI."""
from native_oracle import invoke


def check_bridge(options):
    source = options.work / "bridge.sal"
    source.write_text("""namespace shell.native_entry
  extern function nativeArgumentCount() returns Int effects [ffi]

  extern function nativeWriteFile(path: StrSlice, content: StrSlice) returns Int effects [ffi]

  function nativeCliMain() returns Int effects [alloc, ffi]
  do
    if nativeArgumentCount() != 2
      return 1
    end
    let path = ""
    let text = "native ✓"
    return 1 - nativeWriteFile(asStrSlice(path), asStrSlice(text))
  end
end
""")
    stream = options.work / "bridge.clif"
    identifier = "shell::native_entry::nativeCliMain"
    invoke([options.compiler, "emit", "cranelift", "--entry", identifier, source, "-o", stream])
    directory = options.work / "bridge"
    invoke([options.builder, stream, directory])
    executable = options.work / "compiler"
    invoke([*options.clang, "-fuse-ld=lld", "-ffunction-sections", "-fdata-sections",
            "-Wl,--gc-sections", "-pthread", "-DSAL_SELFHOST", "tests/bootstrap/sal1_main.c",
            *directory.glob("*.o"), *options.runtime, "-lm", "-o", executable])
    process = invoke([executable, "argument"])
    if process.stdout != "native ✓".encode() or process.stderr:
        raise ValueError(f"nativeCliMain bridge: {process!r}")
    print("PASS nativeCliMain, nativeArgumentCount, nativeWriteFile and StrSlice ABI")
