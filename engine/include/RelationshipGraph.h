
#ifndef RELATIONSHIPGRAPH_H
#define RELATIONSHIPGRAPH_H

#include "DuplicateFinder.h"
#include "ImageAnalyzer.h"

#include <vector>
#include <cstddef>
#include <optional>

// Supported relationship types
enum class RelationshipType {

    ExactDuplicate,

    SimilarImage
};

// Represent an edge between two files
struct RelationshipEdge {

    std::size_t from;

    std::size_t to;

    RelationshipType type;

    std::optional<unsigned int> distance;
};

// Complete relationship graph report
struct GraphReport {

    std::vector<RelationshipEdge> edges;

    std::vector<std::vector<std::size_t>> families;

    std::size_t exactEdges = 0;

    std::size_t similarEdges = 0;

    std::size_t isolatedFiles = 0;

    std::size_t omittedSimilarityPairs = 0;
};

GraphReport buildRelationshipGraph(
    std::size_t fileCount,
    const DuplicateReport &duplicates,
    const ImageReport &images
);

#endif
