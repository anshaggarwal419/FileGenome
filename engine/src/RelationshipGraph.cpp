
#include "RelationshipGraph.h"

#include <queue>

using namespace std;

// Add an undirected relationship edge
static void addEdge(
    GraphReport &report,
    vector<vector<size_t>> &adj,
    size_t a,
    size_t b,
    RelationshipType type,
    optional<unsigned int> distance) {

    // Check valid file indices
    if (a >= adj.size() ||
        b >= adj.size() ||
        a == b) {

        return;
    }

    // Store relationship details
    report.edges.push_back({
        a, b, type, distance
    });

    // Undirected adjacency list
    adj[a].push_back(b);

    adj[b].push_back(a);

    if (type == RelationshipType::ExactDuplicate) {

        report.exactEdges++;
    }
    else {

        report.similarEdges++;
    }
}

// Build file relationship graph
GraphReport buildRelationshipGraph(
    size_t fileCount,
    const DuplicateReport &duplicates,
    const ImageReport &images) {

    GraphReport report;

    // Create adjacency list
    vector<vector<size_t>> adj(fileCount);

    // Stage 1: Add exact duplicate relationships
    for (const DuplicateGroup &group :
         duplicates.groups) {

        if (group.fileIndices.size() < 2)
            continue;

        size_t representative =
            group.fileIndices[0];

        // Star representation
        for (size_t i = 1;
             i < group.fileIndices.size(); i++) {

            addEdge(
                report,
                adj,
                representative,
                group.fileIndices[i],
                RelationshipType::ExactDuplicate,
                nullopt
            );
        }
    }

    // Stage 2: Add similar image relationships
    for (const SimilarImagePair &pair : images.pairs) {

        addEdge(
            report,
            adj,
            pair.firstIndex,
            pair.secondIndex,
            RelationshipType::SimilarImage,
            pair.distance
        );
    }

    // Record similarity relationships omitted earlier
    if (images.totalMatches > images.pairs.size()) {

        report.omittedSimilarityPairs =
            images.totalMatches - images.pairs.size();
    }

    // Stage 3: Find connected components using BFS
    vector<bool> visited(fileCount, false);

    for (size_t start = 0;
         start < fileCount; start++) {

        if (visited[start])
            continue;

        visited[start] = true;

        // File has no recorded relationship
        if (adj[start].empty()) {

            report.isolatedFiles++;

            continue;
        }

        queue<size_t> q;

        vector<size_t> family;

        q.push(start);

        while (!q.empty()) {

            size_t node = q.front();

            q.pop();

            family.push_back(node);

            for (size_t neighbor : adj[node]) {

                if (!visited[neighbor]) {

                    visited[neighbor] = true;

                    q.push(neighbor);
                }
            }
        }

        report.families.push_back(family);
    }

    return report;
}
