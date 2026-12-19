# FileGenome desktop integration

This update is designed for the React frontend provided in the previous
FileGenome development step. It adds Electron, a native folder chooser, and
automatic local FastAPI process management.

## Setup on Windows

1. Stop the old React and FastAPI development servers using Ctrl+C in their
   respective VS Code terminals. Port 8001 must be free.
2. Extract this update into the **inner FileGenome project root**, where
   CMakeLists.txt is found. Allow replacement of the listed frontend files.
   Do not delete or overwrite the engine, build directory, SQLite databases,
   backend/api.py, or your virtual environment.
3. From the project root, open PowerShell and run:

   ```powershell
   cd frontend
   npm install
   npm run desktop
   ```

The Electron application builds React, starts backend.desktop:app on
127.0.0.1:8001, waits until it is ready, and opens the dashboard at /ui/.
The Browse button opens the operating system's folder chooser. Start scan
uses the same backend API as before.

The C++ engine and Python .venv must already be available on this computer.
The MSYS2 runtime must remain installed and available through PATH.
The dashboard continues to work in browser development mode using npm run dev,
with FastAPI started separately as before.

No installer is included yet. This is the development desktop application;
bundling Python, C++ runtime DLLs, and writable database paths is a later
packaging step. It does not delete or modify scanned files.
