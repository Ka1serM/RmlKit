#! Builds an RmlKit app and its server, runs both, and rebuilds and restarts them when a C++ or CMake file changes: python3 tools/dev.py [app folder] [preset]
import os
import platform
import signal
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WATCHED = {".cpp", ".h", ".hpp", ".txt", ".cmake"}
POLL_SECONDS = 0.5


def newest_source(folders: list[Path]) -> float:
    latest = 0.0
    for folder in folders:
        for directory, subfolders, files in os.walk(folder):
            subfolders[:] = [name for name in subfolders if not name.startswith(("build", "."))]
            for name in files:
                if Path(name).suffix in WATCHED:
                    latest = max(latest, os.stat(os.path.join(directory, name)).st_mtime)
    return latest


def build(app: Path, preset: str) -> bool:
    if not (app / f"build-{preset}" / "build.ninja").exists():
        if subprocess.run(["cmake", "--preset", preset], cwd=app).returncode != 0:
            return False
    return subprocess.run(["cmake", "--build", "--preset", preset], cwd=app).returncode == 0


def executable(app: Path, preset: str, role: str) -> Path | None:
    path_file = app / f"build-{preset}" / "rmlkit" / f"{role}.path"
    if not path_file.exists():
        return None
    return Path(path_file.read_text().strip())


def forward(name: str, stream) -> None:
    for line in iter(stream.readline, b""):
        sys.stdout.write(f"[{name}] {line.decode(errors='replace')}")
        sys.stdout.flush()


class Runner:
    def __init__(self, name: str, path: Path):
        self.name = name
        self.path = path
        self.stamp = 0.0
        self.process: subprocess.Popen | None = None

    def start(self) -> None:
        self.stamp = self.path.stat().st_mtime
        self.process = subprocess.Popen([str(self.path)], cwd=self.path.parent, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        threading.Thread(target=forward, args=(self.name, self.process.stdout), daemon=True).start()

    def stop(self) -> None:
        if not self.process or self.process.poll() is not None:
            return
        self.process.terminate()
        try:
            self.process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.process.kill()

    def rebuilt(self) -> bool:
        return self.path.stat().st_mtime != self.stamp

    def exited(self) -> bool:
        return self.process is not None and self.process.poll() is not None


def main() -> int:
    app = Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
    preset = sys.argv[2] if len(sys.argv) > 2 else ("windows-debug" if platform.system() == "Windows" else "linux-debug")
    if platform.system() != "Windows":
        os.environ["TMPDIR"] = "/var/tmp"
    for name in ("SIGTERM", "SIGHUP"):
        if hasattr(signal, name):
            signal.signal(getattr(signal, name), signal.default_int_handler)
    if not build(app, preset):
        return 1
    runners = [Runner(role, path) for role in ("server", "app") if (path := executable(app, preset, role))]
    if not runners:
        print(f"{app} has no target from rmlkit_add_app or rmlkit_add_server.")
        return 1
    for runner in runners:
        runner.start()
    watched = [app, ROOT / "src"]
    seen = newest_source(watched)
    try:
        while not any(runner.name == "app" and runner.exited() for runner in runners):
            time.sleep(POLL_SECONDS)
            latest = newest_source(watched)
            if latest == seen:
                continue
            seen = latest
            print("[dev] A source file changed. Building...")
            if not build(app, preset):
                print("[dev] The build failed. The old processes keep running.")
                continue
            for runner in runners:
                if runner.rebuilt() or runner.exited():
                    print(f"[dev] Restarting the {runner.name}.")
                    runner.stop()
                    runner.start()
    except KeyboardInterrupt:
        pass
    for runner in runners:
        runner.stop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
