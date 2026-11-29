#include "Document.h"

Document::Document(unsigned long long id, FsNode* fileNode, long long createdAt)
    : fileId(id), node(fileNode), head(nullptr), starred(false), lastModified(createdAt), inBin(false) {}

std::string Document::name() const {
    return node->name;
}

int Document::lineCount() const {
    return text.lineCount();
}

long long Document::sizeBytes() const {
    long long total = 0;
    for (LineNode* line = text.first(); line != nullptr; line = LineTree::next(line))
        total += (long long)line->text.size() + 1;
    return total;
}
