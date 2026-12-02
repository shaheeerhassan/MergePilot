class MergeScheduler {

private:

    vector<PullRequest>& pullRequests;

    DependencyGraph& dependencyGraph;

    ConflictDetector& conflictDetector;

    vector<int> mergeOrder;

public:

    MergeScheduler(
        vector<PullRequest>& prs,
        DependencyGraph& dg,
        ConflictDetector& cd
    )
        : pullRequests(prs),
          dependencyGraph(dg),
          conflictDetector(cd) {}


    vector<int> schedule() {

        mergeOrder.clear();

        // Get graph information

        vector<vector<int>> adj =
            dependencyGraph.getAdjacencyList();

        vector<int> indegree =
            dependencyGraph.getIndegree();

        // Create priority queue

        priority_queue<
            PullRequest,
            vector<PullRequest>,
            ComparePR
        > readyQueue;

        // Track PR indices separately

        unordered_map<string, int> idToIndex;

        for (int i = 0; i < pullRequests.size(); i++) {

            idToIndex[pullRequests[i].id] = i;

        }

        // Insert all initially ready PRs

        for (int i = 0; i < indegree.size(); i++) {

            if (indegree[i] == 0) {

                readyQueue.push(pullRequests[i]);

            }
        }

        // Process ready PRs

        while (!readyQueue.empty()) {

            PullRequest current = readyQueue.top();

            readyQueue.pop();

            int currentIndex = idToIndex[current.id];

            // Add to merge order

            mergeOrder.push_back(currentIndex);

            // Process dependent PRs

            for (int neighbor : adj[currentIndex]) {

                indegree[neighbor]--;

                if (indegree[neighbor] == 0) {

                    readyQueue.push(
                        pullRequests[neighbor]
                    );

                }
            }
        }

        // Cycle detection

        if (mergeOrder.size() != pullRequests.size()) {

            cout << "Error: Circular dependencies detected!"
                 << endl;

            mergeOrder.clear();

        }

        return mergeOrder;
    }


    void displaySchedule() {

        if (mergeOrder.empty()) {

            cout << "No valid schedule available." << endl;

            return;
        }

        cout << "\n===== MERGE SCHEDULE =====\n";

        for (int i = 0; i < mergeOrder.size(); i++) {

            int index = mergeOrder[i];

            cout << i + 1 << ". "
                 << pullRequests[index].id
                 << " - "
                 << pullRequests[index].title
                 << endl;
        }
    }
};