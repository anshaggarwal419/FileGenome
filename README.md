# FileGenome

**Local storage intelligence and file relationship discovery for Windows.**

FileGenome is a read-only desktop application for understanding disk usage, finding exact duplicate files, identifying visually similar images, and exploring relationships between files. It combines a C++17 analysis engine with a Python API, a React dashboard, and an Electron desktop shell.

> This is a personal software engineering project. Scans run locally; file metadata and fingerprints are stored locally in SQLite. The application reports possible storage savings but does not automatically delete or move files.

## Application Preview

### Storage Dashboard
![Dashboard](docs/screenshots/overview.png)

### File Explorer
![File Explorer](docs/screenshots/file-explorer.png)

### Exact Duplicate Detection
![Duplicates](docs/screenshots/duplicates.png)

### Similar Image Detection
![Similar Images](docs/screenshots/similar-images.png)

### File Relationship Graph
![Relationships](docs/screenshots/relationships.png)

## Features

| Feature | Approach |
| --- | --- |
| Recursive file indexing | C++17 filesystem traversal and metadata collection |
| Storage breakdown | Extension-based categories and hash-map aggregation |
| Largest files | Bounded min-heap (top K) |
| Exact duplicates | File-size prefilter, streamed SHA-256, and byte-for-byte verification |
| Similar images | OpenCV, difference hashes (dHash), Hamming distance, and BK-tree search |
| File relationships | Graph edges and BFS connected components |
| Parallel analysis | Bounded worker pool |
| Persistent history | SQLite scan snapshots and metadata queries |
| Faster repeat scans | Persistent fingerprint cache keyed by file metadata |
| Desktop experience | React dashboard, Electron folder picker, and local FastAPI service |

## Architecture

```mermaid
flowchart TB
    U["Electron desktop shell"] --> R["React dashboard"]
    R --> A["FastAPI — local HTTP API"]
    A --> C["C++17 analysis engine"]
    C --> S["Filesystem scanner"]
    C --> D["Duplicate detector"]
    C --> I["Image similarity"]
    C --> G["Relationship graph"]
    C --> F["Worker pool and fingerprint cache"]
    C --> Q[("SQLite scan snapshots")]
    A --> Q
```

Electron manages the local backend lifecycle. FastAPI starts the C++ engine for scans and exposes saved results. The React interface displays storage categories, duplicates, similar images, relationship families, and historical scan snapshots.

## Algorithmic design

- **Top-K files:** maintain a min-heap of at most K entries rather than sorting all N files; time O(N log K), for K >= 2, and additional space O(K).
- **Exact duplicates:** group candidates by size first, hash only candidate files, then compare equal-hash candidates byte-for-byte. Hashing cost depends on bytes read, not only on file count. Files referring to the same underlying file are not treated as independent reclaimable copies when alias detection succeeds.
- **Image similarity:** compute a compact dHash using grayscale image resizing and adjacent pixel comparisons. Search by Hamming distance using a BK-tree, with performance dependent on the data and threshold.
- **Relationship graph:** connect duplicate families and recorded similar-image pairs; traverse connected components in O(V + E).
- **Concurrency:** limit worker count to avoid excessive simultaneous I/O. Performance depends on hardware, dataset, and workload.

## Project layout

```text
FileGenome/
├── CMakeLists.txt
├── engine/             # C++ headers and implementation
├── backend/            # FastAPI, SQLite queries and desktop entry points
├── frontend/           # React, Electron and application icon
├── tests/              # Thread-pool test, fixtures and benchmark
├── packaging/          # Windows release build script
├── database/           # Local generated data (not committed)
└── release/            # Generated installer (not committed)
```

## Build and run from source

The current target is 64-bit Windows. Use PowerShell from the repository root.

**Prerequisites:** Git, MSYS2 UCRT64 with a modern C++ compiler supporting C++17, CMake, Ninja, OpenSSL, OpenCV and SQLite development libraries; Python 3; Node.js and npm. The original build used GCC from MSYS2 UCRT64. Ensure the UCRT64 bin directory is on PATH and use compatible library builds from that environment.

