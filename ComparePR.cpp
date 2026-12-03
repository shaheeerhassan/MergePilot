struct ComparePR {
private:
    static long long extractNumericId(const string& id) {
        size_t i = 0;
        while (i < id.size() && !isdigit((unsigned char)id[i])) {
            i++;
        }
        if (i == id.size()) return -1;
        return stoll(id.substr(i));
    }

public:
    bool operator()(const PullRequest& a,
                    const PullRequest& b) const {
        // Fewer changed files first (smaller, lower-risk PRs merge earlier)
        if (a.files.size() != b.files.size()) {
            return a.files.size() > b.files.size();
        }

        // Tie-breaker: older PR (smaller PR number) first
        long long numA = extractNumericId(a.id);
        long long numB = extractNumericId(b.id);
        if (numA != -1 && numB != -1 && numA != numB) {
            return numA > numB;
        }

        return a.id > b.id;
    }
};
