#include <fstream>

class DatabaseClient {
private:
    static string runPythonQuery(const string& dbPath, int& exitCode) {
        string pyScript =
            "import json, sqlite3, sys; "
            "conn = sqlite3.connect(sys.argv[1]); "
            "cur = conn.cursor(); "
            "prs = {r[0]: {'id': r[0], 'title': r[1], 'priority': r[2], 'estimatedTime': r[3], 'status': r[4], 'files': [], 'dependencies': []} "
            "for r in cur.execute('SELECT id, title, priority, estimated_time, status FROM prs')}; "
            "[prs[r[0]]['files'].append(r[1]) for r in cur.execute('SELECT pr_id, file_path FROM pr_files') if r[0] in prs]; "
            "[prs[r[0]]['dependencies'].append(r[1]) for r in cur.execute('SELECT pr_id, depends_on_id FROM pr_dependencies') if r[0] in prs]; "
            "print(json.dumps(list(prs.values())))";

        string cmd = "python -c \"" + pyScript + "\" \"" + dbPath + "\" 2>&1";
        string result;
        char buffer[4096];

        FILE* pipe = POPEN(cmd.c_str(), "r");
        if (!pipe) {
            exitCode = -1;
            return "Failed to execute Python/SQLite query.";
        }

        while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
            result += buffer;
        }

        exitCode = PCLOSE(pipe);
        return result;
    }

public:
    static bool loadPullRequests(const string& dbPath, vector<PullRequest>& prs, string& errorMsg) {
        ifstream checkFile(dbPath);
        if (!checkFile.good()) {
            errorMsg = "Database file '" + dbPath + "' not found. Run 'python seed_db.py' first.";
            return false;
        }
        checkFile.close();

        int code = 0;
        string out = runPythonQuery(dbPath, code);
        if (code != 0) {
            errorMsg = "Failed to query SQLite database '" + dbPath + "':\n" + out;
            return false;
        }

        JsonValue root = JsonParser(out).parseValue();
        if (root.type != JsonValue::J_ARRAY) {
            errorMsg = "Unexpected SQLite query output:\n" + out;
            return false;
        }

        prs.clear();
        for (const auto& item : root.arrVal) {
            PullRequest pr;
            pr.id = item.get("id").asString();
            pr.title = item.get("title").asString();
            pr.priority = (int)item.get("priority").asNumber(1);
            pr.estimatedTime = (int)item.get("estimatedTime").asNumber(5);
            pr.status = item.get("status").asString("ready");

            const JsonValue& filesArr = item.get("files");
            if (filesArr.type == JsonValue::J_ARRAY) {
                for (const auto& f : filesArr.arrVal) {
                    string path = f.asString();
                    if (!path.empty()) pr.files.push_back(path);
                }
            }

            const JsonValue& depsArr = item.get("dependencies");
            if (depsArr.type == JsonValue::J_ARRAY) {
                for (const auto& d : depsArr.arrVal) {
                    string dep = d.asString();
                    if (!dep.empty()) pr.dependencies.push_back(dep);
                }
            }

            if (pr.status == "ready") {
                prs.push_back(pr);
            }
        }

        return true;
    }
};
