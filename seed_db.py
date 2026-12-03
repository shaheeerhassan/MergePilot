"""
Seed a SQLite database (mergepilot_demo.db) with 500 realistic Pull Requests,
file modifications (for ConflictDetector), and DAG dependencies (for DependencyGraph).

Usage:
    python seed_db.py
    python seed_db.py --count 500 --db mergepilot_demo.db
    python seed_db.py --with-cycle
"""

import argparse
import os
import random
import sqlite3

PREFIXES = ["feat", "fix", "refactor", "perf", "chore", "hotfix"]
MODULES = [
    "auth", "api", "db", "cache", "payments",
    "search", "ui", "metrics", "notifications", "billing",
]
ACTIONS = [
    "add rate limiter middleware",
    "optimize query indexing",
    "fix null pointer on empty payload",
    "implement retry with exponential backoff",
    "refactor connection pool lifecycle",
    "update validation schema",
    "reduce memory allocation in hot path",
    "support batch endpoint pagination",
    "harden session token rotation",
    "clean up deprecated config flags",
]

FILE_POOL = [
    "src/auth/jwt.cpp",
    "src/auth/session.cpp",
    "src/auth/oauth.cpp",
    "src/api/router.cpp",
    "src/api/middleware.cpp",
    "src/api/rate_limiter.cpp",
    "src/api/validators.cpp",
    "src/db/connection_pool.cpp",
    "src/db/query_builder.cpp",
    "src/db/migrations.cpp",
    "src/cache/redis_client.cpp",
    "src/cache/eviction.cpp",
    "src/payments/stripe_gateway.cpp",
    "src/payments/checkout.cpp",
    "src/payments/webhooks.cpp",
    "src/search/indexer.cpp",
    "src/search/tokenizer.cpp",
    "src/ui/dashboard.tsx",
    "src/ui/pr_table.tsx",
    "src/ui/conflict_view.tsx",
    "src/metrics/collector.cpp",
    "src/metrics/exporter.cpp",
    "src/notifications/mailer.cpp",
    "src/notifications/slack_hook.cpp",
    "src/billing/invoice.cpp",
    "src/billing/ledger.cpp",
    "src/core/config.cpp",
    "src/core/logger.cpp",
    "src/core/errors.cpp",
    "src/core/thread_pool.cpp",
]


def seed_database(db_path: str, count: int, with_cycle: bool, seed: int) -> None:
    rng = random.Random(seed)

    if os.path.exists(db_path):
        os.remove(db_path)

    conn = sqlite3.connect(db_path)
    cur = conn.cursor()

    cur.execute("""
        CREATE TABLE prs (
            id TEXT PRIMARY KEY,
            title TEXT NOT NULL,
            priority INTEGER NOT NULL,
            estimated_time INTEGER NOT NULL,
            status TEXT NOT NULL
        )
    """)

    cur.execute("""
        CREATE TABLE pr_files (
            pr_id TEXT NOT NULL,
            file_path TEXT NOT NULL,
            FOREIGN KEY (pr_id) REFERENCES prs(id)
        )
    """)

    cur.execute("""
        CREATE TABLE pr_dependencies (
            pr_id TEXT NOT NULL,
            depends_on_id TEXT NOT NULL,
            FOREIGN KEY (pr_id) REFERENCES prs(id),
            FOREIGN KEY (depends_on_id) REFERENCES prs(id)
        )
    """)

    pr_rows = []
    file_rows = []
    dep_rows = []

    for i in range(1, count + 1):
        pr_id = f"#{i}"
        prefix = rng.choice(PREFIXES)
        module = rng.choice(MODULES)
        action = rng.choice(ACTIONS)
        title = f"{prefix}({module}): {action}"

        # Hotfixes get higher priority on average
        if prefix == "hotfix":
            priority = rng.choice([4, 5, 5])
        elif prefix == "fix":
            priority = rng.choice([3, 4, 4, 5])
        else:
            priority = rng.choices([1, 2, 3, 4, 5], weights=[15, 25, 30, 20, 10])[0]

        num_files = rng.randint(1, 4)
        # Prefer files in the same module, plus occasional shared core files
        module_files = [f for f in FILE_POOL if f"/{module}/" in f or "/core/" in f]
        chosen_files = rng.sample(module_files if len(module_files) >= num_files else FILE_POOL, num_files)

        estimated_time = max(5, num_files * rng.randint(4, 12))
        status = "ready"

        pr_rows.append((pr_id, title, priority, estimated_time, status))
        for f in chosen_files:
            file_rows.append((pr_id, f))

        # Add 0-2 dependencies strictly pointing to earlier PRs (guarantees a DAG)
        if i > 1 and rng.random() < 0.35:
            num_deps = rng.choice([1, 1, 2])
            window_start = max(1, i - 25)
            candidates = list(range(window_start, i))
            for dep_num in rng.sample(candidates, min(num_deps, len(candidates))):
                dep_rows.append((pr_id, f"#{dep_num}"))

    if with_cycle and count >= 2:
        dep_rows.append(("#1", "#2"))
        dep_rows.append(("#2", "#1"))

    cur.executemany("INSERT INTO prs VALUES (?, ?, ?, ?, ?)", pr_rows)
    cur.executemany("INSERT INTO pr_files VALUES (?, ?)", file_rows)
    cur.executemany("INSERT INTO pr_dependencies VALUES (?, ?)", dep_rows)

    conn.commit()
    conn.close()

    print(
        f"Seeded '{db_path}' with {len(pr_rows)} PRs, "
        f"{len(file_rows)} file entries, and {len(dep_rows)} dependencies"
        + (" (with cycle)." if with_cycle else ".")
    )


def main() -> None:
    parser = argparse.ArgumentParser(description="Seed SQLite demo DB for MergePilot.")
    parser.add_argument("--db", default="mergepilot_demo.db", help="Output SQLite file path.")
    parser.add_argument("--count", type=int, default=500, help="Number of PRs to generate.")
    parser.add_argument("--with-cycle", action="store_true", help="Inject a circular dependency.")
    parser.add_argument("--seed", type=int, default=42, help="Random seed for reproducibility.")
    args = parser.parse_args()

    seed_database(args.db, args.count, args.with_cycle, args.seed)


if __name__ == "__main__":
    main()
