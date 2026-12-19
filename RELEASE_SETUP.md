# FileGenome Windows release preparation

This update adds a Windows x64 installer build. It is designed to be applied
after the Electron development app works. It keeps your original C++ engine,
API, search module, and development SQLite database unchanged.

## Build

1. Close FileGenome and stop any manually running servers on port 8001.
2. Extract the ZIP into the inner FileGenome root containing CMakeLists.txt,
   allowing replacement of the two updated desktop integration files.
3. From the root run these PowerShell commands:

```powershell
.\.venv\Scripts\python.exe -m pip install "pyinstaller>=6.15,<7"
cd frontend
npm install --save-dev electron-builder@26.18.0
cd ..
.\.venv\Scripts\python.exe packaging\build_windows.py
```

The script uses the existing CMake Release executable, builds React,
collects imported MSYS2 runtime DLLs recursively, freezes Python through
PyInstaller, and tests the bundled application against eight synthetic
files using an isolated temporary database. If the test fails, it stops
before running electron-builder. Once the test passes, electron-builder
generates a local unsigned NSIS setup executable in release/.

Default build input: build/filegenome.exe, C:\msys64\ucrt64\bin, existing
64-bit Python environment and Electron frontend.

If MSYS2 is installed elsewhere, set FILEGENOME_MSYS2_BIN to its ucrt64/bin
directory in PowerShell before running the script.

## Test the installer

Open release/ and run the installer you built. Launch FileGenome from
the Start menu. Use Browse to choose a small test folder and start a scan.
Close and reopen to verify saved history. Test on a clean 64-bit Windows
machine without development tools before calling the installer portable.

The packaged app stores new scan databases in its own writable user-data
storage folder, separate from your development project's database.
Development scan history is intentionally not bundled with the installer.
Existing development mode still works with npm run desktop.

## Limits

The installer is unsigned. A signing certificate and review of all bundled
third-party licenses are necessary considerations for public distribution.
The dependency import walk captures linked DLLs; dynamically loaded OpenCV
plugins may require additional packaging for other formats. The smoke test
checks PNG decoding, exact duplicates, the database, search and API.
The API remains local-only and unauthenticated; it is not a web service
for public deployment.
