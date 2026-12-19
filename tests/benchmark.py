import os
from contextlib import closing
import time
import random
import sqlite3
import tempfile
import subprocess
import statistics
import shutil
import csv

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENGINE = ROOT / "build" / "filegenome.exe"

REPEATS = 3
FILE_SIZE = 2 * 1024 * 1024


def create_dataset(folder):

    folder.mkdir(parents=True, exist_ok=True)

    rng = random.Random(42)

    # Create 24 duplicate groups.
    # Each group contains 3 identical files.

    for i in range(24):

        original = folder / f"group_{i}_original.bin"

        original.write_bytes(
            rng.randbytes(FILE_SIZE)
        )

        for j in range(2):

            shutil.copyfile(
                original,
                folder / f"group_{i}_copy_{j}.bin"
            )

    # Create 24 unique files.

    for i in range(24):

        path = folder / f"unique_{i}.bin"

        path.write_bytes(
            rng.randbytes(FILE_SIZE)
        )


def run_scan(dataset, workdir, threads, cache_enabled):

    workdir.mkdir(parents=True, exist_ok=True)

    (workdir / "database").mkdir(exist_ok=True)

    env = os.environ.copy()

    env["FILEGENOME_THREADS"] = str(threads)

    env.pop("FILEGENOME_DISABLE_CACHE", None)

    if not cache_enabled:

        env["FILEGENOME_DISABLE_CACHE"] = "1"

    start = time.perf_counter()

    result = subprocess.run(
        [str(ENGINE)],
        input=str(dataset) + "\n",
        text=True,
        encoding="utf-8",
        errors="replace",
        capture_output=True,
        cwd=workdir,
        env=env,
        timeout=300
    )

    elapsed = time.perf_counter() - start

    if result.returncode != 0:

        raise RuntimeError(
            result.stdout + "\n" + result.stderr
        )

    db_path = workdir / "database" / "filegenome.db"

    if not db_path.exists():

        raise RuntimeError("Scan database not created.")

    with closing(sqlite3.connect(db_path)) as connection:

        row = connection.execute("""
            SELECT
                file_count,
                duplicate_groups,
                redundant_bytes,
                scan_seconds,
                duplicate_seconds,
                image_seconds,
                graph_seconds
            FROM scans
            ORDER BY id DESC
            LIMIT 1
        """).fetchone()

    if row is None:

        raise RuntimeError("No scan result found.")

    if row[:3] != (96, 24, 96 * 1024 * 1024):

        raise RuntimeError(
            f"Unexpected scan results: {row[:3]}"
        )

    return {
        "total_seconds": elapsed,
        "scan_seconds": row[3],
        "duplicate_seconds": row[4],
        "image_seconds": row[5],
        "graph_seconds": row[6]
    }


def main():

    if not ENGINE.exists():

        print("Engine executable not found.")
        print("Run cmake --build build first.")
        return

    results = {
        "Single thread": [],
        "Four threads": [],
        "Cold cache": [],
        "Warm cache": []
    }

    with tempfile.TemporaryDirectory() as temporary:

        base = Path(temporary)

        dataset = base / "dataset"

        print("Creating benchmark dataset...")

        create_dataset(dataset)

        print("Files: 96")
        print("Dataset size: 192 MiB")
        print("Expected duplicate groups: 24")
        print("Expected redundant data: 96 MiB")

        for i in range(REPEATS):

            print(f"\nTrial {i + 1}/{REPEATS}")

            configurations = [
                ("Single thread", 1, False),
                ("Four threads", 4, False)
            ]

            # Alternate execution order to
            # reduce systematic ordering bias.

            if i % 2 == 1:

                configurations.reverse()

            for name, threads, cache in configurations:

                print(f"Running {name}...")

                result = run_scan(
                    dataset,
                    base / f"{name}_{i}",
                    threads,
                    cache
                )

                results[name].append(result)

            cache_dir = base / f"cache_{i}"

            print("Running cold cache...")

            results["Cold cache"].append(
                run_scan(dataset, cache_dir, 4, True)
            )

            print("Running warm cache...")

            results["Warm cache"].append(
                run_scan(dataset, cache_dir, 4, True)
            )

    print("\n===== FileGenome Benchmark =====")

    medians = {}

    for name, measurements in results.items():

        medians[name] = statistics.median(
            item["total_seconds"]
            for item in measurements
        )

        duplicate_time = statistics.median(
            item["duplicate_seconds"]
            for item in measurements
        )

        print(f"\n{name}")
        print(f"Total time: {medians[name]:.3f} seconds")
        print(f"Duplicate detection: {duplicate_time:.3f} seconds")

    thread_speedup = (
        medians["Single thread"] /
        medians["Four threads"]
    )

    cache_speedup = (
        medians["Cold cache"] /
        medians["Warm cache"]
    )

    print("\n===== Performance Improvements =====")

    print(f"Multithreading speedup: {thread_speedup:.2f}x")
    print(f"Caching speedup: {cache_speedup:.2f}x")

    output = ROOT / "tests" / "benchmark_results.csv"

    with output.open("w", newline="") as file:

        writer = csv.DictWriter(
            file,
            fieldnames=[
                "configuration",
                "trial",
                "total_seconds",
                "scan_seconds",
                "duplicate_seconds",
                "image_seconds",
                "graph_seconds"
            ]
        )

        writer.writeheader()

        for name, measurements in results.items():

            for i, measurement in enumerate(measurements):

                writer.writerow({
                    "configuration": name,
                    "trial": i + 1,
                    **measurement
                })

    print(f"\nResults saved to: {output}")
    print("Benchmark completed successfully!")


if __name__ == "__main__":

    main()