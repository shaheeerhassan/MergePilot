import { useEffect, useMemo, useState } from "react";
import type { ReactNode } from "react";
import { invoke } from "@tauri-apps/api/core";
import { listen } from "@tauri-apps/api/event";
import {
  AlertCircle, ArrowDownUp, ArrowRight, Check, ChevronDown, CircleHelp, Clock3,
  Code2, Download, ExternalLink, GitBranch, GitFork, Github, Layers3, LoaderCircle,
  Moon, RefreshCw, Search, ShieldAlert, Sparkles, TriangleAlert, X,
} from "lucide-react";

type PR = { order: number; id: string; title: string; files: string[]; dependencies: string[] };
type Conflict = { a: string; b: string };
type Blocked = { id: string; reason: string };
type Analysis = {
  ok: boolean; mode: string; target: string; runtimeMs: number; totalScheduled: number;
  totalBlocked: number; totalConflicts: number; schedule: PR[]; blocked: Blocked[]; conflicts: Conflict[];
};
type MergeProgress = { index: number; total: number; pr_id: string; ok: boolean; message: string };
type View = "overview" | "schedule" | "conflicts" | "blocked";

const fmt = (n: number) => new Intl.NumberFormat().format(n);
const intersect = (a: string[] = [], b: string[] = []) => [...new Set(a.filter((file) => b.includes(file)))].sort();

