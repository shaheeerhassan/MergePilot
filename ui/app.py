import csv
import json
import os
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

# Dark Developer Theme Palette
BG_CANVAS = "#0D1117"
BG_PANEL = "#161B22"
BG_INPUT = "#21262D"
BORDER = "#30363D"
TEXT_PRIMARY = "#E6EDF3"
TEXT_MUTED = "#8B949E"
ACCENT_BLUE = "#58A6FF"
ACCENT_GREEN = "#3FB950"
ACCENT_AMBER = "#D29922"
ACCENT_RED = "#F85149"

FONT_UI = ("Segoe UI", 10)
FONT_BOLD = ("Segoe UI", 10, "bold")
FONT_TITLE = ("Segoe UI", 15, "bold")
FONT_KPI = ("Consolas", 18, "bold")
FONT_MONO = ("Consolas", 10)


class MergePilotApp(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("MergePilot — PR Dependency & Conflict Scheduler")
        self.geometry("1220x780")
        self.minsize(980, 640)
        self.configure(bg=BG_CANVAS)

        self.root_dir = getattr(
            sys, "_MEIPASS", os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
        )
        self.exe_path = os.path.join(self.root_dir, "mergepilot.exe")

        self.current_data = None
        self.conflict_lookup = {}
        self.pr_lookup = {}
        self.is_busy = False

        self._configure_styles()
        self._build_ui()
        self._on_mode_change()

    def _configure_styles(self):
        style = ttk.Style(self)
        style.theme_use("clam")

        style.configure("TFrame", background=BG_CANVAS)
        style.configure("Panel.TFrame", background=BG_PANEL)
        style.configure("TLabel", background=BG_CANVAS, foreground=TEXT_PRIMARY, font=FONT_UI)
        style.configure("Panel.TLabel", background=BG_PANEL, foreground=TEXT_PRIMARY, font=FONT_UI)
        style.configure("Muted.TLabel", background=BG_PANEL, foreground=TEXT_MUTED, font=("Segoe UI", 9))

        style.configure(
            "Accent.TButton",
            background=ACCENT_BLUE,
            foreground="#0D1117",
            font=FONT_BOLD,
            borderwidth=0,
            padding=(14, 7),
        )
        style.map("Accent.TButton", background=[("active", "#79C0FF"), ("disabled", BG_INPUT)])

        style.configure(
            "Danger.TButton",
            background=ACCENT_GREEN,
            foreground="#0D1117",
            font=FONT_BOLD,
            borderwidth=0,
            padding=(12, 6),
        )
        style.map("Danger.TButton", background=[("active", "#56D364"), ("disabled", BG_INPUT)])

        style.configure(
            "Secondary.TButton",
            background=BG_INPUT,
            foreground=TEXT_PRIMARY,
            font=FONT_UI,
            borderwidth=1,
            padding=(10, 6),
        )
        style.map("Secondary.TButton", background=[("active", BORDER)])

        style.configure(
            "TNotebook",
            background=BG_CANVAS,
            borderwidth=0,
            tabmargins=[0, 0, 0, 0],
        )
        style.configure(
            "TNotebook.Tab",
            background=BG_PANEL,
            foreground=TEXT_MUTED,
            font=FONT_BOLD,
            padding=(16, 8),
            borderwidth=0,
        )
        style.map(
            "TNotebook.Tab",
            background=[("selected", BG_INPUT)],
            foreground=[("selected", TEXT_PRIMARY)],
        )

        style.configure(
            "Treeview",
            background=BG_PANEL,
            foreground=TEXT_PRIMARY,
            fieldbackground=BG_PANEL,
            borderwidth=0,
            rowheight=28,
            font=FONT_UI,
        )
        style.configure(
            "Treeview.Heading",
            background=BG_INPUT,
            foreground=TEXT_PRIMARY,
            font=FONT_BOLD,
            borderwidth=0,
            relief="flat",
        )
        style.map("Treeview", background=[("selected", "#1F6FEB")], foreground=[("selected", "#FFFFFF")])

    def _build_ui(self):
        # 1. Header & Control Bar
        header = tk.Frame(self, bg=BG_PANEL, highlightbackground=BORDER, highlightthickness=1)
        header.pack(fill="x", padx=14, pady=(14, 8))

        top_row = tk.Frame(header, bg=BG_PANEL)
        top_row.pack(fill="x", padx=14, pady=(10, 6))

        tk.Label(
            top_row, text="MergePilot", font=FONT_TITLE, bg=BG_PANEL, fg=TEXT_PRIMARY
        ).pack(side="left")
        tk.Label(
            top_row,
            text="  PR Dependency & Conflict Scheduler",
            font=FONT_UI,
            bg=BG_PANEL,
            fg=TEXT_MUTED,
        ).pack(side="left", pady=(3, 0))

        self.status_label = tk.Label(
            top_row, text="Ready", font=FONT_MONO, bg=BG_PANEL, fg=ACCENT_GREEN
        )
        self.status_label.pack(side="right")

        controls = tk.Frame(header, bg=BG_PANEL)
        controls.pack(fill="x", padx=14, pady=(4, 12))

        tk.Label(controls, text="Mode:", font=FONT_BOLD, bg=BG_PANEL, fg=TEXT_PRIMARY).pack(
            side="left", padx=(0, 8)
        )

        self.mode_var = tk.StringVar(value="public")
        modes = [
            ("My GitHub Repos", "my_repo"),
            ("Public Repo (owner/name)", "public"),
            ("500-PR SQLite Demo", "demo"),
        ]
        for label, val in modes:
            rb = tk.Radiobutton(
                controls,
                text=label,
                variable=self.mode_var,
                value=val,
                command=self._on_mode_change,
                bg=BG_PANEL,
                fg=TEXT_PRIMARY,
                selectcolor=BG_INPUT,
                activebackground=BG_PANEL,
                activeforeground=TEXT_PRIMARY,
                font=FONT_UI,
                highlightthickness=0,
            )
            rb.pack(side="left", padx=(0, 14))

        # Dynamic target input container
        self.input_frame = tk.Frame(controls, bg=BG_PANEL)
        self.input_frame.pack(side="left", fill="x", expand=True, padx=(8, 8))

        self.repo_combo = ttk.Combobox(self.input_frame, state="readonly", font=FONT_MONO, width=34)
        self.refresh_btn = ttk.Button(
            self.input_frame, text="Refresh", style="Secondary.TButton", command=self._load_my_repos
        )

        self.target_entry = tk.Entry(
            self.input_frame,
            bg=BG_INPUT,
            fg=TEXT_PRIMARY,
            insertbackground=TEXT_PRIMARY,
            font=FONT_MONO,
            relief="flat",
            highlightbackground=BORDER,
            highlightthickness=1,
        )
        self.target_entry.insert(0, "topoteretes/cognee")
        self.target_entry.bind("<Return>", lambda _e: self._run_analysis())

        self.export_btn = ttk.Button(
            controls, text="Export", style="Secondary.TButton", command=self._export_schedule
        )
        self.export_btn.pack(side="right", padx=(6, 0))

        self.analyze_btn = ttk.Button(
            controls, text="Analyze", style="Accent.TButton", command=self._run_analysis
        )
        self.analyze_btn.pack(side="right")

        # 2. Error Banner (hidden by default)
        self.error_banner = tk.Label(
            self,
            text="",
            bg="#3D1418",
            fg="#FFA198",
            font=FONT_UI,
            anchor="w",
            justify="left",
            padx=14,
            pady=8,
            wraplength=1160,
        )

        # 3. KPI Strip
        kpi_row = tk.Frame(self, bg=BG_CANVAS)
        kpi_row.pack(fill="x", padx=14, pady=(0, 8))

        self.kpi_scheduled = self._create_kpi_card(kpi_row, "PRs Scheduled", "—", ACCENT_GREEN)
        self.kpi_blocked = self._create_kpi_card(kpi_row, "Blocked by Drafts", "—", ACCENT_RED)
        self.kpi_conflicts = self._create_kpi_card(kpi_row, "Conflict Pairs", "—", ACCENT_AMBER)
        self.kpi_runtime = self._create_kpi_card(kpi_row, "Algorithm Runtime", "—", ACCENT_BLUE)

        # 4. Main Tabbed Workspace
        self.notebook = ttk.Notebook(self)
        self.notebook.pack(fill="both", expand=True, padx=14, pady=(0, 10))

        self._build_schedule_tab()
        self._build_conflicts_tab()
        self._build_blocked_tab()

        # 5. Merge Execution Bar (visible in My GitHub Repos mode)
        self.merge_bar = tk.Frame(self, bg=BG_PANEL, highlightbackground=BORDER, highlightthickness=1)
        tk.Label(
            self.merge_bar, text="Merge Method:", font=FONT_BOLD, bg=BG_PANEL, fg=TEXT_PRIMARY
        ).pack(side="left", padx=(14, 8), pady=8)

        self.merge_method_var = tk.StringVar(value="merge")
        for m in ("merge", "squash", "rebase"):
            tk.Radiobutton(
                self.merge_bar,
                text=m,
                variable=self.merge_method_var,
                value=m,
                bg=BG_PANEL,
                fg=TEXT_PRIMARY,
                selectcolor=BG_INPUT,
                activebackground=BG_PANEL,
                font=FONT_UI,
            ).pack(side="left", padx=6)

        self.merge_btn = ttk.Button(
            self.merge_bar,
            text="Merge All Scheduled PRs in Order",
            style="Danger.TButton",
            command=self._execute_sequential_merge,
        )
        self.merge_btn.pack(side="right", padx=14, pady=8)

    def _create_kpi_card(self, parent, title, initial, color):
        card = tk.Frame(parent, bg=BG_PANEL, highlightbackground=BORDER, highlightthickness=1)
        card.pack(side="left", fill="x", expand=True, padx=4)
        tk.Label(card, text=title, font=("Segoe UI", 9), bg=BG_PANEL, fg=TEXT_MUTED).pack(
            anchor="w", padx=12, pady=(8, 0)
        )
        val_lbl = tk.Label(card, text=initial, font=FONT_KPI, bg=BG_PANEL, fg=color)
        val_lbl.pack(anchor="w", padx=12, pady=(0, 8))
        return val_lbl

    def _build_schedule_tab(self):
        tab = tk.Frame(self.notebook, bg=BG_CANVAS)
        self.notebook.add(tab, text="Merge Schedule")

        paned = tk.PanedWindow(tab, orient="horizontal", bg=BG_CANVAS, sashwidth=6, bd=0)
        paned.pack(fill="both", expand=True, pady=(6, 0))

        # Left: Search + Treeview
        left = tk.Frame(paned, bg=BG_PANEL, highlightbackground=BORDER, highlightthickness=1)
        paned.add(left, minsize=620)

        search_row = tk.Frame(left, bg=BG_PANEL)
        search_row.pack(fill="x", padx=10, pady=8)
        tk.Label(search_row, text="Filter:", bg=BG_PANEL, fg=TEXT_MUTED, font=FONT_UI).pack(
            side="left", padx=(0, 6)
        )
        self.schedule_filter_var = tk.StringVar()
        self.schedule_filter_var.trace_add("write", lambda *_: self._refresh_schedule_table())
        tk.Entry(
            search_row,
            textvariable=self.schedule_filter_var,
            bg=BG_INPUT,
            fg=TEXT_PRIMARY,
            insertbackground=TEXT_PRIMARY,
            font=FONT_UI,
            relief="flat",
            highlightbackground=BORDER,
            highlightthickness=1,
        ).pack(side="left", fill="x", expand=True, ipady=4)

        cols = ("order", "id", "title", "files", "deps", "conflicts")
        self.schedule_tree = ttk.Treeview(left, columns=cols, show="headings", selectmode="browse")
        self.schedule_tree.heading("order", text="#")
        self.schedule_tree.heading("id", text="PR ID")
        self.schedule_tree.heading("title", text="Title")
        self.schedule_tree.heading("files", text="Files")
        self.schedule_tree.heading("deps", text="Deps")
        self.schedule_tree.heading("conflicts", text="Conflicts")

        self.schedule_tree.column("order", width=50, anchor="center", stretch=False)
        self.schedule_tree.column("id", width=80, anchor="center", stretch=False)
        self.schedule_tree.column("title", width=360, anchor="w")
        self.schedule_tree.column("files", width=60, anchor="center", stretch=False)
        self.schedule_tree.column("deps", width=60, anchor="center", stretch=False)
        self.schedule_tree.column("conflicts", width=80, anchor="center", stretch=False)

        sb = ttk.Scrollbar(left, orient="vertical", command=self.schedule_tree.yview)
        self.schedule_tree.configure(yscrollcommand=sb.set)
        self.schedule_tree.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        self.schedule_tree.bind("<<TreeviewSelect>>", self._on_pr_select)

        # Right: PR Inspector
        right = tk.Frame(paned, bg=BG_PANEL, highlightbackground=BORDER, highlightthickness=1)
        paned.add(right, minsize=320)

        tk.Label(right, text="PR Details", font=FONT_BOLD, bg=BG_PANEL, fg=TEXT_PRIMARY).pack(
            anchor="w", padx=12, pady=(10, 4)
        )
        self.detail_text = tk.Text(
            right,
            bg=BG_PANEL,
            fg=TEXT_PRIMARY,
            font=FONT_MONO,
            relief="flat",
            wrap="word",
            padx=12,
            pady=6,
            state="disabled",
        )
        self.detail_text.pack(fill="both", expand=True)

    def _build_conflicts_tab(self):
        tab = tk.Frame(self.notebook, bg=BG_CANVAS)
        self.notebook.add(tab, text="Conflicts")

        wrap = tk.Frame(tab, bg=BG_PANEL, highlightbackground=BORDER, highlightthickness=1)
        wrap.pack(fill="both", expand=True, pady=(6, 0))

        search_row = tk.Frame(wrap, bg=BG_PANEL)
        search_row.pack(fill="x", padx=10, pady=8)
        tk.Label(search_row, text="Filter PR or File:", bg=BG_PANEL, fg=TEXT_MUTED, font=FONT_UI).pack(
            side="left", padx=(0, 6)
        )
        self.conflict_filter_var = tk.StringVar()
        self.conflict_filter_var.trace_add("write", lambda *_: self._refresh_conflicts_table())
        tk.Entry(
            search_row,
            textvariable=self.conflict_filter_var,
            bg=BG_INPUT,
            fg=TEXT_PRIMARY,
            insertbackground=TEXT_PRIMARY,
            font=FONT_UI,
            relief="flat",
            highlightbackground=BORDER,
            highlightthickness=1,
        ).pack(side="left", fill="x", expand=True, ipady=4)

        cols = ("pr_a", "pr_b", "shared_files")
        self.conflict_tree = ttk.Treeview(wrap, columns=cols, show="headings")
        self.conflict_tree.heading("pr_a", text="PR A")
        self.conflict_tree.heading("pr_b", text="PR B")
        self.conflict_tree.heading("shared_files", text="Overlapping Files")
        self.conflict_tree.column("pr_a", width=260, anchor="w")
        self.conflict_tree.column("pr_b", width=260, anchor="w")
        self.conflict_tree.column("shared_files", width=500, anchor="w")

        sb = ttk.Scrollbar(wrap, orient="vertical", command=self.conflict_tree.yview)
        self.conflict_tree.configure(yscrollcommand=sb.set)
        self.conflict_tree.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")

    def _build_blocked_tab(self):
        tab = tk.Frame(self.notebook, bg=BG_CANVAS)
        self.notebook.add(tab, text="Blocked PRs")

        wrap = tk.Frame(tab, bg=BG_PANEL, highlightbackground=BORDER, highlightthickness=1)
        wrap.pack(fill="both", expand=True, pady=(6, 0))

        cols = ("id", "reason")
        self.blocked_tree = ttk.Treeview(wrap, columns=cols, show="headings")
        self.blocked_tree.heading("id", text="Excluded Ready PR")
        self.blocked_tree.heading("reason", text="Blocking Prerequisite Chain")
        self.blocked_tree.column("id", width=150, anchor="center", stretch=False)
        self.blocked_tree.column("reason", width=800, anchor="w")

        sb = ttk.Scrollbar(wrap, orient="vertical", command=self.blocked_tree.yview)
        self.blocked_tree.configure(yscrollcommand=sb.set)
        self.blocked_tree.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")

    # =========================================================
    # MODE & SUBPROCESS LOGIC
    # =========================================================

    def _on_mode_change(self):
        for w in self.input_frame.winfo_children():
            w.pack_forget()

        mode = self.mode_var.get()
        if mode == "my_repo":
            self.repo_combo.pack(side="left", fill="x", expand=True, padx=(0, 6))
            self.refresh_btn.pack(side="left")
            self.merge_bar.pack(fill="x", padx=14, pady=(0, 12))
            if not self.repo_combo["values"]:
                self._load_my_repos()
        else:
            self.merge_bar.pack_forget()
            self.target_entry.pack(side="left", fill="x", expand=True, ipady=5)
            self.target_entry.delete(0, tk.END)
            if mode == "public":
                self.target_entry.insert(0, "topoteretes/cognee")
            else:
                self.target_entry.insert(0, "data/mergepilot_demo.db")

    def _set_busy(self, busy, status_text):
        self.is_busy = busy
        state = "disabled" if busy else "normal"
        self.analyze_btn.configure(state=state)
        self.status_label.configure(
            text=status_text, fg=ACCENT_AMBER if busy else ACCENT_GREEN
        )

    def _show_error(self, msg):
        if msg:
            self.error_banner.configure(text=f"Error: {msg}")
            self.error_banner.pack(fill="x", padx=14, pady=(0, 8), before=self.notebook.master.winfo_children()[2])
        else:
            self.error_banner.pack_forget()

    def _run_cli_json(self, args):
        if not os.path.exists(self.exe_path):
            return {"ok": False, "error": "mergepilot.exe not found. Compile src/main.cpp first."}
        kwargs = {
            "cwd": self.root_dir,
            "capture_output": True,
            "encoding": "utf-8",
            "errors": "replace",
        }
        if sys.platform == "win32":
            kwargs["creationflags"] = subprocess.CREATE_NO_WINDOW

        proc = subprocess.run([self.exe_path, "--json", *args], **kwargs)
        raw = (proc.stdout or "").strip() or (proc.stderr or "").strip()
        try:
            return json.loads(raw)
        except json.JSONDecodeError:
            return {"ok": False, "error": raw or f"CLI exited with code {proc.returncode}"}

    def _load_my_repos(self):
        if self.is_busy:
            return
        self._set_busy(True, "Loading GitHub repos...")

        def worker():
            res = self._run_cli_json(["--list-repos"])
            self.after(0, lambda: self._on_repos_loaded(res))

        threading.Thread(target=worker, daemon=True).start()

    def _on_repos_loaded(self, res):
        self._set_busy(False, "Ready")
        if not res.get("ok"):
            self._show_error(res.get("error", "Failed to list repositories."))
            return
        self._show_error("")
        repos = res.get("repos", [])
        self.repo_combo["values"] = repos
        if repos:
            self.repo_combo.current(0)

    def _run_analysis(self):
        if self.is_busy:
            return
        mode = self.mode_var.get()
        if mode == "my_repo":
            target = self.repo_combo.get().strip()
            args = ["--repo", target]
        elif mode == "public":
            target = self.target_entry.get().strip()
            args = ["--repo", target]
        else:
            target = self.target_entry.get().strip() or "data/mergepilot_demo.db"
            args = ["--demo", target]

        if not target:
            self._show_error("Please select or enter a target repository / database path.")
            return

        self._show_error("")
        self._set_busy(True, f"Analyzing {target}...")

        def worker():
            res = self._run_cli_json(args)
            self.after(0, lambda: self._on_analysis_done(res))

        threading.Thread(target=worker, daemon=True).start()

    def _on_analysis_done(self, res):
        self._set_busy(False, "Ready")
        if not res.get("ok"):
            self._show_error(res.get("error", "Analysis failed."))
            return

        self.current_data = res
        self.pr_lookup = {pr["id"]: pr for pr in res.get("schedule", [])}
        self.conflict_lookup = {}
        for c in res.get("conflicts", []):
            self.conflict_lookup.setdefault(c["a"], []).append(c["b"])
            self.conflict_lookup.setdefault(c["b"], []).append(c["a"])

        self.kpi_scheduled.configure(text=f"{res.get('totalScheduled', 0):,}")
        self.kpi_blocked.configure(text=f"{res.get('totalBlocked', 0):,}")
        self.kpi_conflicts.configure(text=f"{res.get('totalConflicts', 0):,}")
        self.kpi_runtime.configure(text=f"{res.get('runtimeMs', 0)} ms")

        self._refresh_schedule_table()
        self._refresh_conflicts_table()
        self._refresh_blocked_table()

    # =========================================================
    # VIEW RENDERERS
    # =========================================================

    def _refresh_schedule_table(self):
        self.schedule_tree.delete(*self.schedule_tree.get_children())
        if not self.current_data:
            return
        q = self.schedule_filter_var.get().strip().lower()
        for pr in self.current_data.get("schedule", []):
            if q and q not in pr["id"].lower() and q not in pr["title"].lower():
                continue
            c_count = len(self.conflict_lookup.get(pr["id"], []))
            self.schedule_tree.insert(
                "",
                "end",
                iid=pr["id"],
                values=(
                    pr["order"],
                    pr["id"],
                    pr["title"],
                    len(pr.get("files", [])),
                    len(pr.get("dependencies", [])),
                    c_count if c_count else "0",
                ),
            )

    def _on_pr_select(self, _event):
        sel = self.schedule_tree.selection()
        if not sel:
            return
        pr = self.pr_lookup.get(sel[0])
        if not pr:
            return

        conflicts = self.conflict_lookup.get(pr["id"], [])
        lines = [
            f"PR ID   : {pr['id']} (Merge #{pr['order']})",
            f"Title   : {pr['title']}",
            "",
            f"Dependencies ({len(pr['dependencies'])}):",
        ]
        lines.extend([f"  - {d}" for d in pr["dependencies"]] or ["  (none)"])
        lines.append("")
        lines.append(f"Modified Files ({len(pr['files'])}):")
        lines.extend([f"  - {f}" for f in pr["files"]] or ["  (none)"])
        lines.append("")
        lines.append(f"Potential Conflicts ({len(conflicts)}):")
        lines.extend([f"  [!] {c}" for c in conflicts[:25]] or ["  (none)"])

        self.detail_text.configure(state="normal")
        self.detail_text.delete("1.0", tk.END)
        self.detail_text.insert("1.0", "\n".join(lines))
        self.detail_text.configure(state="disabled")

    def _refresh_conflicts_table(self):
        self.conflict_tree.delete(*self.conflict_tree.get_children())
        if not self.current_data:
            return
        q = self.conflict_filter_var.get().strip().lower()
        for c in self.current_data.get("conflicts", []):
            pr_a = self.pr_lookup.get(c["a"], {})
            pr_b = self.pr_lookup.get(c["b"], {})
            files_a = set(pr_a.get("files", []))
            files_b = set(pr_b.get("files", []))
            shared = sorted(files_a & files_b)
            shared_str = ", ".join(shared) if shared else "(overlapping file)"

            label_a = f"{c['a']} {pr_a.get('title', '')[:32]}"
            label_b = f"{c['b']} {pr_b.get('title', '')[:32]}"

            if q and q not in label_a.lower() and q not in label_b.lower() and q not in shared_str.lower():
                continue
            self.conflict_tree.insert("", "end", values=(label_a, label_b, shared_str))

    def _refresh_blocked_table(self):
        self.blocked_tree.delete(*self.blocked_tree.get_children())
        if not self.current_data:
            return
        for b in self.current_data.get("blocked", []):
            self.blocked_tree.insert("", "end", values=(b["id"], b["reason"]))

    # =========================================================
    # SEQUENTIAL MERGE EXECUTION (MODE 1)
    # =========================================================

    def _execute_sequential_merge(self):
        if self.is_busy or not self.current_data:
            return
        schedule = self.current_data.get("schedule", [])
        repo = self.current_data.get("target", "")
        if not schedule or self.current_data.get("mode") != "github":
            messagebox.showinfo("MergePilot", "Analyze one of your GitHub repos first.")
            return

        method = self.merge_method_var.get()
        if not messagebox.askyesno(
            "Confirm Sequential Merge",
            f"Merge {len(schedule)} PRs into '{repo}' using '--{method}' in scheduled order?",
        ):
            return

        self._set_busy(True, f"Merging {len(schedule)} PRs...")

        def worker():
            for idx, pr in enumerate(schedule, start=1):
                pr_num = pr["id"].lstrip("#")
                self.after(0, lambda i=idx, pid=pr["id"]: self._set_busy(True, f"Merging {i}/{len(schedule)} ({pid})..."))
                merge_kwargs = {
                    "capture_output": True,
                    "encoding": "utf-8",
                    "errors": "replace",
                }
                if sys.platform == "win32":
                    merge_kwargs["creationflags"] = subprocess.CREATE_NO_WINDOW

                proc = subprocess.run(
                    ["gh", "pr", "merge", pr_num, "--repo", repo, f"--{method}"],
                    **merge_kwargs,
                )
                if proc.returncode != 0:
                    err = (proc.stderr or "").strip() or (proc.stdout or "").strip()
                    self.after(0, lambda pid=pr["id"], e=err: self._on_merge_failed(pid, e))
                    return
            self.after(0, lambda: self._on_merge_success(len(schedule)))

        threading.Thread(target=worker, daemon=True).start()

    def _on_merge_failed(self, pr_id, err):
        self._set_busy(False, "Merge halted")
        self._show_error(f"Failed to merge {pr_id}: {err}")
        messagebox.showerror("Merge Stopped", f"Stopped at {pr_id}:\n\n{err}")

    def _on_merge_success(self, count):
        self._set_busy(False, "All PRs merged")
        messagebox.showinfo("Success", f"All {count} scheduled PRs merged in order!")
        self._run_analysis()

    def _export_schedule(self):
        if not self.current_data or not self.current_data.get("schedule"):
            messagebox.showinfo("Export", "Run an analysis first before exporting.")
            return

        path = filedialog.asksaveasfilename(
            title="Export Merge Schedule",
            defaultextension=".csv",
            filetypes=[("CSV files", "*.csv"), ("JSON files", "*.json")],
            initialfile="merge_schedule.csv",
        )
        if not path:
            return

        if path.lower().endswith(".json"):
            with open(path, "w", encoding="utf-8") as f:
                json.dump(self.current_data, f, indent=2)
        else:
            with open(path, "w", newline="", encoding="utf-8") as f:
                writer = csv.writer(f)
                writer.writerow(["Order", "PR ID", "Title", "Files Count", "Dependencies", "Conflicts Count", "Files"])
                for pr in self.current_data.get("schedule", []):
                    c_count = len(self.conflict_lookup.get(pr["id"], []))
                    writer.writerow([
                        pr["order"],
                        pr["id"],
                        pr["title"],
                        len(pr.get("files", [])),
                        "; ".join(pr.get("dependencies", [])),
                        c_count,
                        "; ".join(pr.get("files", [])),
                    ])

        messagebox.showinfo("Export Complete", f"Saved merge schedule to:\n{path}")


if __name__ == "__main__":
    app = MergePilotApp()
    app.mainloop()
