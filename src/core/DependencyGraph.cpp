class DependencyGraph {
private:
    vector<vector<int>> adj;
    vector<int> indegree;

public:
    DependencyGraph(int n) {
        adj.resize(n);
        indegree.resize(n, 0);
    }

    void addDependency(int prerequisite, int dependent) {
        if (prerequisite < 0 || dependent < 0 ||
            prerequisite >= (int)adj.size() ||
            dependent >= (int)adj.size()) {
            return;
        }

        // Prevent duplicate edges (avoids inflating indegree)
        for (int neighbor : adj[prerequisite]) {
            if (neighbor == dependent) {
                return;
            }
        }

        adj[prerequisite].push_back(dependent);
        indegree[dependent]++;
    }

    vector<int> topologicalSort() {

    queue<int> q;

    vector<int> in = indegree;
    vector<int> result;

    // Insert all zero-indegree vertices
    for (int i = 0; i < in.size(); i++) {
        if (in[i] == 0) {
            q.push(i);
        }
    }

    // Process queue
    while (!q.empty()) {

        int current = q.front();
        q.pop();

        result.push_back(current);

        // Step 3: Visit neighbors
        for (int neighbor : adj[current]) {

            in[neighbor]--;

            if (in[neighbor] == 0) {
                q.push(neighbor);
            }
        }
    }

    // Check for cycle
    if (result.size() != adj.size()) {
        cout << "Cycle detected!" << endl;
        return {};
    }

    return result;
}

    const vector<vector<int>>& getAdjacencyList() const {
        return adj;
    }

    const vector<int>& getIndegree() const {
        return indegree;
    }
};