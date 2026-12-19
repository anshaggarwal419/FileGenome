"""Build an x64 Windows installer using the already-working FileGenome project.

Run from the existing Python virtual environment on Windows.
The smoke test uses only a temporary synthetic folder and database.
"""
import importlib.util
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FRONTEND = ROOT / "frontend"
STAGE = ROOT / "packaging" / "_filegenome_stage"
ENGINE = ROOT / "build" / "filegenome.exe"
MSYS_BIN = Path(os.environ.get("FILEGENOME_MSYS2_BIN", r"C:\msys64\ucrt64\bin"))
SYSTEM32 = Path(os.environ.get("WINDIR", r"C:\Windows")) / "System32"
ORIGIN = "http://127.0.0.1:8001"


def command(args, cwd=ROOT):
    print("\n>", subprocess.list2cmdline([str(x) for x in args]), flush=True)
    subprocess.run([str(x) for x in args], cwd=cwd, check=True)


def dependencies(objdump, binary):
    result = subprocess.run([str(objdump), "-p", str(binary)],
                            check=True, capture_output=True,
                            encoding="utf-8", errors="replace")
    return re.findall(r"(?im)^\s*DLL Name:\s*(\S+)", result.stdout)


def stage_engine():
    output = STAGE / "engine"
    output.mkdir(parents=True)
    shutil.copy2(ENGINE, output / ENGINE.name)

    objdump = MSYS_BIN / "objdump.exe"
    if not objdump.is_file():
        raise RuntimeError(f"MSYS2 objdump not found: {objdump}")

    # Different Windows filesystems and PE imports can vary in letter case.
    available = {}
    for folder in (MSYS_BIN, ENGINE.parent):
        for entry in folder.glob("*.dll"):
            available[entry.name.lower()] = entry

    pending = [ENGINE]
    visited = set()
    copied = set()
    while pending:
        binary = pending.pop()
        key = str(binary.resolve()).lower()
        if key in visited:
            continue
        visited.add(key)

        for dll in dependencies(objdump, binary):
            name = dll.lower()
            if name.startswith(("api-ms-win-", "ext-ms-win-")):
                continue
            if (SYSTEM32 / dll).is_file():
                continue
            if name in copied:
                continue
            source = available.get(name)
            if source is None:
                raise RuntimeError(f"Missing required DLL: {dll} (from {binary.name})")
            shutil.copy2(source, output / source.name)
            copied.add(name)
            pending.append(source)

    print(f"Collected {len(copied)} non-system runtime DLLs.", flush=True)

    license_root = MSYS_BIN.parent / "share" / "licenses"
    if license_root.is_dir():
        shutil.copytree(license_root, STAGE / "licenses" / "msys2",
                        dirs_exist_ok=True, ignore_dangling_symlinks=True)


def freeze_backend(work):
    command([
        sys.executable, "-m", "PyInstaller", "--noconfirm", "--onedir",
        "--console", "--name", "filegenome-backend",
        "--paths", ROOT, "--distpath", STAGE / "backend",
        "--workpath", work / "pyinstaller-work", "--specpath", work,
        "--hidden-import", "uvicorn.logging",
        "--hidden-import", "uvicorn.loops.asyncio",
        "--hidden-import", "uvicorn.protocols.http.h11_impl",
        "--hidden-import", "uvicorn.lifespan.on",
        ROOT / "backend" / "packaged_entry.py"
    ])


def check_port():
    with socket.socket() as connection:
        connection.settimeout(1)
        if connection.connect_ex(("127.0.0.1", 8001)) == 0:
            raise RuntimeError("Port 8001 is in use. Close FileGenome and stop FastAPI.")


def api_json(route, body=None):
    headers = {"Origin": ORIGIN}
    data = None
    if body is not None:
        headers["Content-Type"] = "application/json"
        data = json.dumps(body).encode("utf-8")
    request = urllib.request.Request(ORIGIN + route, data=data, headers=headers)
    try:
        with urllib.request.urlopen(request, timeout=120) as response:
            return json.load(response)
    except urllib.error.HTTPError as error:
        details = error.read().decode("utf-8", errors="replace")
        raise RuntimeError(f"API request failed ({error.code}): {details}") from error


