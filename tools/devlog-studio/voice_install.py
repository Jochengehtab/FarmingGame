"""Standalone installer, useful for leaving a large model download running."""
import subprocess
import sys
import threading

import voice


if __name__ == "__main__":
    engine = sys.argv[1] if len(sys.argv) > 1 else "chatterbox"
    if engine not in voice.ENGINES:
        raise SystemExit("Modell: chatterbox, dia oder drama")
    voice.install(engine, lambda args, cwd, _cancel: subprocess.run(args, cwd=cwd, check=True),
                  threading.Event(), lambda _done, _total, status: print(status, flush=True))
