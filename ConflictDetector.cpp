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

        return conflictGraph[a].count(b) > 0;

    }
};