export default function App() {
  const [view, setView] = useState<View>("overview");
  const [mode, setMode] = useState<"demo" | "my_repo" | "public">("demo");
  const [target, setTarget] = useState("data/mergepilot_demo.db");
  const [repos, setRepos] = useState<string[]>([]);
  const [data, setData] = useState<Analysis | null>(null);
  const [engineReady, setEngineReady] = useState(false);
  const [selected, setSelected] = useState<string | null>(null);
  const [filter, setFilter] = useState("");
  const [loading, setLoading] = useState(false);
  const [loadingRepos, setLoadingRepos] = useState(false);
  const [merging, setMerging] = useState(false);
  const [mergeOpen, setMergeOpen] = useState(false);
  const [mergeMethod, setMergeMethod] = useState("squash");
  const [mergeProgress, setMergeProgress] = useState<MergeProgress | null>(null);
  const [error, setError] = useState("");
  const [notice, setNotice] = useState("");

  const prById = useMemo(() => new Map((data?.schedule ?? []).map((pr) => [pr.id, pr])), [data]);
  const conflictLookup = useMemo(() => {
    const lookup = new Map<string, string[]>();
    for (const c of data?.conflicts ?? []) {
      lookup.set(c.a, [...(lookup.get(c.a) ?? []), c.b]);
      lookup.set(c.b, [...(lookup.get(c.b) ?? []), c.a]);
    }
    return lookup;
  }, [data]);
  const activePR = selected ? prById.get(selected) : undefined;

  useEffect(() => {
    let unlisten: (() => void) | undefined;
    listen<MergeProgress>("merge-progress", ({ payload }) => setMergeProgress(payload)).then((fn) => { unlisten = fn; });
    return () => unlisten?.();
  }, []);

  useEffect(() => {
    invoke<{ ready: boolean }>("engine_status").then((status) => setEngineReady(status.ready)).catch(() => setEngineReady(false));
  }, []);

  useEffect(() => {
    if (!notice) return;
    const timer = window.setTimeout(() => setNotice(""), 4200);
    return () => window.clearTimeout(timer);
  }, [notice]);

  async function analyze(nextTarget = target, nextMode = mode) {
    setLoading(true); setError(""); setNotice("");
    try {
      const result = await invoke<Analysis>("analyze", { mode: nextMode === "demo" ? "demo" : "github", target: nextTarget });
      setData(result); setTarget(nextTarget); setSelected(result.schedule[0]?.id ?? null); setFilter("");
      setNotice(`Analysis complete · ${fmt(result.totalScheduled)} PRs scheduled`);
    } catch (e) { setError(String(e)); }
    finally { setLoading(false); }
  }

  async function refreshRepos() {
    setLoadingRepos(true); setError("");
    try {
      const found = await invoke<string[]>("list_repositories"); setRepos(found);
      if (found.length && (!target || !found.includes(target))) setTarget(found[0]);
    } catch (e) { setError(String(e)); }
    finally { setLoadingRepos(false); }
  }

  function switchMode(next: "demo" | "my_repo" | "public") {
    setMode(next); setError(""); setData(null); setSelected(null);
    if (next === "demo") setTarget("data/mergepilot_demo.db");
    else if (next === "my_repo") { setTarget(repos[0] ?? ""); if (!repos.length) void refreshRepos(); }
    else setTarget("topoteretes/cognee");
  }

  async function executeMerge() {
    if (!data) return;
    setMerging(true); setMergeProgress(null); setError(""); setMergeOpen(false);
    try {
      await invoke("merge_scheduled", { repo: data.target, prIds: data.schedule.map((pr) => pr.id), method: mergeMethod });
      setNotice(`Successfully merged ${data.schedule.length} pull requests`);
      await analyze(data.target, "my_repo");
    } catch (e) { setError(String(e)); }
    finally { setMerging(false); }
  }

  function exportData(format: "json" | "csv") {
    if (!data) return;
    let content: string; let type: string; let filename: string;
    if (format === "json") {
      content = JSON.stringify(data, null, 2); type = "application/json"; filename = "mergepilot-analysis.json";
    } else {
      const rows = [["Order", "PR ID", "Title", "Files Count", "Dependencies", "Conflicts Count", "Files"], ...data.schedule.map((pr) => [String(pr.order), pr.id, pr.title, String(pr.files.length), pr.dependencies.join("; "), String(conflictLookup.get(pr.id)?.length ?? 0), pr.files.join("; ")])];
      content = rows.map((row) => row.map((cell) => `"${cell.replace(/"/g, '""')}"`).join(",")).join("\r\n");
      type = "text/csv"; filename = "mergepilot-schedule.csv";
    }
    const link = document.createElement("a"); link.href = URL.createObjectURL(new Blob([content], { type })); link.download = filename; link.click(); window.setTimeout(() => URL.revokeObjectURL(link.href), 1000);
    setNotice(`Exported ${filename}`);
  }

  const filteredSchedule = (data?.schedule ?? []).filter((pr) => !filter || `${pr.id} ${pr.title}`.toLowerCase().includes(filter.toLowerCase()));
  const filteredConflicts = (data?.conflicts ?? []).filter((c) => {
    if (!filter) return true;
    const a = prById.get(c.a); const b = prById.get(c.b); const files = intersect(a?.files, b?.files).join(" ");
    return `${c.a} ${a?.title} ${c.b} ${b?.title} ${files}`.toLowerCase().includes(filter.toLowerCase());
  });
  const filteredBlocked = (data?.blocked ?? []).filter((b) => `${b.id} ${b.reason}`.toLowerCase().includes(filter.toLowerCase()));

  return <div className="app-shell">
    <aside className="sidebar">
      <div className="brand"><div className="brand-mark"><GitFork size={19} /></div><div><div className="brand-name">mergepilot<span className="brand-dot">.</span></div><div className="brand-caption">MERGE INTELLIGENCE</div></div></div>
      <div className="workspace-label">WORKSPACE</div>
      <div className="repo-switcher"><div className="repo-icon"><Code2 size={15} /></div><div className="repo-switch-text"><span className="repo-switch-name">{data?.target || (mode === "demo" ? "Offline Demo" : "Choose repository")}</span><span className="repo-switch-sub">{mode === "demo" ? "LOCAL DATABASE" : "GITHUB REPOSITORY"}</span></div><ChevronDown size={15} className="muted-icon" /></div>
      <div className="nav-label">ANALYZE</div>
      <nav className="nav-list">
        <NavButton active={view === "overview"} icon={<Layers3 size={17} />} label="Overview" onClick={() => setView("overview")} />
        <NavButton active={view === "schedule"} icon={<ArrowDownUp size={17} />} label="Merge schedule" count={data ? fmt(data.totalScheduled) : undefined} onClick={() => setView("schedule")} />
        <NavButton active={view === "conflicts"} icon={<TriangleAlert size={17} />} label="Conflicts" count={data ? fmt(data.totalConflicts) : undefined} onClick={() => setView("conflicts")} />
        <NavButton active={view === "blocked"} icon={<ShieldAlert size={17} />} label="Blocked PRs" count={data ? fmt(data.totalBlocked) : undefined} onClick={() => setView("blocked")} />
      </nav>
      <div className="sidebar-bottom"><div className="engine-status"><span className={engineReady?"status-dot":"status-dot offline"}/><span>{engineReady?"C++ ENGINE READY":"ENGINE NEEDS BUILD"}</span><span className="status-version">v1.0</span></div><div className="sidebar-foot"><span><Moon size={14} /> Dark workspace</span><CircleHelp size={15} /></div></div>
    </aside>

    <main className="main-area">
      <header className="topbar"><div className="breadcrumb"><span>Workspace</span><span className="crumb-sep">/</span><b>{view === "overview" ? "Overview" : view === "schedule" ? "Merge schedule" : view === "conflicts" ? "Conflicts" : "Blocked PRs"}</b></div><div className="topbar-right"><span className="engine-pill"><span className={engineReady?"status-dot":"status-dot offline"}/>{engineReady?"C++ engine ready":"Engine needs build"}</span><div className="avatar">MP</div></div></header>
      <section className="content">
        <div className="page-heading"><div><div className="eyebrow"><Sparkles size={13}/> MERGE INTELLIGENCE</div><h1>{view === "overview" ? "Your merge workspace" : view === "schedule" ? "Merge schedule" : view === "conflicts" ? "Conflict explorer" : "Blocked pull requests"}</h1><p>{view === "overview" ? "Understand the work, dependencies, and risks before you merge." : view === "schedule" ? "A dependency-safe order, prioritized by smaller changes first." : view === "conflicts" ? "Pull requests with overlapping files may need coordination." : "Ready PRs held back by draft or changes-requested prerequisites."}</p></div><div className="heading-meta"><span className="live-indicator"/><span>{data ? `Last analyzed ${new Date().toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" })}` : "Waiting for analysis"}</span></div></div>

        <div className="control-panel"><div className="mode-tabs"><button className={mode === "demo" ? "mode-tab selected" : "mode-tab"} onClick={() => switchMode("demo")}><Layers3 size={15}/> Demo</button><button className={mode === "my_repo" ? "mode-tab selected" : "mode-tab"} onClick={() => switchMode("my_repo")}><Github size={15}/> My repos</button><button className={mode === "public" ? "mode-tab selected" : "mode-tab"} onClick={() => switchMode("public")}><GitBranch size={15}/> Public</button></div><div className="control-divider"/>
          {mode === "demo" ? <label className="target-control"><span className="control-label">DATABASE</span><input value={target} onChange={(e) => setTarget(e.target.value)} onKeyDown={(e) => e.key === "Enter" && analyze()} placeholder="data/mergepilot_demo.db" /></label> : mode === "my_repo" ? <label className="target-control"><span className="control-label">REPOSITORY</span><select value={target} onChange={(e) => setTarget(e.target.value)}><option value="">Select a repository…</option>{repos.map((repo) => <option key={repo}>{repo}</option>)}</select></label> : <label className="target-control"><span className="control-label">OWNER / REPO</span><input value={target} onChange={(e) => setTarget(e.target.value)} onKeyDown={(e) => e.key === "Enter" && analyze()} placeholder="owner/repository" /></label>}
          {mode === "my_repo" && <button className="icon-button" title="Refresh repositories" onClick={refreshRepos} disabled={loadingRepos}>{loadingRepos ? <LoaderCircle className="spin" size={16}/> : <RefreshCw size={16}/>}</button>}
          <button className="primary-button" onClick={() => analyze()} disabled={loading || merging || !target.trim()}>{loading ? <LoaderCircle size={16} className="spin"/> : <Sparkles size={15}/>}<span>{loading ? "Analyzing" : "Analyze"}</span><ArrowRight size={15}/></button>
        </div>

        {error && <div className="alert error-alert"><AlertCircle size={17}/><div><b>Something went wrong</b><span>{error}</span></div><button onClick={() => setError("")}><X size={16}/></button></div>}
        {notice && <div className="toast"><Check size={15}/>{notice}</div>}

        {!data ? <div className="empty-state"><div className="empty-art"><div className="empty-ring ring-one"/><div className="empty-ring ring-two"/><div className="empty-center"><GitBranch size={31}/></div><div className="float-chip chip-one"><Check size={13}/></div><div className="float-chip chip-two"><TriangleAlert size={13}/></div></div><h2>Bring order to your pull requests</h2><p>Choose a demo database or connect a GitHub repository to generate a merge plan, map dependencies, and surface file conflicts.</p><div className="empty-actions"><button className="primary-button" onClick={() => analyze("data/mergepilot_demo.db", "demo")} disabled={loading}><Sparkles size={15}/>Run the 500-PR demo<ArrowRight size={15}/></button><span>or select a repository above</span></div><div className="empty-features"><span><GitBranch size={14}/> Dependency aware</span><span><TriangleAlert size={14}/> Conflict detection</span><span><Clock3 size={14}/> Deterministic ordering</span></div></div> : <>
          <div className="metric-grid"><Metric label="SCHEDULED" value={fmt(data.totalScheduled)} detail="PRs in safe merge order" icon={<GitBranch size={17}/>} tone="green"/><Metric label="BLOCKED" value={fmt(data.totalBlocked)} detail="Waiting on prerequisites" icon={<ShieldAlert size={17}/>} tone="red"/><Metric label="CONFLICT PAIRS" value={fmt(data.totalConflicts)} detail="Share at least one file" icon={<TriangleAlert size={17}/>} tone="amber"/><Metric label="ENGINE RUNTIME" value={`${fmt(data.runtimeMs)} ms`} detail="Graph build + scheduling" icon={<Clock3 size={17}/>} tone="blue"/></div>
          {view === "overview" && <>
            <div className="overview-grid"><div className="panel schedule-preview"><div className="panel-header"><div><h2>Suggested merge order</h2><p>Dependency-safe · Smaller changes first</p></div><button className="text-link" onClick={() => setView("schedule")}>Full schedule <ArrowRight size={14}/></button></div><ScheduleTable rows={data.schedule.slice(0, 8)} conflictLookup={conflictLookup} onSelect={(id) => { setSelected(id); setView("schedule"); }} selected={selected}/>{data.schedule.length > 8 && <button className="view-all" onClick={() => setView("schedule")}>View all {fmt(data.schedule.length)} pull requests <ArrowRight size={14}/></button>}</div>
              <div className="overview-side"><div className="panel source-card"><div className="source-head"><div className="source-icon"><Github size={16}/></div><div><div className="source-label">ANALYSIS SOURCE</div><b>{data.target}</b></div></div><div className="source-stats"><div><span>Ready PRs</span><b>{fmt(data.totalScheduled)}</b></div><div><span>Schedule</span><b className="success-text"><Check size={13}/> Valid</b></div></div><div className="source-foot"><span><span className="status-dot"/> Analysis complete</span><span>{data.runtimeMs} ms</span></div></div>
              <div className="panel risk-card"><div className="panel-header compact"><div><h2>Risk snapshot</h2><p>Potential coordination points</p></div><div className="risk-icon"><TriangleAlert size={17}/></div></div>{data.totalConflicts ? <><div className="risk-number">{fmt(data.totalConflicts)} <span>overlapping pairs</span></div><div className="risk-track"><span style={{ width: `${Math.min(100, data.totalConflicts / Math.max(1, data.totalScheduled) * 10)}%` }}/></div><button className="text-link" onClick={() => setView("conflicts")}>Explore conflicts <ArrowRight size={14}/></button></> : <div className="no-risk"><Check size={15}/> No overlapping files detected</div>}</div></div></div>
          </>}
          {view === "schedule" && <div className="panel full-panel"><div className="panel-header"><div><h2>Scheduled pull requests <span className="soft-count">{fmt(data.totalScheduled)}</span></h2><p>Each prerequisite appears before the PR that depends on it.</p></div><div className="panel-actions"><SearchInput value={filter} onChange={setFilter} placeholder="Search PRs…"/><button className="secondary-button" onClick={() => exportData("csv")}><Download size={15}/> Export CSV</button><button className="secondary-button" onClick={() => exportData("json")}><Download size={15}/> JSON</button>{mode === "my_repo"&&<button className="primary-button" onClick={()=>setMergeOpen(true)} disabled={merging}><GitBranch size={14}/> Merge</button>}</div></div><div className="schedule-layout"><div className="table-wrap"><ScheduleTable rows={filteredSchedule} conflictLookup={conflictLookup} onSelect={setSelected} selected={selected}/>{filteredSchedule.length === 0 && <div className="table-empty">No pull requests match “{filter}”.</div>}</div><PRInspector pr={activePR} conflicts={conflictLookup.get(activePR?.id ?? "") ?? []} prById={prById} onSelect={setSelected}/></div></div>}
          {view === "conflicts" && <div className="panel full-panel"><div className="panel-header"><div><h2>Potential file conflicts <span className="soft-count">{fmt(data.totalConflicts)}</span></h2><p>Pairs of PRs touching one or more of the same files.</p></div><div className="panel-actions"><SearchInput value={filter} onChange={setFilter} placeholder="Search PR or file…"/></div></div>{data.totalConflicts > data.conflicts.length && <div className="inline-note"><TriangleAlert size={15}/> Showing {fmt(data.conflicts.length)} of {fmt(data.totalConflicts)} conflict pairs. The engine limits conflict details in its JSON response.</div>}<div className="conflict-list">{filteredConflicts.map((c, i) => {const a=prById.get(c.a), b=prById.get(c.b), files=intersect(a?.files,b?.files);return <div className="conflict-row" key={`${c.a}-${c.b}`}><div className="conflict-index">{String(i+1).padStart(2,"0")}</div><div className="conflict-pr"><span className="pr-id">{c.a}</span><span className="pr-title">{a?.title ?? "Pull request"}</span></div><div className="conflict-connector"><span/><GitFork size={14}/><span/></div><div className="conflict-pr"><span className="pr-id">{c.b}</span><span className="pr-title">{b?.title ?? "Pull request"}</span></div><div className="shared-files">{files.length ? files.slice(0,3).map((file)=><span className="file-chip" key={file}><Code2 size={12}/>{file}</span>) : <span className="file-chip muted-chip">Overlapping file</span>}{files.length>3&&<span className="more-chip">+{files.length-3}</span>}</div><button className="row-arrow" onClick={()=>{setSelected(c.a);setView("schedule");}}><ArrowRight size={16}/></button></div>})}{filteredConflicts.length===0&&<div className="empty-inline"><Check size={17}/>{filter?"No conflicts match your search.":"No potential file conflicts were found."}</div>}</div></div>}
          {view === "blocked" && <div className="panel full-panel"><div className="panel-header"><div><h2>Blocked pull requests <span className="soft-count">{fmt(data.totalBlocked)}</span></h2><p>These PRs depend on a draft or changes-requested prerequisite.</p></div><div className="panel-actions"><SearchInput value={filter} onChange={setFilter} placeholder="Search blocked PRs…"/></div></div>{filteredBlocked.length ? <div className="blocked-list">{filteredBlocked.map((b)=><div className="blocked-row" key={b.id}><div className="blocked-badge"><ShieldAlert size={17}/></div><div className="blocked-main"><b>{b.id}</b><span>Excluded from the merge schedule</span></div><div className="blocked-reason"><span>WAITING ON</span><b>{b.reason}</b></div><span className="blocked-pill">Blocked</span></div>)}</div> : <div className="empty-inline"><Check size={17}/>{filter?"No blocked PRs match your search.":"No pull requests are blocked by prerequisites."}</div>}</div>}
          <div className="content-footer"><span><span className="status-dot"/> Schedule generated from {data.target}</span><span>Priority: dependencies first <span className="footer-dot">·</span> fewer files <span className="footer-dot">·</span> older PR</span></div>
          {view !== "schedule" && view !== "conflicts" && <div className="quick-actions"><button onClick={() => exportData("csv")}><Download size={14}/> Export schedule</button><button onClick={() => exportData("json")}><Download size={14}/> Export analysis</button>{mode === "my_repo"&&<button className="merge-action" onClick={()=>setMergeOpen(true)} disabled={merging}><GitBranch size={14}/> Merge scheduled PRs <ExternalLink size={13}/></button>}</div>}
        </>}
      </section>
    </main>

    {mergeOpen && <div className="modal-backdrop" onClick={()=>setMergeOpen(false)}><div className="merge-modal" onClick={(e)=>e.stopPropagation()}><button className="modal-close" onClick={()=>setMergeOpen(false)}><X size={17}/></button><div className="modal-icon"><GitBranch size={20}/></div><div className="eyebrow">SEQUENTIAL MERGE</div><h2>Merge this schedule?</h2><p>This will merge <b>{fmt(data?.schedule.length ?? 0)} pull requests</b> into <b>{data?.target}</b>, one at a time, in the generated order. The process stops if a merge fails.</p><label className="control-label modal-label">MERGE METHOD</label><div className="method-grid">{["merge","squash","rebase"].map((m)=><button className={mergeMethod===m?"method-option active":"method-option"} onClick={()=>setMergeMethod(m)} key={m}>{mergeMethod===m&&<Check size={14}/>}<span>{m}</span></button>)}</div><div className="modal-warning"><TriangleAlert size={16}/> This action changes the GitHub repository and cannot be undone from MergePilot.</div><div className="modal-buttons"><button className="secondary-button" onClick={()=>setMergeOpen(false)}>Cancel</button><button className="primary-button merge-confirm" onClick={executeMerge}><GitBranch size={15}/>Merge {fmt(data?.schedule.length ?? 0)} PRs</button></div></div></div>}
    {merging && <div className="merge-progress"><div className="progress-spinner"><LoaderCircle size={19} className="spin"/></div><div><b>{mergeProgress ? `Merging ${mergeProgress.pr_id}` : "Starting merge sequence…"}</b><span>{mergeProgress ? `Pull request ${mergeProgress.index} of ${mergeProgress.total}` : "Running in scheduled order"}</span></div><div className="progress-count">{mergeProgress ? `${mergeProgress.index}/${mergeProgress.total}` : "—"}</div></div>}
  </div>;
}