### 1. Build the C++ engine

For a new build directory, assuming the default MSYS2 installation:

```powershell
$env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64
cmake --build build
```

If a build directory already exists, reuse its original CMake configuration and run only `cmake --build build`.

Run the command-line engine (enter a test folder when prompted):

```powershell
.\build\filegenome.exe
```

### 2. Prepare the backend

```powershell
py -m venv .venv
.\.venv\Scripts\python.exe -m pip install fastapi uvicorn
```

If the repository contains a maintained Python requirements file, install its dependencies instead.

### 3. Run the desktop application

```powershell
cd frontend
npm ci
npm run desktop
```

Use `npm install` instead if no package lockfile exists. The desktop launcher builds the dashboard and starts the local service. Close any other service using port 8001 before launching.

To test the API independently, stop the desktop app, then run from the repository root:

```powershell
.\.venv\Scripts\python.exe -m uvicorn backend.api:app --host 127.0.0.1 --port 8001
```

Interactive API documentation: http://127.0.0.1:8001/docs

## API overview

| Method | Endpoint | Purpose |
| --- | --- | --- |
| GET | `/api/health` | Engine and service availability |
| POST | `/api/scans` | Start a local folder scan |
| GET | `/api/scans` | Saved scans |
| GET | `/api/scans/{scan_id}/summary` | Storage analysis and performance |
| GET | `/api/scans/{scan_id}/files` | Search and filter indexed metadata |
| GET | `/api/scans/{scan_id}/duplicates` | Exact duplicate groups |
| GET | `/api/scans/{scan_id}/duplicates/{group_id}` | Group members |
| GET | `/api/scans/{scan_id}/relationships` | Relationship edges |

## Tests and benchmarks

From the project root, after building the engine:

```powershell
ctest --test-dir build --output-on-failure
py tests/benchmark.py
```

The synthetic benchmark creates 96 files totaling 192 MiB, including 24 exact duplicate groups and 96 MiB of redundant copies. It uses isolated temporary databases, validates the expected results, and reports medians over three repeated trials per configuration.

| Comparison | Configurations |
| --- | --- |
| Worker pool | One worker versus four workers, fingerprint caching disabled |
| Fingerprint cache | Four workers, first scan versus repeated scan |

The benchmark writes measured results to `tests/benchmark_results.csv`. Report the actual measurements with the hardware and workload used; do not infer universal speedups. The binary-file benchmark measures exact-duplicate performance, not image-analysis performance, and OS caching may influence timings.

## Windows installer

After building the C++ engine and installing frontend dependencies:

```powershell
.\.venv\Scripts\python.exe -m pip install "pyinstaller>=6.15,<7"
.\.venv\Scripts\python.exe packaging\build_windows.py
```

The build collects imported runtime DLLs, freezes the backend, builds the frontend, and smoke-tests the bundled engine and API against a synthetic fixture. Electron Builder then produces a Windows x64 NSIS installer under `release/`. See [RELEASE_SETUP.md](RELEASE_SETUP.md) for more details.

The installed application uses a separate writable user-data database, not the development database.

## Privacy and limitations

- Indexed metadata includes local paths and filenames; keep scan databases and screenshots containing personal details out of source control.
- Exact duplicate estimates are informational and may not equal physically reclaimable disk space.
- Image similarity is perceptual, not semantic; visually similar images are candidates for review, not interchangeable files.
- Fingerprint caching uses metadata as a change heuristic; equal size and modification time do not guarantee an unchanged file.
- Large similarity result sets may be capped for persisted details, so graph families reflect the stored edges.
- The API listens on loopback and is not an authenticated public web service.
- The Windows installer is unsigned. Review runtime and development dependencies, bundled third-party licenses, and signing before distributing binaries. Clean-machine and format-coverage testing remain important.
- Known vulnerabilities remain in the development and installer-building dependency chain. The production npm dependency audit currently reports zero findings, but a complete security assessment and installer signing are pending.

## Technology stack

C++17 · STL · OpenSSL · OpenCV · SQLite · CMake · Python · FastAPI · React · Vite · Electron · PyInstaller · NSIS
