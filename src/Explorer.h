#ifndef explorer_h
#define explorer_h

#include <string>
#include "DynamicArray.h"
#include "HashMap.h"

struct FsNode {
    std::string name;
    bool isFolder = false;
    FsNode* parent = nullptr;
    DynamicArray<FsNode*> children;      //Creation order, restored items go to the end
    unsigned long long fileId = 0;       //0 for folders
};

struct BinItem {
    int number = 0;                      //Never reused
    FsNode* node = nullptr;
    std::string originalParentPath;      //Path, not pointer: the parent may be freed by emptybin
    std::string originalName;
};

//What restore did, so the command can print the right message
struct RestoreResult {
    FsNode* node = nullptr;
    bool folderMissing = false;
    bool nameTaken = false;
    std::string oldName;
    std::string folderPath;
};

class Explorer {
public:
    Explorer();
    ~Explorer();
    Explorer(const Explorer&) = delete;
    Explorer& operator=(const Explorer&) = delete;

    FsNode* root;
    FsNode* cwd;

    //Missing -> nullptr; ".." above the root throws
    FsNode* resolve(const std::string& path) const;
    FsNode* childNamed(const FsNode* folder, const std::string& name) const;
    std::string absolutePath(const FsNode* node) const;
    std::string childPath(const FsNode* folder, const std::string& name) const;

    FsNode* addFolder(FsNode* parent, const std::string& name);
    FsNode* addFile(FsNode* parent, const std::string& name, unsigned long long fileId);

    int moveToBin(FsNode* node);
    int findBinItem(int number) const;
    int binSize() const;
    const BinItem& binItem(int index) const;
    RestoreResult restoreFromBin(int index);
    void emptyBin();

    //Every file node inside node (node itself if it is a file), depth first in creation order
    void collectFiles(FsNode* node, DynamicArray<FsNode*>& out) const;
    bool isAncestorOrSelf(const FsNode* ancestor, const FsNode* node) const;
    std::string breadcrumb(const std::string& docName) const;

private:
    FsNode* binNode;
    HashMap<std::string, FsNode*> pathTable;
    DynamicArray<BinItem> binItems;
    int nextBinNumber;

    FsNode* attachNew(FsNode* parent, const std::string& name, bool isFolder, unsigned long long fileId);
    void detach(FsNode* node);
    void addPaths(FsNode* node, const std::string& path);
    void removePaths(FsNode* node, const std::string& path);
    void freeSubtree(FsNode* node);
    std::string uniqueName(const FsNode* folder, const std::string& name) const;
};

#endif
