#ifdef _WIN32
#define POPEN _popen
#define PCLOSE _pclose
#else
#define POPEN popen
#define PCLOSE pclose
#endif

// =====================================================
// MINIMAL JSON PARSER (avoids shell-escaping --jq on Windows)
// =====================================================

struct JsonValue {
    enum Type { J_NULL, J_BOOL, J_NUMBER, J_STRING, J_ARRAY, J_OBJECT };
    Type type = J_NULL;
    bool boolVal = false;
    long long numVal = 0;
    string strVal;
    vector<JsonValue> arrVal;
    unordered_map<string, JsonValue> objVal;

    const JsonValue& get(const string& key) const {
        static const JsonValue nullVal;
        if (type != J_OBJECT) return nullVal;
        auto it = objVal.find(key);
        return (it != objVal.end()) ? it->second : nullVal;
    }

    string asString(const string& fallback = "") const {
        return (type == J_STRING) ? strVal : fallback;
    }

    long long asNumber(long long fallback = 0) const {
        return (type == J_NUMBER) ? numVal : fallback;
    }

    bool asBool(bool fallback = false) const {
        return (type == J_BOOL) ? boolVal : fallback;
    }
};

class JsonParser {
private:
    const string& src;
    size_t pos = 0;

    void skipWs() {
        while (pos < src.size() && isspace((unsigned char)src[pos])) {
            pos++;
        }
    }

    string parseString() {
        pos++; // skip opening '"'
        string out;
        while (pos < src.size()) {
            char c = src[pos++];
            if (c == '"') return out;
            if (c == '\\' && pos < src.size()) {
                char esc = src[pos++];
                switch (esc) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u':
                        if (pos + 4 <= src.size()) pos += 4;
                        break;
                    default: out += esc; break;
                }
            } else {
                out += c;
            }
        }
        return out;
    }

    JsonValue parseNumber() {
        size_t start = pos;
        if (src[pos] == '-') pos++;
        while (pos < src.size() && (isdigit((unsigned char)src[pos]) || src[pos] == '.' ||
               src[pos] == 'e' || src[pos] == 'E' || src[pos] == '+' || src[pos] == '-')) {
            pos++;
        }
        JsonValue v;
        v.type = JsonValue::J_NUMBER;
        v.numVal = stoll(src.substr(start, pos - start));
        return v;
    }

    JsonValue parseArray() {
        pos++; // skip '['
        JsonValue v;
        v.type = JsonValue::J_ARRAY;
        skipWs();
        if (pos < src.size() && src[pos] == ']') {
            pos++;
            return v;
        }
        while (pos < src.size()) {
            v.arrVal.push_back(parseValue());
            skipWs();
            if (pos < src.size() && src[pos] == ',') {
                pos++;
            } else {
                if (pos < src.size() && src[pos] == ']') pos++;
                break;
            }
        }
        return v;
    }

    JsonValue parseObject() {
        pos++; // skip '{'
        JsonValue v;
        v.type = JsonValue::J_OBJECT;
        skipWs();
        if (pos < src.size() && src[pos] == '}') {
            pos++;
            return v;
        }
        while (pos < src.size()) {
            skipWs();
            if (pos >= src.size() || src[pos] != '"') break;
            string key = parseString();
            skipWs();
            if (pos < src.size() && src[pos] == ':') pos++;
            v.objVal[key] = parseValue();
            skipWs();
            if (pos < src.size() && src[pos] == ',') {
                pos++;
            } else {
                if (pos < src.size() && src[pos] == '}') pos++;
                break;
            }
        }
        return v;
    }

public:
    JsonParser(const string& input) : src(input) {}

    bool hasMore() {
        skipWs();
        return pos < src.size();
    }

    JsonValue parseValue() {
        skipWs();
        if (pos >= src.size()) return JsonValue{};

        char c = src[pos];
        if (c == '"') {
            JsonValue v;
            v.type = JsonValue::J_STRING;
            v.strVal = parseString();
            return v;
        }
        if (c == '{') return parseObject();
        if (c == '[') return parseArray();
        if (c == 't' && src.compare(pos, 4, "true") == 0) {
            pos += 4;
            JsonValue v;
            v.type = JsonValue::J_BOOL;
            v.boolVal = true;
            return v;
        }
        if (c == 'f' && src.compare(pos, 5, "false") == 0) {
            pos += 5;
            JsonValue v;
            v.type = JsonValue::J_BOOL;
            v.boolVal = false;
            return v;
        }
        if (c == 'n' && src.compare(pos, 4, "null") == 0) {
            pos += 4;
            return JsonValue{};
        }
        if (c == '-' || isdigit((unsigned char)c)) {
            return parseNumber();
        }
        pos++;
        return JsonValue{};
    }
};

