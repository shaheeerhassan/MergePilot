struct PullRequest {
    string id;
    string title;

    vector<string> files;
    vector<string> dependencies;

    string status;
};
