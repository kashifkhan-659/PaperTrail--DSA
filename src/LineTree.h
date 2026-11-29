#ifndef linetree_h
#define linetree_h

#include <string>
#include "HashMap.h"
#include "Operation.h"

struct LineNode {
    unsigned long long lineId = 0;
    std::string text;
    std::string author;
    LineNode* left = nullptr;
    LineNode* right = nullptr;
    LineNode* parent = nullptr;
    int height = 1;   //Leaf = 1
    int size = 1;     //Nodes in this subtree
};

//Order-statistic AVL tree with no keys: the in-order sequence is the line order
class LineTree {
public:
    LineTree();
    ~LineTree();
    LineTree(const LineTree&) = delete;
    LineTree& operator=(const LineTree&) = delete;

    //Anchor nullptr puts the new node first
    LineNode* insertAfter(LineNode* anchor, unsigned long long lineId, const std::string& text,
                          const std::string& author);
    //Relinks nodes and frees this one; every other node stays where it is in memory
    void erase(LineNode* node);

    //Line k counts from 1; gives nullptr when k is out of range
    LineNode* select(int k) const;
    int rank(const LineNode* node) const;

    LineNode* first() const;
    LineNode* last() const;
    static LineNode* next(LineNode* node);
    static LineNode* previous(LineNode* node);

    int size() const;
    LineNode* rootNode() const;

    void copyFrom(const LineTree& other);
    void clear();
    void swapWith(LineTree& other);

private:
    LineNode* root;

    static int heightOf(const LineNode* node);
    static int sizeOf(const LineNode* node);
    static void update(LineNode* node);
    static LineNode* leftmost(LineNode* node);
    static LineNode* rightmost(LineNode* node);
    static LineNode* copySubtree(const LineNode* node, LineNode* parent);
    static void freeSubtree(LineNode* node);

    void replaceChild(LineNode* parent, LineNode* oldChild, LineNode* newChild);
    LineNode* rotateLeft(LineNode* node);
    LineNode* rotateRight(LineNode* node);
    void rebalanceUp(LineNode* node);
};

//The tree plus a LineID -> node map, so a line is found in O(1) and numbered in O(log N)
class DocText {
public:
    DocText();
    DocText(const DocText&) = delete;
    DocText& operator=(const DocText&) = delete;

    //Gives nullptr when the line is not in this text
    LineNode* find(unsigned long long lineId) const;
    //Anchor 0 means the top; a non-zero anchor must be in the text and the new ID must not be
    LineNode* insertLine(unsigned long long lineId, unsigned long long anchorId, const std::string& text,
                         const std::string& author);
    void eraseLine(unsigned long long lineId);
    void editLine(unsigned long long lineId, const std::string& text, const std::string& author);

    void applyOp(const Op& op);
    void applyInverse(const Op& op);

    int lineCount() const;
    //0 when the line is not in this text
    int lineNumberOf(unsigned long long lineId) const;
    LineNode* nodeAt(int lineNumber) const;
    LineNode* first() const;
    LineNode* last() const;

    void copyFrom(const DocText& other);
    void swapWith(DocText& other);
    void clear();

    const LineTree& lineTree() const;
    const HashMap<unsigned long long, LineNode*>& lineMap() const;

private:
    LineTree tree;
    HashMap<unsigned long long, LineNode*> lines;
};

#endif