function NavButton({active,icon,label,count,onClick}:{active:boolean;icon:ReactNode;label:string;count?:string;onClick:()=>void}) {return <button className={active?"nav-button active":"nav-button"} onClick={onClick}><span className="nav-icon">{icon}</span><span>{label}</span>{count&&<span className="nav-count">{count}</span>}</button>}
function Metric({label,value,detail,icon,tone}:{label:string;value:string;detail:string;icon:ReactNode;tone:string}) {return <div className="metric-card"><div className="metric-top"><span>{label}</span><span className={`metric-icon ${tone}`}>{icon}</span></div><div className="metric-value">{value}</div><div className="metric-detail">{detail}</div></div>}
function SearchInput({value,onChange,placeholder}:{value:string;onChange:(s:string)=>void;placeholder:string}) {return <label className="search-box"><Search size={15}/><input value={value} onChange={(e)=>onChange(e.target.value)} placeholder={placeholder}/>{value&&<button onClick={()=>onChange("")}><X size={13}/></button>}</label>}
function ScheduleTable({rows,conflictLookup,onSelect,selected}:{rows:PR[];conflictLookup:Map<string,string[]>;onSelect:(id:string)=>void;selected:string|null}) {return <div className="schedule-table"><div className="table-head"><span>ORDER</span><span>PULL REQUEST</span><span>FILES</span><span>DEPENDS ON</span><span>RISK</span></div>{rows.map((pr)=><button className={selected===pr.id?"table-row selected-row":"table-row"} onClick={()=>onSelect(pr.id)} key={pr.id}><span className="order-cell"><i>{String(pr.order).padStart(2,"0")}</i></span><span className="pr-cell"><span className="pr-title-line"><b>{pr.title}</b><span className="pr-id">{pr.id}</span></span><span className="pr-subline"><GitBranch size={12}/>{pr.dependencies.length?`${pr.dependencies.length} prerequisite${pr.dependencies.length===1?"":"s"}`:"No prerequisites"}</span></span><span className="table-number">{pr.files.length}<small> files</small></span><span className="dependency-cell">{pr.dependencies.length?pr.dependencies.slice(0,2).join(", "):"—"}{pr.dependencies.length>2&&` +${pr.dependencies.length-2}`}</span><span>{(conflictLookup.get(pr.id)?.length??0)>0?<span className="risk-pill"><TriangleAlert size={12}/>{conflictLookup.get(pr.id)?.length}</span>:<span className="safe-pill"><Check size={12}/>Clear</span>}</span></button>)}</div>}
function PRInspector({pr,conflicts,prById,onSelect}:{pr?:PR;conflicts:string[];prById:Map<string,PR>;onSelect:(id:string)=>void}) {if(!pr)return <aside className="inspector empty-inspector"><GitBranch size={23}/><b>Select a pull request</b><span>Choose a row to inspect its files, dependencies, and conflict links.</span></aside>;return <aside className="inspector"><div className="inspector-top"><div className="inspector-mark"><GitBranch size={16}/></div><span>PR INSPECTOR</span><span className="inspector-order">#{pr.order}</span></div><div className="inspector-prid">{pr.id}</div><h3>{pr.title}</h3><div className="inspector-tags"><span className="tag tag-green"><Check size={12}/>Ready to schedule</span><span className="tag">{pr.files.length} changed files</span></div><div className="inspector-section"><div className="section-title">DEPENDENCIES <span>{pr.dependencies.length}</span></div>{pr.dependencies.length?pr.dependencies.map((id)=><button className="dependency-item" onClick={()=>onSelect(id)} key={id}><GitBranch size={13}/><span><b>{id}</b><small>{prById.get(id)?.title??"Prerequisite pull request"}</small></span><ArrowRight size={13}/></button>):<div className="inspector-empty">No prerequisites. This PR can enter the schedule immediately.</div>}</div><div className="inspector-section"><div className="section-title">CHANGED FILES <span>{pr.files.length}</span></div><div className="file-list">{pr.files.map((file)=><div className="file-item" key={file}><Code2 size={13}/><span>{file}</span></div>)}</div></div><div className="inspector-section"><div className="section-title">CONFLICT LINKS <span>{conflicts.length}</span></div>{conflicts.length?conflicts.slice(0,8).map((id)=><button className="conflict-link" onClick={()=>onSelect(id)} key={id}><TriangleAlert size={13}/><span><b>{id}</b><small>{prById.get(id)?.title??"Overlapping pull request"}</small></span><ArrowRight size={13}/></button>):<div className="inspector-empty success-empty"><Check size={14}/> No file overlaps found.</div>}</div></aside>}
