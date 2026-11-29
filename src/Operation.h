#ifndef operation_h
#define operation_h

#include <string>

enum class OpType { insertLine, deleteLine, editLine };

struct Op {
    OpType type = OpType::insertLine;
    unsigned long long lineId = 0;
    unsigned long long anchorId = 0;   //InsertLine: anchor, DeleteLine: prevLineID, 0 means none or top
    std::string oldText;               //DeleteLine, EditLine
    std::string newText;               //InsertLine, EditLine
    std::string oldAuthor;             //DeleteLine, EditLine
    std::string author;                //Who made it (also kept on DeleteLine, only used by log)
};

Op makeInsert(unsigned long long lineId, unsigned long long anchorId, const std::string& text,
              const std::string& author);
Op makeDelete(unsigned long long lineId, unsigned long long prevId, const std::string& oldText,
              const std::string& oldAuthor, const std::string& author);
Op makeEdit(unsigned long long lineId, const std::string& oldText, const std::string& newText,
            const std::string& oldAuthor, const std::string& author);

//Insert and delete undo each other through the anchor / previous line, edit swaps old and new
Op inverseOf(const Op& op);

std::string opTypeName(OpType type);
std::string describeOp(const Op& op);

#endif