// =====================================================
// GITHUB CLI CLIENT
// =====================================================

class GitHubClient {
private:
    static string trim(const string& s) {
        size_t start = s.find_first_not_of(" \t\r\n");
        if (start == string::npos) return "";
        size_t end = s.find_last_not_of(" \t\r\n");
        return s.substr(start, end - start + 1);
    }

    static string toLower(string s) {
        transform(s.begin(), s.end(), s.begin(),
                  [](unsigned char c) { return tolower(c); });
        return s;
    }

    static string runCommand(const string& cmd, int& exitCode) {
        string result;
        char buffer[4096];

        FILE* pipe = POPEN((cmd + " 2>&1").c_str(), "r");
        if (!pipe) {
            exitCode = -1;
            return "Failed to execute command.";
        }

        while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
            result += buffer;
        }

        exitCode = PCLOSE(pipe);
        return result;
    }

    static void addUniqueDep(vector<string>& deps, const string& depId, const string& selfId) {
        if (depId.empty() || depId == selfId) return;
        if (find(deps.begin(), deps.end(), depId) == deps.end()) {
            deps.push_back(depId);
        }
    }

    static vector<string> extractBodyDependencies(const string& body, const string& selfId) {
        vector<string> deps;
        regex depRegex("(?:depends\\s+on|blocked\\s+by|requires)\\s+#(\\d+)",
                       regex_constants::icase);
        auto begin = sregex_iterator(body.begin(), body.end(), depRegex);
        auto end = sregex_iterator();

        for (auto it = begin; it != end; ++it) {
            addUniqueDep(deps, "#" + (*it)[1].str(), selfId);
        }
        return deps;
    }

    static bool isStrictCommitSubset(
        const unordered_set<string>& sub,
        const unordered_set<string>& sup
    ) {
        if (sub.empty() || sub.size() >= sup.size()) {
            return false;
        }
        for (const string& oid : sub) {
            if (sup.count(oid) == 0) {
                return false;
            }
        }
        return true;
    }

