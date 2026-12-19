import sqlite3
import argparse

from pathlib import Path
from contextlib import closing


PROJECT_ROOT = Path(__file__).resolve().parent.parent

DATABASE_PATH = PROJECT_ROOT / "database" / "filegenome.db"


def search_files(
    keyword="",
    category="",
    min_mib=0,
    limit=20,
    scan_id=None
):

    if not DATABASE_PATH.exists():
        raise FileNotFoundError("FileGenome database not found.")

    if min_mib < 0:
        raise ValueError("Minimum size cannot be negative.")

    if not 1 <= limit <= 1000:
        raise ValueError("Limit must be between 1 and 1000.")

    database_uri = DATABASE_PATH.as_uri() + "?mode=ro"

    with closing(
        sqlite3.connect(database_uri, uri=True)
    ) as connection:

        connection.row_factory = sqlite3.Row

        if scan_id is None:

            row = connection.execute(
                "SELECT MAX(id) AS id FROM scans"
            ).fetchone()

            scan_id = row["id"]

        if scan_id is None:
            raise ValueError("No scans found in the database.")

        scan = connection.execute(
            "SELECT id FROM scans WHERE id = ?",
            (scan_id,)
        ).fetchone()

        if scan is None:
            raise ValueError("Requested scan does not exist.")

        query = """
            SELECT
                name,
                path,
                extension,
                size_bytes,
                category,
                duplicate_group,
                family_id
            FROM files
            WHERE scan_id = ?
        """

        parameters = [scan_id]

        # Search by filename
        if keyword:

            query += """
                AND INSTR(LOWER(name), LOWER(?)) > 0
            """

            parameters.append(keyword)

        # Search by category
        if category:

            query += """
                AND category = ? COLLATE NOCASE
            """

            parameters.append(category)

        # Minimum file size
        if min_mib > 0:

            query += " AND size_bytes >= ?"

            parameters.append(
                min_mib * 1024 * 1024
            )

        # Sort largest files first
        query += """
            ORDER BY size_bytes DESC, name ASC
            LIMIT ?
        """

        parameters.append(limit)

        rows = connection.execute(
            query,
            parameters
        ).fetchall()

        return scan_id, [dict(row) for row in rows]


def display_results(scan_id, files):

    print("\n===== FileGenome Search =====")

    print(f"Scan ID: {scan_id}")
    print(f"Results returned: {len(files)}")

    for index, file in enumerate(files, start=1):

        size_mib = file["size_bytes"] / (1024 * 1024)

        print("\n------------------------------")

        print(f"Result: {index}")
        print(f"Name: {file['name']}")
        print(f"Path: {file['path']}")
        print(f"Category: {file['category']}")
        print(f"Size: {size_mib:.4f} MiB")


def main():

    parser = argparse.ArgumentParser(
        description="FileGenome Search Engine"
    )

    parser.add_argument(
        "--keyword",
        default=""
    )

    parser.add_argument(
        "--category",
        default=""
    )

    parser.add_argument(
        "--min-mib",
        type=int,
        default=0
    )

    parser.add_argument(
        "--limit",
        type=int,
        default=20
    )

    parser.add_argument(
        "--scan-id",
        type=int,
        default=None
    )

    args = parser.parse_args()

    try:

        scan_id, files = search_files(
            keyword=args.keyword,
            category=args.category,
            min_mib=args.min_mib,
            limit=args.limit,
            scan_id=args.scan_id
        )

        display_results(scan_id, files)

    except (sqlite3.Error, OSError, ValueError) as error:

        parser.exit(
            1,
            f"Search failed: {error}\n"
        )


if __name__ == "__main__":
    main()