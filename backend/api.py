import re
import sqlite3
import subprocess

from contextlib import closing
from pathlib import Path
from threading import Lock
from typing import Literal

from fastapi import FastAPI, HTTPException, Query, Request
from fastapi.middleware.cors import CORSMiddleware
from fastapi.middleware.trustedhost import TrustedHostMiddleware
from pydantic import BaseModel, Field

from backend.search import search_files


# ==========================================
# PROJECT CONFIGURATION
# ==========================================

PROJECT_ROOT = Path(__file__).resolve().parent.parent

DATABASE_PATH = (
    PROJECT_ROOT / "database" / "filegenome.db"
)

ENGINE_PATH = (
    PROJECT_ROOT / "build" / "filegenome.exe"
)


# ==========================================
# FASTAPI APPLICATION
# ==========================================

app = FastAPI(
    title="FileGenome API",
    version="1.0.0"
)

scan_lock = Lock()

ALLOWED_ORIGINS = [
    "http://localhost:5173",
    "http://127.0.0.1:5173",
    "http://localhost:8000",
    "http://127.0.0.1:8000",
    "http://localhost:8001",
    "http://127.0.0.1:8001"
]

app.add_middleware(
    TrustedHostMiddleware,
    allowed_hosts=["localhost", "127.0.0.1"]
)

app.add_middleware(
    CORSMiddleware,
    allow_origins=ALLOWED_ORIGINS,
    allow_methods=["GET", "POST"],
    allow_headers=["Content-Type"]
)


# ==========================================
# REQUEST MODEL
# ==========================================

class ScanRequest(BaseModel):

    folder: str = Field(
        min_length=1,
        max_length=32767
    )


# ==========================================
# DATABASE HELPER FUNCTIONS
# ==========================================

def read_rows(sql, parameters=()):

    if not DATABASE_PATH.is_file():

        raise HTTPException(
            404,
            "Scan database not found."
        )

    try:

        uri = DATABASE_PATH.as_uri() + "?mode=ro"

        with closing(
            sqlite3.connect(uri, uri=True)
        ) as connection:

            connection.row_factory = sqlite3.Row

            rows = connection.execute(
                sql,
                parameters
            ).fetchall()

            return [dict(row) for row in rows]

    except sqlite3.Error as error:

        raise HTTPException(
            500,
            "Unable to read scan database."
        ) from error


def get_scan(scan_id: int):

    if not 1 <= scan_id < 2**63:

        raise HTTPException(404, "Scan not found.")

    rows = read_rows(
        "SELECT * FROM scans WHERE id = ?",
        (scan_id,)
    )

    if not rows:

        raise HTTPException(404, "Scan not found.")

    return rows[0]


# ==========================================
# API 1: SERVER HEALTH CHECK
# ==========================================

@app.get("/api/health")
def health():

    return {
        "status": "running",
        "engine_available": ENGINE_PATH.is_file(),
        "database_available": DATABASE_PATH.is_file(),
        "scan_running": scan_lock.locked()
    }


# ==========================================
# API 2: RUN C++ SCANNER
# ==========================================

@app.post("/api/scans", status_code=201)
def run_scan(body: ScanRequest, request: Request):

    origin = request.headers.get("origin")

    if origin and origin not in ALLOWED_ORIGINS:

        raise HTTPException(
            403,
            "Origin not allowed."
        )

    content_type = request.headers.get(
        "content-type", ""
    )

    if (
        content_type.split(";")[0].strip().lower()
        != "application/json"
    ):

        raise HTTPException(
            415,
            "JSON request required."
        )

    if any(
        c in body.folder
        for c in ("\r", "\n", "\0")
    ):

        raise HTTPException(
            400,
            "Invalid folder path."
        )


    # Validate folder path

    try:

        folder = Path(body.folder).expanduser()

        if not folder.is_absolute():

            raise ValueError(
                "Absolute folder path required."
            )

        folder = folder.resolve(strict=True)

        if not folder.is_dir():

            raise ValueError("Folder required.")

    except (OSError, RuntimeError, ValueError) as error:

        raise HTTPException(
            400,
            "Enter a valid absolute folder path."
        ) from error


    # Check whether C++ executable exists

    if not ENGINE_PATH.is_file():

        raise HTTPException(
            503,
            "Build the C++ engine first."
        )


    # Prevent simultaneous scans

    if not scan_lock.acquire(blocking=False):

        raise HTTPException(
            409,
            "A scan is already running."
        )


    try:

        # Execute C++ FileGenome engine

        result = subprocess.run(
            [str(ENGINE_PATH)],
            input=str(folder) + "\n",
            cwd=PROJECT_ROOT,
            capture_output=True,
            encoding="utf-8",
            errors="replace",
            timeout=900,
            shell=False
        )

        if result.returncode != 0:

            details = (
                result.stderr or result.stdout
            )[-1500:]

            raise HTTPException(
                500,
                f"C++ engine failed: {details}"
            )


        # Extract the scan ID from C++ output

        matches = re.findall(
            r"^Scan ID:[ \t]*(\d+)[ \t]*\r?$",
            result.stdout,
            re.MULTILINE
        )

        if not matches:

            raise HTTPException(
                500,
                "Engine did not report a scan ID."
            )

        scan_id = int(matches[-1])

        return {
            "message": "Scan completed",
            "scan_id": scan_id,
            "scan": get_scan(scan_id)
        }

    except subprocess.TimeoutExpired as error:

        raise HTTPException(
            504,
            "Scan exceeded the 15-minute limit."
        ) from error

    except OSError as error:

        raise HTTPException(
            500,
            "Unable to start C++ engine."
        ) from error

    finally:

        scan_lock.release()


