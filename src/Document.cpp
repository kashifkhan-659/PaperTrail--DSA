#include "Document.h"

Document::Document(unsigned long long id, FsNode* fileNode, long long createdAt)
    : fileId(id), node(fileNode), starred(false), lastModified(createdAt), inBin(false) {}

std::string Document::name() const {
    return node->name;
}

int Document::lineCount() const {
    return 0;
}

long long Document::sizeBytes() const {
    return 0;
}
