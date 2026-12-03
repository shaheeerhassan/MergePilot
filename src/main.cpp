#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <queue>
#include <regex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace std;

#include "models/PullRequest.cpp"
#include "models/ComparePR.cpp"
#include "core/DependencyGraph.cpp"
#include "core/ConflictDetector.cpp"
#include "core/MergeScheduler.cpp"
#include "clients/GitHubClient.cpp"
#include "clients/DatabaseClient.cpp"

bool buildAndSchedule(
    vector<PullRequest>& prs,
    DependencyGraph& graph,
    ConflictDetector& detector,
    vector<int>& order,
    long long& elapsedMs
) {
    auto start = chrono::high_resolution_clock::now();

    unordered_map<string, int> idToIndex;
    for (int i = 0; i < (int)prs.size(); i++) {
        idToIndex[prs[i].id] = i;
    }

    for (int i = 0; i < (int)prs.size(); i++) {
        for (const string& depId : prs[i].dependencies) {
            auto it = idToIndex.find(depId);
            if (it != idToIndex.end()) {
                graph.addDependency(it->second, i);
            }
        }
    }

    detector.build(prs);

    MergeScheduler scheduler(prs, graph, detector);
    order = scheduler.schedule();

    auto end = chrono::high_resolution_clock::now();
    elapsedMs = chrono::duration_cast<chrono::milliseconds>(end - start).count();

    return !order.empty();
}

void displayDemoReport(
    const vector<PullRequest>& prs,
    const vector<int>& order,
    ConflictDetector& detector,
    long long elapsedMs
) {
    long long conflictCount = 0;
    vector<pair<int, int>> sampleConflicts;
    for (int i = 0; i < (int)prs.size(); i++) {
        for (int j = i + 1; j < (int)prs.size(); j++) {
            if (detector.hasConflict(i, j)) {
                conflictCount++;
                if (sampleConflicts.size() < 15) {
                    sampleConflicts.push_back({i, j});
                }
            }
        }
    }

    cout << "\n===== DEMO BENCHMARK SUMMARY =====\n";
    cout << "  PRs scheduled       : " << order.size() << " / " << prs.size() << "\n";
    cout << "  Conflict pairs found: " << conflictCount << "\n";
    cout << "  Algorithm runtime   : " << elapsedMs << " ms\n";

    cout << "\n===== SAMPLE CONFLICTS (first " << sampleConflicts.size()
         << " of " << conflictCount << ") =====\n";
    for (const auto& p : sampleConflicts) {
        cout << "  [!] " << prs[p.first].id << " (" << prs[p.first].title << ")"
             << " <-> "
             << prs[p.second].id << " (" << prs[p.second].title << ")\n";
    }

    int previewLimit = min(20, (int)order.size());
    cout << "\n===== MERGE SCHEDULE (first " << previewLimit
         << " of " << order.size() << ") =====\n";
    for (int i = 0; i < previewLimit; i++) {
        const PullRequest& pr = prs[order[i]];
        cout << (i + 1) << ". " << pr.id << " - " << pr.title
             << " [" << pr.files.size() << " files]\n";
    }

    if ((int)order.size() > previewLimit) {
        cout << "\nShow all " << order.size() << " scheduled PRs? (y/n): ";
        string ans;
        getline(cin, ans);
        if (!ans.empty() && (ans[0] == 'y' || ans[0] == 'Y')) {
            for (int i = previewLimit; i < (int)order.size(); i++) {
                const PullRequest& pr = prs[order[i]];
                cout << (i + 1) << ". " << pr.id << " - " << pr.title
                     << " [" << pr.files.size() << " files]\n";
            }
        }
    }
}

int runGitHubMode() {
    if (!GitHubClient::checkAuth()) {
        return 1;
    }

    string repo = GitHubClient::selectRepository();
    if (repo.empty()) {
        cout << "Error: No repository selected.\n";
        return 1;
    }

    cout << "\nAnalyzing open PRs in '" << repo << "'...\n";

    vector<PullRequest> prs;
    string errorMsg;
    if (!GitHubClient::fetchPullRequests(repo, prs, errorMsg)) {
        cout << "\n" << errorMsg << "\n";
        return 1;
    }

    if (prs.empty()) {
        cout << "No ready pull requests found in '" << repo << "'.\n";
        return 0;
    }

    DependencyGraph graph(prs.size());
    ConflictDetector detector(prs.size());
    vector<int> order;
    long long elapsedMs = 0;

    if (!buildAndSchedule(prs, graph, detector, order, elapsedMs)) {
        cout << "\nError: Cannot generate merge order (circular dependency detected).\n";
        return 1;
    }

    MergeScheduler scheduler(prs, graph, detector);
    scheduler.schedule();
    scheduler.displaySchedule();
    detector.displayConflicts(prs);
    GitHubClient::executeMergesInOrder(repo, prs, order);

    return 0;
}

