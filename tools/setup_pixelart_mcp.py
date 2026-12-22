#!/usr/bin/env python3
"""Install the pinned upstream pixelart MCP and register it with Codex."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CHECKOUT = ROOT / "mcp"
REPOSITORY = "https://github.com/SeniorVibeEngineer01/mcp.git"
REVISION = "74f4ec2295235b39f5cb5a5de8bc8abcbec1ba52b46830aac7f4c9b690c7c31a"
SERVER = CHECKOUT / "dist" / "src" / "server.js"
WORKSPACE = ROOT / "art" / "pixelart"


def run(command, **kwargs):
    return subprocess.run(command, check=True, **kwargs)


def windows_path(path):
    return subprocess.check_output(["wslpath", "-w", str(path)], text=True).strip()


def quote(value):
    return "'" + str(value).replace("'", "''") + "'"


def install_checkout():
    if not CHECKOUT.exists():
        run(["git", "clone", "--no-checkout", REPOSITORY, str(CHECKOUT)])
        run(["git", "-C", str(CHECKOUT), "checkout", "--detach", REVISION])
    origin = subprocess.check_output(
        ["git", "-C", str(CHECKOUT), "remote", "get-url", "origin"], text=True
    ).strip()
    revision = subprocess.check_output(
        ["git", "-C", str(CHECKOUT), "rev-parse", "HEAD"], text=True
    ).strip()
    if origin.rstrip("/") != REPOSITORY or revision != REVISION:
        raise SystemExit(f"Use {REPOSITORY} at revision {REVISION} in {CHECKOUT}.")


def register(codex, command):
    run([codex, "mcp", "add", "pixelart", "--", *command])
    old = subprocess.run(
        [codex, "mcp", "get", "pixel-art"], capture_output=True
    )
    if old.returncode == 0:
        run([codex, "mcp", "remove", "pixel-art"])
    run([codex, "mcp", "get", "pixelart"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--test", action="store_true", help="Run the upstream test suite")
    args = parser.parse_args()
    install_checkout()

    node = shutil.which("node")
    npm = shutil.which("npm.cmd" if os.name == "nt" else "npm")
    wsl = bool(os.environ.get("WSL_DISTRO_NAME"))
    powershell = shutil.which("powershell.exe") if wsl else None
    windows_node = shutil.which("node.exe") if wsl else None
    if node and npm:
        for arguments in (["ci"], ["run", "test" if args.test else "build"]):
            run([npm, *arguments], cwd=CHECKOUT)
        command = [node, str(SERVER), str(WORKSPACE)]
    elif powershell and windows_node and shutil.which("npm.cmd"):
        # Windows Node is available from WSL. Its arguments must be Windows paths.
        cwd = quote(windows_path(CHECKOUT))
        npm_command = quote(windows_path(shutil.which("npm.cmd")))
        action = "test" if args.test else "build"
        run([powershell, "-NoProfile", "-Command",
             f"Set-Location -LiteralPath {cwd}; & {npm_command} ci; "
             "if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }; "
             f"& {npm_command} run {action}; exit $LASTEXITCODE"])
        command = [windows_node, windows_path(SERVER), windows_path(WORKSPACE)]
    else:
        raise SystemExit("Install Node.js 20 or newer with npm, then run this script again.")

    codex = shutil.which("codex")
    if codex:
        register(codex, command)
    if powershell:
        if windows_node:
            native_command = [windows_path(windows_node), windows_path(SERVER), windows_path(WORKSPACE)]
        else:
            native_command = ["wsl.exe", "--distribution", os.environ["WSL_DISTRO_NAME"],
                              "--exec", *command]
        quoted = " ".join(quote(arg) for arg in native_command)
        run([powershell, "-NoProfile", "-Command",
             "$codex = Get-Command codex.cmd,codex.exe -ErrorAction SilentlyContinue | Select-Object -First 1; "
             "if ($codex) { "
             f"& $codex.Source mcp add pixelart -- {quoted}; "
             "if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }; "
             "& $codex.Source mcp get pixel-art *> $null; "
             "if ($LASTEXITCODE -eq 0) { & $codex.Source mcp remove pixel-art; "
             "if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE } }; "
             "& $codex.Source mcp get pixelart; exit $LASTEXITCODE "
             f"}} else {{ exit {0 if codex else 1} }}"])
    elif not codex:
        raise SystemExit("Codex CLI not found.")
    print("New Codex sessions load pixelart automatically.")


if __name__ == "__main__":
    main()
