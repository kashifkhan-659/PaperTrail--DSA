#ifndef bplustree_h
#define bplustree_h

#include <string>
#include "DynamicArray.h"
#include "HashMap.h"

const int defaultBplusOrder = 4;
const int fuzzBplusOrder = 3;

struct Posting {
    unsigned long long fileId = 0;
    unsigned long long lineId = 0;
};

struct BPlusNode {
    bool isLeaf = true;
    int keyCount = 0;
    std::string* keys = nullptr;                 //Capacity order (one spare slot for overflow before a split)
    BPlusNode** children = nullptr;              //Internal: capacity order + 1
    DynamicArray<Posting>** postings = nullptr;  //Leaf: one sorted list per key
    BPlusNode* next = nullptr;                   //Leaf link, left to right
};

//Inverted index: token -> postings sorted by (FileID, LineID).
//Every separator keys[i] of an internal node equals the smallest key under children[i + 1].
class BPlusTree {
public:
    BPlusTree(int order);
    ~BPlusTree();
    BPlusTree(const BPlusTree&) = delete;
    BPlusTree& operator=(const BPlusTree&) = delete;

    void addPosting(const std::string& token, unsigned long long fileId, unsigned long long lineId);
    void removePosting(const std::string& token, unsigned long long fileId, unsigned long long lineId);
    //Gives nullptr when the token has no postings
    const DynamicArray<Posting>* find(const std::string& token) const;
    //Replaces out with the postings of every key starting with prefix, sorted, no duplicates
    void prefixScan(const std::string& prefix, DynamicArray<Posting>& out) const;
    void purgeFiles(const HashSet<unsigned long long>& ids);

    //True when the structure is fine; otherwise name and detail say what is wrong
    bool check(std::string& name, std::string& detail) const;
    //One line per level, nodes as [key key], for tests
    std::string dump() const;
    //The checker walks the leaves from here
    BPlusNode* rootNode() const;

private:
    int order;
    BPlusNode* root;

    BPlusNode* makeNode(bool isLeaf) const;
    void freeNode(BPlusNode* node) const;
    void freeSubtree(BPlusNode* node);
    BPlusNode* leafFor(const std::string& token) const;
    BPlusNode* insertInto(BPlusNode* node, const std::string& token, const Posting& posting, std::string& upKey);
    BPlusNode* splitLeaf(BPlusNode* leaf, std::string& upKey);
    BPlusNode* splitInternal(BPlusNode* node, std::string& upKey);
    void removeKey(const std::string& token);
    void removeFrom(BPlusNode* node, const std::string& token);
    void repairChild(BPlusNode* parent, int index);
    void repairLeaf(BPlusNode* parent, int index);
    void repairInternal(BPlusNode* parent, int index);
    void removeFromParent(BPlusNode* parent, int keyIndex);
    void fixSeparator(const std::string& token);
    bool checkNode(const BPlusNode* node, int depth, const std::string* low, const std::string* high, int& leafDepth,
                   DynamicArray<const BPlusNode*>& leaves, std::string& name, std::string& detail) const;
};

#endif