# ==========================================
# API 3: SCAN HISTORY
# ==========================================

@app.get("/api/scans")
def list_scans(
    limit: int = Query(50, ge=1, le=200)
):

    if not DATABASE_PATH.is_file():

        return {"scans": []}

    return {
        "scans": read_rows(
            """
            SELECT *
            FROM scans
            ORDER BY id DESC
            LIMIT ?
            """,
            (limit,)
        )
    }


# ==========================================
# API 4: STORAGE SUMMARY
# ==========================================

@app.get("/api/scans/{scan_id}/summary")
def scan_summary(scan_id: int):

    scan = get_scan(scan_id)

    categories = read_rows(
        """
        SELECT
            category,
            COUNT(*) AS file_count,
            SUM(size_bytes) AS total_bytes

        FROM files

        WHERE scan_id = ?

        GROUP BY category

        ORDER BY total_bytes DESC
        """,
        (scan_id,)
    )

    largest = read_rows(
        """
        SELECT
            file_index,
            name,
            path,
            size_bytes,
            category

        FROM files

        WHERE scan_id = ?

        ORDER BY size_bytes DESC, file_index

        LIMIT 10
        """,
        (scan_id,)
    )

    return {
        "scan": scan,
        "categories": categories,
        "largest_files": largest
    }


# ==========================================
# API 5: FILE SEARCH
# ==========================================

@app.get("/api/scans/{scan_id}/files")
def find_files(
    scan_id: int,
    keyword: str = "",
    category: str = "",
    min_mib: int = Query(0, ge=0, le=10**9),
    limit: int = Query(100, ge=1, le=1000)
):

    get_scan(scan_id)

    try:

        _, files = search_files(
            keyword=keyword,
            category=category,
            min_mib=min_mib,
            limit=limit,
            scan_id=scan_id
        )

    except (sqlite3.Error, OSError, ValueError) as error:

        raise HTTPException(
            500,
            "File search failed."
        ) from error

    return {
        "scan_id": scan_id,
        "count": len(files),
        "files": files
    }


# ==========================================
# API 6: DUPLICATE GROUPS
# ==========================================

@app.get("/api/scans/{scan_id}/duplicates")
def duplicate_groups(
    scan_id: int,
    limit: int = Query(50, ge=1, le=200)
):

    get_scan(scan_id)

    groups = read_rows(
        """
        SELECT
            duplicate_group AS group_id,
            COUNT(*) AS file_count,
            MAX(size_bytes) AS file_size,

            (COUNT(*) - 1) * MAX(size_bytes)
                AS redundant_bytes

        FROM files

        WHERE scan_id = ?
          AND duplicate_group IS NOT NULL

        GROUP BY duplicate_group

        ORDER BY redundant_bytes DESC, group_id

        LIMIT ?
        """,
        (scan_id, limit)
    )

    return {
        "scan_id": scan_id,
        "groups": groups
    }


# ==========================================
# API 7: DUPLICATE GROUP MEMBERS
# ==========================================

@app.get("/api/scans/{scan_id}/duplicates/{group_id}")
def duplicate_members(
    scan_id: int,
    group_id: int,
    limit: int = Query(100, ge=1, le=1000),
    offset: int = Query(0, ge=0, le=2**31-1)
):

    get_scan(scan_id)

    if not 1 <= group_id < 2**63:

        raise HTTPException(
            404,
            "Invalid duplicate group."
        )

    files = read_rows(
        """
        SELECT
            file_index,
            name,
            path,
            size_bytes,
            sha256

        FROM files

        WHERE scan_id = ?
          AND duplicate_group = ?

        ORDER BY file_index

        LIMIT ? OFFSET ?
        """,
        (scan_id, group_id, limit, offset)
    )

    return {
        "group_id": group_id,
        "files": files
    }


# ==========================================
# API 8: FILE RELATIONSHIPS
# ==========================================

@app.get("/api/scans/{scan_id}/relationships")
def relationships(
    scan_id: int,
    kind: Literal[
        "exact_duplicate",
        "similar_image"
    ] | None = None,
    limit: int = Query(200, ge=1, le=1000),
    offset: int = Query(0, ge=0, le=2**31-1)
):

    get_scan(scan_id)

    edges = read_rows(
        """
        SELECT
            r.source_index,
            r.target_index,
            r.relationship_type,
            r.distance,

            a.name AS source_name,
            b.name AS target_name,

            a.path AS source_path,
            b.path AS target_path

        FROM relationships r

        JOIN files a
            ON a.scan_id = r.scan_id
            AND a.file_index = r.source_index

        JOIN files b
            ON b.scan_id = r.scan_id
            AND b.file_index = r.target_index

        WHERE r.scan_id = ?
          AND (? IS NULL OR r.relationship_type = ?)

        ORDER BY
            r.source_index,
            r.target_index,
            r.relationship_type

        LIMIT ? OFFSET ?
        """,
        (scan_id, kind, kind, limit, offset)
    )

    return {
        "scan_id": scan_id,
        "edges": edges
    }