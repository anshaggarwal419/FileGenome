
#include "BKTree.h"
#include <algorithm>

using namespace std;

// Calculate Hamming distance
unsigned int BKTree::hammingDistance(
    uint64_t hash1, uint64_t hash2) {

    uint64_t difference = hash1 ^ hash2;

    unsigned int count = 0;

    while (difference != 0) {

        difference =
            difference & (difference - 1);

        count++;
    }

    return count;
}

// Insert a new image hash
void BKTree::insert(
    uint64_t hash,
    size_t fileIndex,
    size_t &comparisons) {

    // Create root if tree is empty
    if (!root) {

        root = make_unique<Node>(hash, fileIndex);

        return;
    }

    Node *current = root.get();

    while (true) {

        unsigned int distance = hammingDistance(
            hash, current->hash
        );

        comparisons++;

        // Store multiple images with identical hashes
        if (distance == 0) {

            current->indices.push_back(fileIndex);

            return;
        }

        // Find child corresponding to distance
        map<unsigned int, unique_ptr<Node>>::iterator it =
            current->children.find(distance);

        // Create child if edge does not exist
        if (it == current->children.end()) {

            current->children[distance] =
                make_unique<Node>(hash, fileIndex);

            return;
        }

        // Move to existing child
        current = it->second.get();
    }
}

// Search for all hashes within threshold
vector<BKMatch> BKTree::search(
    uint64_t hash,
    unsigned int threshold,
    size_t &comparisons) const {

    vector<BKMatch> matches;

    if (!root)
        return matches;

    unsigned int radius = min(threshold, 64u);

    // Stack for iterative DFS
    vector<const Node *> pending;

    pending.push_back(root.get());

    while (!pending.empty()) {

        const Node *current = pending.back();

        pending.pop_back();

        unsigned int distance = hammingDistance(
            hash, current->hash
        );

        comparisons++;

        // Store matching images
        if (distance <= radius) {

            for (size_t index : current->indices) {

                matches.push_back({index, distance});
            }
        }

        // Calculate allowable child-edge range
        unsigned int lower =
            distance > radius ?
            distance - radius : 0;

        unsigned int upper =
            min(64u, distance + radius);

        // Explore only relevant children
        map<unsigned int,
            unique_ptr<Node>>::const_iterator it =
                current->children.lower_bound(lower);

        while (it != current->children.end() &&
               it->first <= upper) {

            pending.push_back(it->second.get());

            ++it;
        }
    }

    return matches;
}
