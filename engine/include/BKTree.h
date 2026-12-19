
#ifndef BKTREE_H
#define BKTREE_H

#include <cstdint>
#include <cstddef>
#include <vector>
#include <map>
#include <memory>

// Similarity search result
struct BKMatch {

    std::size_t fileIndex;

    unsigned int distance;
};

class BKTree {

private:

    struct Node {

        std::uint64_t hash;

        std::vector<std::size_t> indices;

        std::map<
            unsigned int,
            std::unique_ptr<Node>
        > children;

        Node(std::uint64_t value, std::size_t index)
            : hash(value), indices{index} {}
    };

    std::unique_ptr<Node> root;

    static unsigned int hammingDistance(
        std::uint64_t hash1,
        std::uint64_t hash2
    );

public:

    void insert(
        std::uint64_t hash,
        std::size_t fileIndex,
        std::size_t &comparisons
    );

    std::vector<BKMatch> search(
        std::uint64_t hash,
        unsigned int threshold,
        std::size_t &comparisons
    ) const;
};

#endif
