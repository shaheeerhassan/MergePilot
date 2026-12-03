class ConflictDetector {

private:

    unordered_map<string, vector<int>> fileMap;

    vector<unordered_set<int>> conflictGraph;

public:

    ConflictDetector(int n) {
        conflictGraph.resize(n);
    }

    void build(vector<PullRequest>& prs) {

        // Build file-to-PR mapping

        for (int i = 0; i < prs.size(); i++) {

            for (string file : prs[i].files) {

                fileMap[file].push_back(i);

            }
        }

        // Generate conflict relationships

        for (auto& entry : fileMap) {

            vector<int>& list = entry.second;

            for (int i = 0; i < list.size(); i++) {

                for (int j = i + 1; j < list.size(); j++) {

                    int a = list[i];
                    int b = list[j];

                    conflictGraph[a].insert(b);
                    conflictGraph[b].insert(a);

                }
            }
        }
    }

    bool hasConflict(int a, int b) {
        if (a < 0 || b < 0 ||
            a >= (int)conflictGraph.size() ||
            b >= (int)conflictGraph.size()) {
            return false;
        }

        return conflictGraph[a].count(b) > 0;
    }

    void displayConflicts(const vector<PullRequest>& prs) const {
        cout << "\n#### POTENTIAL FILE CONFLICTS ####n";
        bool found = false;

        for (int i = 0; i < (int)conflictGraph.size(); i++) {
            for (int j : conflictGraph[i]) {
                if (i < j) {
                    found = true;
                    cout << "  [!] " << prs[i].id << " (" << prs[i].title << ")"
                         << " <-> "
                         << prs[j].id << " (" << prs[j].title << ")\n";
                }
            }
        }

        if (!found) {
            cout << "  No overlapping files detected.\n";
        }
    }
};