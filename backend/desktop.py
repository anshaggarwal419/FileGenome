"""Serve the built React dashboard from the same local origin as the API."""
import os
from pathlib import Path

from fastapi import Request
from fastapi.staticfiles import StaticFiles

from backend.api import app

PROJECT_ROOT = Path(__file__).resolve().parent.parent
DIST_DIR = Path(os.environ.get("FILEGENOME_UI_DIR",
                              str(PROJECT_ROOT / "frontend" / "dist"))).resolve()

if not (DIST_DIR / "index.html").is_file():
    raise RuntimeError("Build the frontend first (npm run build).")


@app.middleware("http")
async def desktop_security_headers(request: Request, call_next):
    response = await call_next(request)

    if request.url.path == "/ui" or request.url.path.startswith("/ui/"):
        response.headers["Content-Security-Policy"] = (
            "default-src 'self'; "
            "script-src 'self'; "
            "style-src 'self' 'unsafe-inline'; "
            "img-src 'self' data:; "
            "font-src 'self'; "
            "connect-src 'self'; "
            "object-src 'none'; "
            "base-uri 'none'; "
            "frame-ancestors 'none'"
        )
        response.headers["X-Content-Type-Options"] = "nosniff"

    return response


app.mount(
    "/ui",
    StaticFiles(directory=DIST_DIR, html=True),
    name="desktop-ui"
)
