"""Strictly sanitized environment detection for sal-selfhost benchmarks."""
import os
import pathlib
import platform
import re
import shutil
import subprocess


def run_cmd(cmd, cwd=None, env=None):
    return subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True, check=True)


def sanitize_text(s: str) -> str:
    s = re.sub(r"/(Users|home)/[^\s\"')]+", "<path>", s)
    return " ".join(s.strip().split())


def detect_env() -> dict:
    sys_name = platform.system()
    os_label = f"{sys_name} {platform.release()}"
    cpu_model, ram_gb = "unknown", 0
    if sys_name == "Darwin":
        mv = platform.mac_ver()[0]
        os_label = f"macOS {mv}" if mv else "macOS"
        try:
            cpu_model = run_cmd(["sysctl", "-n", "machdep.cpu.brand_string"]).stdout.strip()
        except Exception:
            cpu_model = "Apple Silicon"
        try:
            ram_gb = round(int(run_cmd(["sysctl", "-n", "hw.memsize"]).stdout.strip()) / (1024 ** 3))
        except Exception:
            pass
    elif sys_name == "Linux":
        try:
            for line in pathlib.Path("/etc/os-release").read_text().splitlines():
                if line.startswith("PRETTY_NAME="):
                    os_label = line.split("=", 1)[1].strip().strip('"')
                    break
        except Exception:
            pass
        try:
            for line in pathlib.Path("/proc/cpuinfo").read_text().splitlines():
                if line.lower().startswith("model name"):
                    cpu_model = line.split(":", 1)[1].strip()
                    break
        except Exception:
            pass
        try:
            for line in pathlib.Path("/proc/meminfo").read_text().splitlines():
                if line.startswith("MemTotal:"):
                    ram_gb = round(int(line.split()[1]) / (1024 ** 2))
                    break
        except Exception:
            pass
    cc_ver, lean_ver = "unknown", "unknown"
    try:
        cc_ver = sanitize_text(run_cmd(["cc", "--version"]).stdout.splitlines()[0])
    except Exception:
        pass
    for c in [shutil.which("lean"), str(pathlib.Path.home() / ".elan/bin/lean")]:
        if c and os.path.exists(c):
            try:
                lean_ver = sanitize_text(run_cmd([c, "--version"]).stdout.splitlines()[0])
                break
            except Exception:
                pass
    return {
        "os": sanitize_text(os_label),
        "arch": sanitize_text(platform.machine()),
        "cpu": sanitize_text(cpu_model),
        "cores": os.cpu_count() or 0,
        "ram_gb": ram_gb,
        "cc": cc_ver,
        "lean": lean_ver,
    }