int runPublicRepoAnalysisMode() {
    if (!GitHubClient::checkAuth()) {
        return 1;
    }

    cout << "\nEnter GitHub repository (owner/name, e.g. cli/cli): ";
    string repo;
    getline(cin, repo);
    size_t start = repo.find_first_not_of(" \t\r\n");
    size_t end = repo.find_last_not_of(" \t\r\n");
    repo = (start == string::npos) ? "" : repo.substr(start, end - start + 1);

    if (repo.empty() || repo.find('/') == string::npos) {
        cout << "Error: Invalid repository format. Expected 'owner/name'.\n";
        return 1;
    }

    cout << "\nFetching & analyzing open PRs in '" << repo << "' (read-only)...\n";

    vector<PullRequest> prs;
    string errorMsg;
    if (!GitHubClient::fetchPullRequests(repo, prs, errorMsg)) {
        cout << "\n" << errorMsg << "\n";
        return 1;
    }

    if (prs.empty()) {
        cout << "No ready pull requests found in '" << repo << "'.\n";
        return 0;
    }

    DependencyGraph graph(prs.size());
    ConflictDetector detector(prs.size());
    vector<int> order;
    long long elapsedMs = 0;

    if (!buildAndSchedule(prs, graph, detector, order, elapsedMs)) {
        cout << "\nError: Cannot generate merge order (circular dependency detected).\n";
        return 1;
    }

    displayDemoReport(prs, order, detector, elapsedMs);
    return 0;
}

int runDemoMode() {
    cout << "\nEnter SQLite DB path (default: data/mergepilot_demo.db): ";
    string dbPath;
    getline(cin, dbPath);
    if (dbPath.empty()) {
        dbPath = "data/mergepilot_demo.db";
    }

    cout << "Loading PRs from '" << dbPath << "'...\n";

    vector<PullRequest> prs;
    string errorMsg;
    if (!DatabaseClient::loadPullRequests(dbPath, prs, errorMsg)) {
        cout << "\n" << errorMsg << "\n";
        return 1;
    }

    if (prs.empty()) {
        cout << "No ready pull requests found in '" << dbPath << "'.\n";
        return 0;
    }

    DependencyGraph graph(prs.size());
    ConflictDetector detector(prs.size());
    vector<int> order;
    long long elapsedMs = 0;

    if (!buildAndSchedule(prs, graph, detector, order, elapsedMs)) {
        cout << "\nError: Cannot generate merge order (circular dependency detected).\n";
        return 1;
    }

    displayDemoReport(prs, order, detector, elapsedMs);
    return 0;
}

string jsonEscape(const string& s) {
    string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    ostringstream hexBuf;
                    hexBuf << "\\u" << hex << setw(4) << setfill('0') << (int)c;
                    out += hexBuf.str();
                } else {
                    out += (char)c;
                }
        }
    }
    return out;
}

void printJsonStringArray(const vector<string>& items) {
    cout << "[";
    for (size_t i = 0; i < items.size(); i++) {
        if (i > 0) cout << ",";
        cout << "\"" << jsonEscape(items[i]) << "\"";
    }
    cout << "]";
}

void printJsonError(const string& msg) {
    cout << "{\"ok\":false,\"error\":\"" << jsonEscape(msg) << "\"}\n";
}

