#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iostream>
#include <queue>
#include <regex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace std;

#include "PullRequest.cpp"
#include "ComparePR.cpp"
#include "DependencyGraph.cpp"
#include "ConflictDetector.cpp"
#include "MergeScheduler.cpp"
#include "GitHubClient.cpp"

int main() {
    cout << "==========================================\n";
    cout << "        MERGEPILOT - GITHUB CLI TOOL\n";
    cout << "==========================================\n";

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

    unordered_map<string, int> idToIndex;
    for (int i = 0; i < (int)prs.size(); i++) {
        idToIndex[prs[i].id] = i;
    }

    DependencyGraph graph(prs.size());
    for (int i = 0; i < (int)prs.size(); i++) {
        for (const string& depId : prs[i].dependencies) {
            auto it = idToIndex.find(depId);
            if (it != idToIndex.end()) {
                graph.addDependency(it->second, i);
            } else {
                cout << "Warning: Dependency " << depId
                     << " for PR " << prs[i].id
                     << " is not in the ready PR list.\n";
            }
        }
    }

    ConflictDetector detector(prs.size());
    detector.build(prs);

    MergeScheduler scheduler(prs, graph, detector);
    vector<int> order = scheduler.schedule();

    if (order.empty()) {
        cout << "\nError: Cannot generate merge order (circular dependency detected).\n";
        return 1;
    }

    scheduler.displaySchedule();
    detector.displayConflicts(prs);
    GitHubClient::executeMergesInOrder(repo, prs, order);

    return 0;
}
