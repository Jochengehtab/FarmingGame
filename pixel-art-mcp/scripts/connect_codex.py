"""Persistently register Pixel Art MCP with Codex in this environment.

When run in WSL, also register the native Windows Codex CLI if installed.
Both clients launch the same underlying workspace through uv.
"""
import argparse
import getpass
import os
from pathlib import Path
import shutil
import subprocess


def powershell_quote(value):
    return "'" + value.replace("'", "''") + "'"


def main():
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workspace", type=Path, default=root / "workspace")
    args = parser.parse_args()
    uv = shutil.which("uv")
    if uv is None:
        raise SystemExit("uv is required to launch the locked MCP environment")
    command = [uv, "run", "--locked", "--extra", "video", "--project", str(root),
               "pixel-art-mcp", "--workspace", str(args.workspace.resolve())]
    codex = shutil.which("codex")
    if codex:
        subprocess.run([codex, "mcp", "add", "pixel-art", "--", *command], check=True)
        subprocess.run([codex, "mcp", "get", "pixel-art"], check=True)
    distro = os.environ.get("WSL_DISTRO_NAME")
    powershell = shutil.which("powershell.exe")
    if distro and powershell:
        native_command = ["--distribution", distro, "--user", getpass.getuser(), "--exec", *command]
        native_args = " ".join(powershell_quote(arg) for arg in native_command)
        missing_code = 0 if codex else 1
        script = ("$native = Get-Command codex.cmd,codex.exe -ErrorAction SilentlyContinue | Select-Object -First 1; "
                  "if ($native) { "
                  "$wsl = (Get-Command wsl.exe -ErrorAction Stop).Source; "
                  f"& $native.Source mcp add pixel-art -- $wsl {native_args}; "
                  "if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }; "
                  "& $native.Source mcp get pixel-art; exit $LASTEXITCODE } "
                  f"else {{ Write-Output 'Native Windows Codex CLI not installed'; exit {missing_code} }}")
        subprocess.run([powershell, "-NoProfile", "-Command", script], check=True)
    elif not codex:
        raise SystemExit("Codex CLI was not found")


if __name__ == "__main__":
    main()
