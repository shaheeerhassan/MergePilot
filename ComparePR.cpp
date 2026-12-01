struct ComparePR {

    bool operator()(const PullRequest& a,
                    const PullRequest& b) const {

        if (a.priority != b.priority) {
            return a.priority < b.priority;
        }

        if (a.estimatedTime != b.estimatedTime) {
            return a.estimatedTime > b.estimatedTime;
        }

        return a.id > b.id;
    }
};