# MergePilot

**MergePilot** is a C++ Data Structures & Algorithms (DSA) project and desktop tool that analyzes open Pull Requests, detects dependencies and overlapping-file conflicts, blocks PRs whose prerequisites are still in draft/blocked state, and computes a deterministic merge order.

---

## Key Features

- **Dependency Graph & Topological Scheduling (`DependencyGraph`, `MergeScheduler`)**
  - Detects PR dependencies from:
    1. Stacked base branches (`baseRefName == headRefName`)
    2. Shared commit history (strict commit subset matching)
    3. Explicit PR body references (`Depends on #N`, `Blocked by #N`, `Requires #N`)
  - Transitive blocking: automatically excludes ready PRs whose prerequisite (or ancestor prerequisite) is `draft` or `CHANGES_REQUESTED`.
  - Detects circular dependencies (`MergeScheduler::schedule()`).
- **Conflict Detection (`ConflictDetector`)**
  - Maps modified files to PRs via hash tables and builds an undirected conflict graph to flag overlapping-file PR pairs.
- **Deterministic Ordering (`ComparePR`)**
  - Priority queue (min-heap behavior) ordering ready PRs by **fewest modified files** first, with **oldest PR (`#number`)** as tie-breaker.
- **3 Modes (CLI + Desktop UI)**
  1. **My GitHub Repos** — Fetch open PRs via `gh` CLI and optionally merge them sequentially (`merge`, `squash`, or `rebase`).
  2. **Public GitHub Repo (Read-Only Demo)** — Analyze any `owner/name` repository using paginated GraphQL (`gh api graphql --paginate`).
  3. **500-PR SQLite Demo** — Benchmark the engine offline on a 500-PR dataset (`data/mergepilot_demo.db`).
- **Desktop UI (`ui/app.py`)**
  - Dark-themed Tkinter desktop app with KPI summary cards, filterable Merge Schedule + PR Details inspector, Conflicts explorer, Blocked PRs view, and **CSV/JSON export**.

---

## Project Structure

```text
merge-plot/
├── src/
│   ├── main.cpp                    # CLI entry point (interactive & --json modes)
│   ├── models/
│   │   ├── PullRequest.cpp         # PullRequest struct
│   │   └── ComparePR.cpp           # Priority-queue comparator
│   ├── core/
│   │   ├── DependencyGraph.cpp     # Directed graph (adjacency list + indegree)
│   │   ├── ConflictDetector.cpp    # File-to-PR hash map + conflict graph
│   │   └── MergeScheduler.cpp      # Priority-aware Kahn's topological sort
│   └── clients/
│       ├── GitHubClient.cpp        # GitHub CLI GraphQL integration & JSON parser
│       └── DatabaseClient.cpp      # SQLite loader
├── ui/
│   └── app.py                      # Tkinter desktop application
├── scripts/
│   └── seed_db.py                  # Generates 500-PR SQLite demo database
├── data/
│   └── mergepilot_demo.db          # Pre-seeded 500-PR SQLite database
└── .gitignore
```

---

## Data Structures & Complexity Analysis

Let $V$ be the number of PRs, $E$ be the number of dependency edges, $F$ be the average number of files modified per PR, and $C$ be the number of conflicting PR pairs.

| Module | Data Structures Used | Time Complexity | Space Complexity |
| :--- | :--- | :--- | :--- |
| `DependencyGraph` | Adjacency list (`vector<vector<int>>`), `indegree` array | $O(V + E)$ | $O(V + E)$ |
| `ConflictDetector` | Hash map (`unordered_map<string, vector<int>>`), Hash sets (`vector<unordered_set<int>>`) | $O(V \cdot F + C)$ | $O(V \cdot F + C)$ |
| `ComparePR` + Heap | Binary heap (`std::priority_queue`) | $O(\log V)$ per push/pop | $O(V)$ |
| `MergeScheduler` | Kahn's Topological Sort + Priority Queue | $O((V + E) \log V)$ | $O(V + E)$ |

---

## Build & Run

### Prerequisites
- `g++` (C++17 or newer)
- `python` (Python 3.10+, uses built-in `tkinter`, `sqlite3`, `csv`, `json`)
- [GitHub CLI (`gh`)](https://cli.github.com/) authenticated with `gh auth login` (for live GitHub modes)

### 1. Compile the C++ Engine
```powershell
g++ -std=c++17 src/main.cpp -o mergepilot.exe
```

### 2. Launch the Desktop UI
```powershell
python ui/app.py
```

### 3. Or Run the CLI Directly
```powershell
.\mergepilot.exe
```

Non-interactive JSON mode (used by the UI):
```powershell
.\mergepilot.exe --json --repo topoteretes/cognee
.\mergepilot.exe --json --demo data/mergepilot_demo.db
.\mergepilot.exe --json --list-repos
```

### 4. Re-seed the 500-PR SQLite Demo (Optional)
```powershell
python scripts/seed_db.py
```

---

## Observed Benchmarks
- **Live GitHub (`topoteretes/cognee`):** `320` ready PRs scheduled, `7` PRs transitively blocked behind a draft PR (`#6930`), `1,763` conflict pairs detected in **4 ms**.
- **Offline SQLite Demo (`500` PRs, `1,221` file entries, `238` dependencies):** `500 / 500` PRs scheduled, `59,778` conflict pairs detected in **~40–46 ms**.