public:
    static bool checkAuth() {
        int code = 0;
        runCommand("gh --version", code);
        if (code != 0) {
            cout << "Error: GitHub CLI ('gh') is not installed or not in PATH.\n";
            cout << "Install it from: https://cli.github.com/\n";
            return false;
        }

        runCommand("gh auth status", code);
        if (code != 0) {
            cout << "Error: You are not logged in to GitHub CLI.\n";
            cout << "Run 'gh auth login' in your terminal first.\n";
            return false;
        }

        return true;
    }

    static bool listUserRepositories(vector<string>& repos, string& errorMsg) {
        int code = 0;
        string out = runCommand(
            "gh repo list --limit 20 --json nameWithOwner",
            code
        );

        repos.clear();
        if (code != 0) {
            errorMsg = out;
            return false;
        }

        JsonValue root = JsonParser(out).parseValue();
        if (root.type == JsonValue::J_ARRAY) {
            for (const auto& item : root.arrVal) {
                string name = trim(item.get("nameWithOwner").asString());
                if (!name.empty()) {
                    repos.push_back(name);
                }
            }
        }
        return true;
    }

    static string selectRepository() {
        vector<string> repos;
        string err;
        listUserRepositories(repos, err);

        cout << "\n--- Select GitHub Repository ---\n";
        if (!repos.empty()) {
            for (size_t i = 0; i < repos.size(); i++) {
                cout << "  " << (i + 1) << ". " << repos[i] << "\n";
            }
            cout << "  0. Enter owner/repo manually\n";
            cout << "Choose a number (or 0): ";

            string choiceStr;
            getline(cin, choiceStr);
            choiceStr = trim(choiceStr);

            if (!choiceStr.empty() && all_of(choiceStr.begin(), choiceStr.end(), ::isdigit)) {
                int choice = stoi(choiceStr);
                if (choice >= 1 && choice <= (int)repos.size()) {
                    return repos[choice - 1];
                }
            }
        } else {
            cout << "Could not list repositories automatically.\n";
        }

        cout << "Enter repository (owner/name): ";
        string manualRepo;
        getline(cin, manualRepo);
        return trim(manualRepo);
    }

    static bool fetchPullRequests(
        const string& repo,
        vector<PullRequest>& prs,
        string& errorMsg,
        vector<pair<string, string>>* blockedOut = nullptr
    ) {
        size_t slashPos = repo.find('/');
        if (slashPos == string::npos || slashPos == 0 || slashPos + 1 >= repo.size()) {
            errorMsg = "Invalid repository format '" + repo + "'. Expected 'owner/name'.";
            return false;
        }
        string owner = repo.substr(0, slashPos);
        string name = repo.substr(slashPos + 1);

        string query =
            "query($owner: String!, $name: String!, $endCursor: String) { "
            "repository(owner: $owner, name: $name) { "
            "pullRequests(states: OPEN, first: 50, after: $endCursor) { "
            "pageInfo { hasNextPage endCursor } "
            "nodes { "
            "number title isDraft reviewDecision headRefName baseRefName body "
            "files(first: 100) { nodes { path } } "
            "commits(first: 50) { nodes { commit { oid } } } "
            "} } } }";

        string cmd =
            "gh api graphql --paginate -F owner=\"" + owner + "\" -F name=\"" + name + "\" "
            "-f query=\"" + query + "\"";

        int code = 0;
        string out = runCommand(cmd, code);
        if (code != 0) {
            errorMsg = "Failed to fetch PRs for '" + repo + "':\n" + out;
            return false;
        }

        struct RawPR {
            PullRequest pr;
            string headBranch;
            string baseBranch;
            string body;
            unordered_set<string> commitOids;
        };

        vector<RawPR> rawList;
        unordered_map<string, string> nonReadyStatus;

        JsonParser parser(out);
        bool parsedAnyPage = false;

        while (parser.hasMore()) {
            JsonValue page = parser.parseValue();
            if (page.type != JsonValue::J_OBJECT) continue;

            const JsonValue& nodes = page.get("data")
                                         .get("repository")
                                         .get("pullRequests")
                                         .get("nodes");
            if (nodes.type != JsonValue::J_ARRAY) continue;
            parsedAnyPage = true;

            for (const auto& item : nodes.arrVal) {
                RawPR raw;
                raw.pr.id = "#" + to_string(item.get("number").asNumber());
                raw.pr.title = item.get("title").asString();

                bool isDraft = item.get("isDraft").asBool(false);
                string review = item.get("reviewDecision").asString();
                if (isDraft) {
                    raw.pr.status = "draft";
                    nonReadyStatus[raw.pr.id] = "draft";
                } else if (review == "CHANGES_REQUESTED") {
                    raw.pr.status = "blocked";
                    nonReadyStatus[raw.pr.id] = "blocked";
                } else {
                    raw.pr.status = "ready";
                }

                raw.headBranch = item.get("headRefName").asString();
                raw.baseBranch = item.get("baseRefName").asString();
                raw.body = item.get("body").asString();

                const JsonValue& filesArr = item.get("files").get("nodes");
                if (filesArr.type == JsonValue::J_ARRAY) {
                    for (const auto& f : filesArr.arrVal) {
                        string path = f.get("path").asString();
                        if (!path.empty()) raw.pr.files.push_back(path);
                    }
                }

                const JsonValue& commitsArr = item.get("commits").get("nodes");
                if (commitsArr.type == JsonValue::J_ARRAY) {
                    for (const auto& c : commitsArr.arrVal) {
                        string oid = c.get("commit").get("oid").asString();
                        if (!oid.empty()) raw.commitOids.insert(oid);
                    }
                }

                rawList.push_back(raw);
            }
        }

        if (!parsedAnyPage) {
            errorMsg = "Unexpected response from GitHub CLI:\n" + out;
            return false;
        }

        // Map branch name -> PR ID (handles stacked PRs)
        unordered_map<string, string> branchToId;
        for (const auto& item : rawList) {
            if (!item.headBranch.empty() && item.headBranch != item.baseBranch) {
                branchToId[item.headBranch] = item.pr.id;
            }
        }

        // Detect dependencies across all open PRs before filtering non-ready ones
        for (size_t i = 0; i < rawList.size(); i++) {
            // 1. Stacked base branch
            auto it = branchToId.find(rawList[i].baseBranch);
            if (it != branchToId.end()) {
                addUniqueDep(rawList[i].pr.dependencies, it->second, rawList[i].pr.id);
            }

            // 2. Shared commit history (if PR j's commits are a strict subset of PR i's commits)
            for (size_t j = 0; j < rawList.size(); j++) {
                if (i == j) continue;
                if (isStrictCommitSubset(rawList[j].commitOids, rawList[i].commitOids)) {
                    addUniqueDep(rawList[i].pr.dependencies, rawList[j].pr.id, rawList[i].pr.id);
                }
            }

            // 3. Explicit "Depends on #N" in PR body
            vector<string> bodyDeps = extractBodyDependencies(rawList[i].body, rawList[i].pr.id);
            for (const string& dep : bodyDeps) {
                addUniqueDep(rawList[i].pr.dependencies, dep, rawList[i].pr.id);
            }
        }

        // Propagate blocking transitively: if a PR depends on a non-ready PR, block it too
        bool changed = true;
        while (changed) {
            changed = false;
            for (const auto& item : rawList) {
                if (nonReadyStatus.count(item.pr.id)) continue;
                for (const string& dep : item.pr.dependencies) {
                    if (nonReadyStatus.count(dep)) {
                        nonReadyStatus[item.pr.id] = "blocked by " + dep + " (" + nonReadyStatus[dep] + ")";
                        changed = true;
                        break;
                    }
                }
            }
        }

        prs.clear();
        for (const auto& item : rawList) {
            if (item.pr.status != "ready") {
                continue;
            }
            auto blockedIt = nonReadyStatus.find(item.pr.id);
            if (blockedIt != nonReadyStatus.end()) {
                if (blockedOut != nullptr) {
                    blockedOut->push_back({item.pr.id, blockedIt->second});
                } else {
                    cout << "Blocked: Ready PR " << item.pr.id
                         << " excluded (" << blockedIt->second << ").\n";
                }
                continue;
            }
            prs.push_back(item.pr);
        }

        return true;
    }

    static void executeMergesInOrder(
        const string& repo,
        const vector<PullRequest>& prs,
        const vector<int>& order
    ) {
        cout << "\nDo you want to merge all " << order.size()
             << " PRs into '" << repo << "' in this exact order? (y/n): ";
        string confirm;
        getline(cin, confirm);
        if (toLower(trim(confirm)) != "y") {
            cout << "Merge cancelled. No changes were pushed.\n";
            return;
        }

        cout << "Select merge method [1: merge, 2: squash, 3: rebase] (default 1): ";
        string methodChoice;
        getline(cin, methodChoice);
        methodChoice = trim(methodChoice);

        string mergeFlag = "--merge";
        if (methodChoice == "2") mergeFlag = "--squash";
        else if (methodChoice == "3") mergeFlag = "--rebase";

        cout << "\n===== EXECUTING MERGES =====\n";
        for (size_t i = 0; i < order.size(); i++) {
            const PullRequest& pr = prs[order[i]];
            string prNumber = pr.id;
            if (!prNumber.empty() && prNumber[0] == '#') {
                prNumber = prNumber.substr(1);
            }

            cout << "[" << (i + 1) << "/" << order.size() << "] Merging PR "
                 << pr.id << " (" << pr.title << ")...\n";

            string cmd = "gh pr merge " + prNumber + " --repo \"" + repo + "\" " + mergeFlag;
            int code = 0;
            string out = runCommand(cmd, code);

            if (code != 0) {
                cout << "\nERROR: Failed to merge PR " << pr.id << ".\n";
                cout << out << "\n";
                cout << "Stopping automated merge to prevent out-of-order state.\n";
                return;
            }

            cout << "  -> Merged " << pr.id << " successfully.\n";
        }

        cout << "\nAll scheduled PRs merged in order!\n";
    }
};
