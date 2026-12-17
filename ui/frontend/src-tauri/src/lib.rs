use serde::Serialize;
use serde_json::Value;
use std::path::PathBuf;
use std::process::{Command, Output};
use tauri::{AppHandle, Emitter, Manager};

#[derive(Clone, Serialize)]
struct MergeProgress {
    index: usize,
    total: usize,
    pr_id: String,
    ok: bool,
    message: String,
}

#[derive(Serialize)]
struct EngineStatus { ready: bool }

fn project_root() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR"))
        .join("..").join("..").join("..")
        .canonicalize().unwrap_or_else(|_| PathBuf::from(env!("CARGO_MANIFEST_DIR")))
}

fn engine_path(app: &AppHandle) -> PathBuf {
    let current_exe = std::env::current_exe().ok().and_then(|p| p.canonicalize().ok());
    if let Ok(resources) = app.path().resource_dir() {
        let bundled = resources.join("mergepilot.exe");
        if let Ok(canonical) = bundled.canonicalize() {
            if Some(&canonical) != current_exe.as_ref() { return canonical; }
        }
    }
    project_root().join("mergepilot.exe")
}

fn command(program: &str) -> Command {
    let mut cmd = Command::new(program);
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        cmd.creation_flags(0x08000000);
    }
    cmd
}

fn run_engine(app: &AppHandle, args: &[&str]) -> Result<Value, String> {
    let exe = engine_path(app);
    if !exe.exists() {
        return Err(format!("C++ engine not found at {}. Build it with: g++ -std=c++17 src/main.cpp -o mergepilot.exe", exe.display()));
    }
    let output = command(exe.to_string_lossy().as_ref())
        .current_dir(project_root())
        .arg("--json").args(args).output()
        .map_err(|e| format!("Could not start MergePilot engine: {e}"))?;
    parse_engine_output(output)
}

fn parse_engine_output(output: Output) -> Result<Value, String> {
    let stdout = String::from_utf8_lossy(&output.stdout);
    let stderr = String::from_utf8_lossy(&output.stderr);
    let raw = if stdout.trim().is_empty() { stderr.trim() } else { stdout.trim() };
    let value: Value = serde_json::from_str(raw).map_err(|_| {
        if raw.is_empty() { format!("Engine exited with code {} and returned no output.", output.status) }
        else { raw.to_string() }
    })?;
    if value.get("ok").and_then(Value::as_bool) != Some(true) {
        return Err(value.get("error").and_then(Value::as_str).unwrap_or("Analysis failed.").to_string());
    }
    Ok(value)
}

#[tauri::command]
async fn list_repositories(app: AppHandle) -> Result<Vec<String>, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let result = run_engine(&app, &["--list-repos"])?;
        serde_json::from_value(result.get("repos").cloned().unwrap_or(Value::Array(vec![])))
            .map_err(|e| format!("Invalid repository response: {e}"))
    })
    .await
    .map_err(|e| format!("Repository lookup task failed: {e}"))?
}

#[tauri::command]
fn engine_status(app: AppHandle) -> EngineStatus {
    EngineStatus { ready: engine_path(&app).is_file() }
}

#[tauri::command]
async fn analyze(app: AppHandle, mode: String, target: String) -> Result<Value, String> {
    let target = target.trim().to_owned();
    if target.is_empty() { return Err("Select a repository or enter a database path first.".into()); }
    tauri::async_runtime::spawn_blocking(move || match mode.as_str() {
        "demo" => run_engine(&app, &["--demo", &target]),
        "github" => run_engine(&app, &["--repo", &target]),
        _ => Err("Unknown analysis mode.".into()),
    })
    .await
    .map_err(|e| format!("Analysis task failed: {e}"))?
}

#[tauri::command]
async fn merge_scheduled(
    app: AppHandle,
    repo: String,
    pr_ids: Vec<String>,
    method: String,
) -> Result<(), String> {
    tauri::async_runtime::spawn_blocking(move || {
        if !["merge", "squash", "rebase"].contains(&method.as_str()) {
            return Err("Choose merge, squash, or rebase.".into());
        }
        if repo.trim().is_empty() || pr_ids.is_empty() { return Err("No repository or scheduled PRs were provided.".into()); }
        let merge_flag = format!("--{method}");
        for (i, id) in pr_ids.iter().enumerate() {
            let number = id.trim_start_matches('#');
            if number.is_empty() || !number.chars().all(|c| c.is_ascii_digit()) {
                return Err(format!("Invalid pull request ID: {id}"));
            }
            let output = command("gh").args(["pr", "merge", number, "--repo", repo.trim(), merge_flag.as_str()])
                .output().map_err(|e| format!("Could not start GitHub CLI: {e}"))?;
            let text = if output.status.success() {
                String::from_utf8_lossy(&output.stdout).trim().to_string()
            } else if output.stderr.is_empty() {
                String::from_utf8_lossy(&output.stdout).trim().to_string()
            } else {
                String::from_utf8_lossy(&output.stderr).trim().to_string()
            };
            let event = MergeProgress { index: i + 1, total: pr_ids.len(), pr_id: id.clone(), ok: output.status.success(), message: text.clone() };
            let _ = app.emit("merge-progress", event);
            if !output.status.success() {
                return Err(format!("Stopped at {id}: {}", if text.is_empty() { "gh pr merge failed" } else { &text }));
            }
        }
        Ok(())
    })
    .await
    .map_err(|e| format!("Merge task failed: {e}"))?
}

pub fn run() {
    tauri::Builder::default()
        .invoke_handler(tauri::generate_handler![list_repositories, engine_status, analyze, merge_scheduled])
        .run(tauri::generate_context!())
        .expect("error while running MergePilot");
}