void printJsonAnalysis(
    const string& mode,
    const string& target,
    const vector<PullRequest>& prs,
    const vector<int>& order,
    ConflictDetector& detector,
    const vector<pair<string, string>>& blocked,
    long long elapsedMs
) {
    long long totalConflicts = 0;
    vector<pair<int, int>> sampleConflicts;
    const size_t MAX_JSON_CONFLICTS = 1000;

    for (int i = 0; i < (int)prs.size(); i++) {
        for (int j = i + 1; j < (int)prs.size(); j++) {
            if (detector.hasConflict(i, j)) {
                totalConflicts++;
                if (sampleConflicts.size() < MAX_JSON_CONFLICTS) {
                    sampleConflicts.push_back({i, j});
                }
            }
        }
    }

    cout << "{";
    cout << "\"ok\":true,";
    cout << "\"mode\":\"" << jsonEscape(mode) << "\",";
    cout << "\"target\":\"" << jsonEscape(target) << "\",";
    cout << "\"runtimeMs\":" << elapsedMs << ",";
    cout << "\"totalScheduled\":" << order.size() << ",";
    cout << "\"totalBlocked\":" << blocked.size() << ",";
    cout << "\"totalConflicts\":" << totalConflicts << ",";

    cout << "\"schedule\":[";
    for (size_t i = 0; i < order.size(); i++) {
        const PullRequest& pr = prs[order[i]];
        if (i > 0) cout << ",";
        cout << "{";
        cout << "\"order\":" << (i + 1) << ",";
        cout << "\"id\":\"" << jsonEscape(pr.id) << "\",";
        cout << "\"title\":\"" << jsonEscape(pr.title) << "\",";
        cout << "\"files\":"; printJsonStringArray(pr.files); cout << ",";
        cout << "\"dependencies\":"; printJsonStringArray(pr.dependencies);
        cout << "}";
    }
    cout << "],";

    cout << "\"blocked\":[";
    for (size_t i = 0; i < blocked.size(); i++) {
        if (i > 0) cout << ",";
        cout << "{\"id\":\"" << jsonEscape(blocked[i].first)
             << "\",\"reason\":\"" << jsonEscape(blocked[i].second) << "\"}";
    }
    cout << "],";

    cout << "\"conflicts\":[";
    for (size_t i = 0; i < sampleConflicts.size(); i++) {
        if (i > 0) cout << ",";
        cout << "{\"a\":\"" << jsonEscape(prs[sampleConflicts[i].first].id)
             << "\",\"b\":\"" << jsonEscape(prs[sampleConflicts[i].second].id) << "\"}";
    }
    cout << "]";

    cout << "}\n";
}

int runJsonMode(int argc, char* argv[]) {
    bool listRepos = false;
    bool demoMode = false;
    string repo;
    string dbPath = "data/mergepilot_demo.db";

    for (int i = 1; i < argc; i++) {
        string arg = argv[i];
        if (arg == "--list-repos") {
            listRepos = true;
        } else if (arg == "--demo") {
            demoMode = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                dbPath = argv[++i];
            }
        } else if (arg == "--repo" && i + 1 < argc) {
            repo = argv[++i];
        }
    }

    if (listRepos) {
        vector<string> repos;
        string err;
        if (!GitHubClient::listUserRepositories(repos, err)) {
            printJsonError(err.empty() ? "Failed to list GitHub repositories." : err);
            return 1;
        }
        cout << "{\"ok\":true,\"repos\":";
        printJsonStringArray(repos);
        cout << "}\n";
        return 0;
    }

    vector<PullRequest> prs;
    vector<pair<string, string>> blocked;
    string errorMsg;
    string modeLabel;
    string target;

    if (demoMode) {
        modeLabel = "demo";
        target = dbPath;
        if (!DatabaseClient::loadPullRequests(dbPath, prs, errorMsg)) {
            printJsonError(errorMsg);
            return 1;
        }
    } else if (!repo.empty()) {
        modeLabel = "github";
        target = repo;
        if (!GitHubClient::fetchPullRequests(repo, prs, errorMsg, &blocked)) {
            printJsonError(errorMsg);
            return 1;
        }
    } else {
        printJsonError("Missing mode flag. Use --repo <owner/name>, --demo [dbPath], or --list-repos.");
        return 1;
    }

    if (prs.empty()) {
        ConflictDetector emptyDetector(0);
        printJsonAnalysis(modeLabel, target, prs, {}, emptyDetector, blocked, 0);
        return 0;
    }

    DependencyGraph graph(prs.size());
    ConflictDetector detector(prs.size());
    vector<int> order;
    long long elapsedMs = 0;

    // Silence MergeScheduler's console cycle message so stdout remains valid JSON
    streambuf* origCout = cout.rdbuf(nullptr);
    bool ok = buildAndSchedule(prs, graph, detector, order, elapsedMs);
    cout.rdbuf(origCout);

    if (!ok) {
        printJsonError("Circular dependencies detected. Cannot generate merge order.");
        return 1;
    }

    printJsonAnalysis(modeLabel, target, prs, order, detector, blocked, elapsedMs);
    return 0;
}

int main(int argc, char* argv[]) {
    for (int i = 1; i < argc; i++) {
        if (string(argv[i]) == "--json") {
            return runJsonMode(argc, argv);
        }
    }

    cout << "==========================================\n";
    cout << "          MERGEPILOT - CLI TOOL\n";
    cout << "==========================================\n";
    cout << "  1. Connect to Your GitHub Repo (Analyze & Merge)\n";
    cout << "  2. Analyze Any GitHub Repo (Read-Only Demo: owner/name)\n";
    cout << "  3. Offline Demo Mode (SQLite Database - 500 PRs)\n";
    cout << "Select mode [1/2/3]: ";

    string mode;
    getline(cin, mode);

    if (mode == "2") {
        return runPublicRepoAnalysisMode();
    }
    if (mode == "3") {
        return runDemoMode();
    }
    return runGitHubMode();
}
