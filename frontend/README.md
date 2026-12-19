# FileGenome React frontend

This source connects to the existing FileGenome FastAPI backend at
`http://127.0.0.1:8001/api`. The backend must be running and permit
`http://127.0.0.1:5173` in ALLOWED_ORIGINS.

## Windows setup
Extract these files into the existing FileGenome/frontend folder (package.json
must be directly inside frontend). Do not overwrite your C++ engine or backend.
From the project root, in one PowerShell terminal:
```powershell
.\.venv\Scripts\python.exe -m uvicorn backend.api:app --host 127.0.0.1 --port 8001
```
In a second terminal from the project root:
```powershell
cd frontend
npm install
npm run dev
```
Open http://127.0.0.1:5173. Use an existing absolute folder path in Start scan.
To build the frontend: npm run build.

If your API uses another port, copy .env.example to .env.local and change
VITE_API_BASE, then restart Vite.

## Features
- Scan folders using the existing POST /api/scans API.
- View saved scans, category size distribution, timing, and largest files.
- Search indexed file metadata and filter by category/minimum size.
- View verified duplicate groups and their paginated members.
- Inspect similar image pairs and a neighborhood of the relationship graph.
- No deletion, thumbnail fetching, real-time percent progress, or native folder
  picker. Those are not supported by the current API. Graph view shows only
  the current page of stored edges, not the entire filesystem graph.

This frontend is local-only. Do not bind the existing unauthenticated backend
to a public network. No user filenames are sent to external services.