def smoke_test(work):
    # Import the local fixture generator without relying on a tests package.
    spec = importlib.util.spec_from_file_location(
        "release_fixture", ROOT / "tests" / "create_release_fixture.py")
    fixture = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fixture)

    data_root = work / "test-runtime"
    data_root.mkdir()
    expected = fixture.create_fixture(work / "sample")
    check_port()

    env = os.environ.copy()
    env["FILEGENOME_DATA_ROOT"] = str(data_root)
    env["FILEGENOME_ENGINE_PATH"] = str(STAGE / "engine" / ENGINE.name)
    env["FILEGENOME_UI_DIR"] = str(STAGE / "ui")
    # Test without MSYS2 or Python on PATH.
    env["PATH"] = os.pathsep.join([str(SYSTEM32), str(SYSTEM32.parent)])
    env.pop("FILEGENOME_DISABLE_CACHE", None)
    backend = STAGE / "backend" / "filegenome-backend" / "filegenome-backend.exe"
    log = work / "smoke-test.log"

    print("\nTesting the bundled backend and C++ engine...", flush=True)
    with log.open("wb") as output:
        process = subprocess.Popen([str(backend)], cwd=data_root, env=env,
                                   stdout=output, stderr=subprocess.STDOUT,
                                   creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        try:
            deadline = time.monotonic() + 30
            while time.monotonic() < deadline:
                if process.poll() is not None:
                    raise RuntimeError("Bundled backend stopped during startup.")
                try:
                    with urllib.request.urlopen(ORIGIN + "/api/health", timeout=1) as response:
                        if json.load(response).get("engine_available"):
                            break
                except OSError:
                    pass
                time.sleep(0.25)
            else:
                raise RuntimeError("Bundled backend did not become ready.")

            with urllib.request.urlopen(ORIGIN + "/ui/", timeout=5) as response:
                if b"FileGenome" not in response.read():
                    raise RuntimeError("Built interface was not served.")

            result = api_json("/api/scans", {"folder": str(work / "sample")})
            scan = result["scan"]
            for key, value in expected.items():
                if scan.get(key) != value:
                    raise RuntimeError(
                        f"Smoke test mismatch: {key}; expected {value}, got {scan.get(key)}"
                    )

            summary = api_json(f"/api/scans/{result['scan_id']}/summary")
            if summary["scan"]["file_count"] != expected["file_count"]:
                raise RuntimeError("Could not retrieve saved scan summary.")

            files = api_json(f"/api/scans/{result['scan_id']}/files?keyword=document")
            if files["count"] != 2:
                raise RuntimeError("File search failed the fixture check.")

            print("PASS: bundled scanner, duplicates, images, database, API and UI.", flush=True)
        finally:
            if process.poll() is None:
                subprocess.run([str(SYSTEM32 / "taskkill.exe"), "/PID",
                                str(process.pid), "/T", "/F"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                               check=False)
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()

    # Copy only the synthetic test log if the full build succeeds.
    (ROOT / "release").mkdir(exist_ok=True)
    shutil.copy2(log, ROOT / "release" / "smoke-test.log")


def main():
    if os.name != "nt" or struct_bits() != 64:
        raise RuntimeError("Run this build on 64-bit Windows using 64-bit Python.")
    check_port()
    if not ENGINE.is_file():
        raise RuntimeError("Build the C++ executable first: cmake --build build")
    if not (FRONTEND / "node_modules" / ".bin" / "electron-builder.cmd").is_file():
        raise RuntimeError("Install electron-builder in frontend first.")

    # Recreate only our reserved staging directory; never the user's database.
    if STAGE.is_symlink() or getattr(STAGE, "is_junction", lambda: False)():
        raise RuntimeError("Refusing to remove a linked staging directory.")
    if STAGE.exists():
        shutil.rmtree(STAGE)
    STAGE.mkdir(parents=True)

    command(["cmd.exe", "/d", "/c", "npm", "run", "build"], FRONTEND)
    shutil.copytree(FRONTEND / "dist", STAGE / "ui")
    stage_engine()

    (STAGE / "THIRD_PARTY_NOTICES.txt").write_text(
        "FileGenome uses Electron / Chromium, React, Lucide, Python, FastAPI, "
        "Uvicorn, PyInstaller, SQLite, OpenCV, OpenSSL and MSYS2 runtime libraries.\n"
        "Review licenses and redistributability of the exact dependencies before "
        "publishing an installer. MSYS2 license files are included when available.\n",
        encoding="utf-8"
    )

    with tempfile.TemporaryDirectory(prefix="filegenome-build-") as temporary:
        work = Path(temporary)
        freeze_backend(work)
        try:
            smoke_test(work)
        except Exception:
            log = work / "smoke-test.log"
            if log.is_file():
                (ROOT / "release").mkdir(exist_ok=True)
                shutil.copy2(log, ROOT / "release" / "smoke-test-failed.log")
            raise

    command(["cmd.exe", "/d", "/c", "npx", "--no-install", "electron-builder",
             "--win", "nsis", "--x64", "--config", "electron-builder.yml",
             "--publish", "never"], FRONTEND)

    print("\nBuild complete. Check the release folder:", ROOT / "release")


def struct_bits():
    import struct
    return struct.calcsize("P") * 8


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f"\nBuild failed: {error}", file=sys.stderr)
        sys.exit(1)
