#include "Explorer.h"
#include "CommandError.h"

const int breadcrumbWidth = 40;
const char* const restoredTag = "_restored";

Explorer::Explorer() : root(new FsNode), cwd(nullptr), binNode(new FsNode), nextBinNumber(1) {
    root->name = "root";
    root->isFolder = true;
    binNode->name = "Recycle Bin";
    binNode->isFolder = true;
    cwd = root;
    pathTable.put("/", root);
}

Explorer::~Explorer() {
    freeSubtree(root);
    freeSubtree(binNode);
}

FsNode* Explorer::resolve(const std::string& path) const {
    FsNode* node = cwd;
    std::string nodePath = absolutePath(cwd);
    if (!path.empty() && path[0] == '/')
    {
        node = root;
        nodePath = "/";
    }
    int length = (int)path.size();
    int start = 0;
    while (start <= length)
    {
        int end = start;
        while (end < length && path[end] != '/')
            end++;
        std::string segment = path.substr(start, end - start);
        start = end + 1;
        //Empty segments come from "//" or a leading or trailing slash
        if (segment.empty())
            continue;
        if (!node->isFolder)
            return nullptr;
        if (segment == "..")
        {
            if (node == root)
                throw CommandError("already at the root");
            node = node->parent;
            nodePath = absolutePath(node);
        }
        else
        {
            nodePath = nodePath == "/" ? "/" + segment : nodePath + "/" + segment;
            FsNode* const* found = pathTable.find(nodePath);
            if (found == nullptr)
                return nullptr;
            node = *found;
        }
    }
    return node;
}

FsNode* Explorer::childNamed(const FsNode* folder, const std::string& name) const {
    FsNode* const* found = pathTable.find(childPath(folder, name));
    if (found == nullptr)
        return nullptr;
    return *found;
}

std::string Explorer::absolutePath(const FsNode* node) const {
    if (node == root)
        return "/";
    std::string path;
    while (node != root && node != nullptr)
    {
        path = "/" + node->name + path;
        node = node->parent;
    }
    return path;
}

std::string Explorer::childPath(const FsNode* folder, const std::string& name) const {
    if (folder == root)
        return "/" + name;
    return absolutePath(folder) + "/" + name;
}

FsNode* Explorer::addFolder(FsNode* parent, const std::string& name) {
    return attachNew(parent, name, true, 0);
}

FsNode* Explorer::addFile(FsNode* parent, const std::string& name, unsigned long long fileId) {
    return attachNew(parent, name, false, fileId);
}

FsNode* Explorer::attachNew(FsNode* parent, const std::string& name, bool isFolder, unsigned long long fileId) {
    FsNode* node = new FsNode;
    node->name = name;
    node->isFolder = isFolder;
    node->parent = parent;
    node->fileId = fileId;
    parent->children.push(node);
    pathTable.put(childPath(parent, name), node);
    return node;
}

void Explorer::detach(FsNode* node) {
    DynamicArray<FsNode*>& siblings = node->parent->children;
    for (int i = 0; i < siblings.size(); i++)
    {
        if (siblings.get(i) == node)
        {
            siblings.removeAt(i);
            break;
        }
    }
    node->parent = nullptr;
}

void Explorer::addPaths(FsNode* node, const std::string& path) {
    pathTable.put(path, node);
    for (int i = 0; i < node->children.size(); i++)
        addPaths(node->children.get(i), path + "/" + node->children.get(i)->name);
}

void Explorer::removePaths(FsNode* node, const std::string& path) {
    pathTable.remove(path);
    for (int i = 0; i < node->children.size(); i++)
        removePaths(node->children.get(i), path + "/" + node->children.get(i)->name);
}

int Explorer::moveToBin(FsNode* node) {
    BinItem item;
    item.number = nextBinNumber++;
    item.node = node;
    item.originalParentPath = absolutePath(node->parent);
    item.originalName = node->name;
    removePaths(node, absolutePath(node));
    detach(node);
    node->parent = binNode;
    binNode->children.push(node);
    binItems.push(item);
    return item.number;
}

int Explorer::findBinItem(int number) const {
    for (int i = 0; i < binItems.size(); i++)
    {
        if (binItems.get(i).number == number)
            return i;
    }
    return -1;
}

int Explorer::binSize() const {
    return binItems.size();
}

const BinItem& Explorer::binItem(int index) const {
    return binItems.get(index);
}

std::string Explorer::uniqueName(const FsNode* folder, const std::string& name) const {
    std::string candidate = name;
    while (childNamed(folder, candidate) != nullptr)
    {
        int dot = -1;
        for (int i = (int)candidate.size() - 1; i >= 0 && dot < 0; i--)
        {
            if (candidate[i] == '.')
                dot = i;
        }
        if (dot < 0)
            candidate += restoredTag;
        else
            candidate = candidate.substr(0, dot) + restoredTag + candidate.substr(dot);
    }
    return candidate;
}

RestoreResult Explorer::restoreFromBin(int index) {
    BinItem item = binItems.get(index);
    RestoreResult result;
    result.node = item.node;
    result.oldName = item.originalName;
    result.folderPath = item.originalParentPath;

    FsNode* const* found = pathTable.find(item.originalParentPath);
    FsNode* parent = root;
    if (found != nullptr && (*found)->isFolder)
        parent = *found;
    else
        result.folderMissing = true;

    std::string name = uniqueName(parent, item.originalName);
    result.nameTaken = name != item.originalName;

    detach(item.node);
    item.node->name = name;
    item.node->parent = parent;
    parent->children.push(item.node);
    addPaths(item.node, childPath(parent, name));
    binItems.removeAt(index);
    return result;
}

void Explorer::emptyBin() {
    for (int i = 0; i < binNode->children.size(); i++)
        freeSubtree(binNode->children.get(i));
    binNode->children.clear();
    binItems.clear();
}

void Explorer::freeSubtree(FsNode* node) {
    for (int i = 0; i < node->children.size(); i++)
        freeSubtree(node->children.get(i));
    delete node;
}

void Explorer::collectFiles(FsNode* node, DynamicArray<FsNode*>& out) const {
    if (!node->isFolder)
    {
        out.push(node);
        return;
    }
    for (int i = 0; i < node->children.size(); i++)
        collectFiles(node->children.get(i), out);
}

bool Explorer::isAncestorOrSelf(const FsNode* ancestor, const FsNode* node) const {
    while (node != nullptr)
    {
        if (node == ancestor)
            return true;
        node = node->parent;
    }
    return false;
}

std::string Explorer::breadcrumb(const std::string& docName) const {
    DynamicArray<std::string> segments;
    for (const FsNode* node = cwd; node != nullptr; node = node->parent)
        segments.push(node->name);
    //Collected from cwd upwards, so the root is last
    DynamicArray<std::string> ordered;
    for (int i = segments.size() - 1; i >= 0; i--)
        ordered.push(segments.get(i));
    if (!docName.empty())
        ordered.push(docName);

    std::string full = ordered.get(0);
    for (int i = 1; i < ordered.size(); i++)
        full += " > " + ordered.get(i);
    if ((int)full.size() <= breadcrumbWidth)
        return full;

    std::string head = "root > ... > ";
    std::string tail = ordered.back();
    for (int i = ordered.size() - 2; i >= 1; i--)
    {
        std::string longer = ordered.get(i) + " > " + tail;
        if ((int)(head.size() + longer.size()) > breadcrumbWidth)
            break;
        tail = longer;
    }
    return head + tail;
}
