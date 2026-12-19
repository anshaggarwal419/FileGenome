"""Entry point for the frozen local FastAPI backend."""
import ctypes
import os
import subprocess
import sys
from pathlib import Path

import uvicorn
from backend import api, search

# The original API and CLI search share this writable database.
DATA_ROOT = Path(os.environ["FILEGENOME_DATA_ROOT"]).resolve()
ENGINE = Path(os.environ["FILEGENOME_ENGINE_PATH"]).resolve()
UI_DIR = Path(os.environ["FILEGENOME_UI_DIR"]).resolve()

(DATA_ROOT / "database").mkdir(parents=True, exist_ok=True)
if not ENGINE.is_file() or not (UI_DIR / "index.html").is_file():
    raise RuntimeError("Bundled engine or frontend is missing.")

api.PROJECT_ROOT = DATA_ROOT
api.DATABASE_PATH = DATA_ROOT / "database" / "filegenome.db"
api.ENGINE_PATH = ENGINE
search.DATABASE_PATH = api.DATABASE_PATH

# The API has an explicit origin check on scan submission.
for origin in ("http://127.0.0.1:8001", "http://localhost:8001"):
    if origin not in api.ALLOWED_ORIGINS:
        api.ALLOWED_ORIGINS.append(origin)


class EngineProcess:
    """Run the external C++ engine without inheriting the frozen DLL directory."""

    TimeoutExpired = subprocess.TimeoutExpired

    @staticmethod
    def run(*args, input=None, capture_output=False, timeout=None,
            check=False, **kwargs):

        if os.name != "nt" or not getattr(sys, "frozen", False):
            return subprocess.run(
                *args, input=input, capture_output=capture_output,
                timeout=timeout, check=check, **kwargs
            )

        # Preserve subprocess.run semantics used by backend.api.
        if input is not None:
            kwargs["stdin"] = subprocess.PIPE
        if capture_output:
            kwargs["stdout"] = subprocess.PIPE
            kwargs["stderr"] = subprocess.PIPE

        # PyInstaller sets the Windows DLL search directory. Reset it only
        # during process creation, then restore the Python process setting.
        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        set_directory = kernel32.SetDllDirectoryW
        set_directory.argtypes = [ctypes.c_wchar_p]
        set_directory.restype = ctypes.c_int

        if not set_directory(None):
            raise ctypes.WinError(ctypes.get_last_error())

        process = None
        try:
            process = subprocess.Popen(*args, **kwargs)
        finally:
            if not set_directory(str(sys._MEIPASS)):
                if process is not None:
                    process.kill()
                    process.wait()
                raise ctypes.WinError(ctypes.get_last_error())

        with process:
            try:
                stdout, stderr = process.communicate(input, timeout=timeout)
            except subprocess.TimeoutExpired:
                process.kill()
                process.communicate()
                raise
            except BaseException:
                process.kill()
                process.wait()
                raise

            if check and process.returncode:
                raise subprocess.CalledProcessError(
                    process.returncode, process.args, stdout, stderr
                )

            return subprocess.CompletedProcess(
                process.args, process.returncode, stdout, stderr
            )


# Patch only this module's engine runner, not Python's global subprocess module.
api.subprocess = EngineProcess

# Import after the runtime locations are configured.
from backend.desktop import app

if __name__ == "__main__":
    uvicorn.run(app, host="127.0.0.1", port=8001,
                loop="asyncio", http="h11", ws="none", lifespan="on")
