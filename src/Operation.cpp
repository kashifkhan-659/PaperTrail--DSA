#include "Operation.h"

Op makeInsert(unsigned long long lineId, unsigned long long anchorId, const std::string& text,
              const std::string& author) {
    Op op;
    op.type = OpType::insertLine;
    op.lineId = lineId;
    op.anchorId = anchorId;
    op.newText = text;
    op.author = author;
    return op;
}

Op makeDelete(unsigned long long lineId, unsigned long long prevId, const std::string& oldText,
              const std::string& oldAuthor, const std::string& author) {
    Op op;
    op.type = OpType::deleteLine;
    op.lineId = lineId;
    op.anchorId = prevId;
    op.oldText = oldText;
    op.oldAuthor = oldAuthor;
    op.author = author;
    return op;
}

Op makeEdit(unsigned long long lineId, const std::string& oldText, const std::string& newText,
            const std::string& oldAuthor, const std::string& author) {
    Op op;
    op.type = OpType::editLine;
    op.lineId = lineId;
    op.oldText = oldText;
    op.newText = newText;
    op.oldAuthor = oldAuthor;
    op.author = author;
    return op;
}

Op inverseOf(const Op& op) {
    if (op.type == OpType::insertLine)
        return makeDelete(op.lineId, op.anchorId, op.newText, op.author, op.author);
    if (op.type == OpType::deleteLine)
        return makeInsert(op.lineId, op.anchorId, op.oldText, op.oldAuthor);
    return makeEdit(op.lineId, op.newText, op.oldText, op.author, op.oldAuthor);
}

std::string opTypeName(OpType type) {
    if (type == OpType::insertLine)
        return "InsertLine";
    if (type == OpType::deleteLine)
        return "DeleteLine";
    return "EditLine";
}

std::string describeOp(const Op& op) {
    return opTypeName(op.type) + "(L" + std::to_string(op.lineId) + ")";
}
