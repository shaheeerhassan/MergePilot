struct PullRequest {
    string id;
    string title;

    int priority;
    int estimatedTime;

    vector<string> files;
    vector<string> dependencies;

    string status;
};