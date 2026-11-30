#include "BPlusTree.h"
#include "Sort.h"

static int comparePostings(const Posting& a, const Posting& b) {
    if (a.fileId != b.fileId)
        return a.fileId < b.fileId ? -1 : 1;
    if (a.lineId != b.lineId)
        return a.lineId < b.lineId ? -1 : 1;
    return 0;
}

//First index whose posting is not smaller than the one given
static int postingPosition(const DynamicArray<Posting>& list, const Posting& posting) {
    int low = 0;
    int high = list.size();
    while (low < high)
    {
        int middle = low + (high - low) / 2;
        if (comparePostings(list.get(middle), posting) < 0)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

//Keys equal to the token sit at the start of the right subtree, so equal goes right
static int childIndex(const BPlusNode* node, const std::string& token) {
    int index = 0;
    while (index < node->keyCount && node->keys[index] <= token)
        index++;
    return index;
}

static const std::string& leftmostKey(const BPlusNode* node) {
    while (!node->isLeaf)
        node = node->children[0];
    return node->keys[0];
}

static int keyPosition(const BPlusNode* leaf, const std::string& token) {
    int position = 0;
    while (position < leaf->keyCount && leaf->keys[position] != token)
        position++;
    return position;
}

static std::string nodeText(const BPlusNode* node) {
    std::string text = "[";
    for (int i = 0; i < node->keyCount; i++)
    {
        if (i > 0)
            text += " ";
        text += node->keys[i];
    }
    return text + "]";
}

BPlusTree::BPlusTree(int order) : order(order), root(nullptr) {
    root = makeNode(true);
}

BPlusTree::~BPlusTree() {
    freeSubtree(root);
}

BPlusNode* BPlusTree::makeNode(bool isLeaf) const {
    BPlusNode* node = new BPlusNode();
    node->isLeaf = isLeaf;
    node->keys = new std::string[order];
    if (isLeaf)
        node->postings = new DynamicArray<Posting>*[order]();
    else
        node->children = new BPlusNode*[order + 1]();
    return node;
}

//Frees the node only; its lists and children have been moved elsewhere or freed already
void BPlusTree::freeNode(BPlusNode* node) const {
    delete[] node->keys;
    delete[] node->children;
    delete[] node->postings;
    delete node;
}

void BPlusTree::freeSubtree(BPlusNode* node) {
    if (node->isLeaf)
    {
        for (int i = 0; i < node->keyCount; i++)
            delete node->postings[i];
    }
    else
    {
        for (int i = 0; i <= node->keyCount; i++)
            freeSubtree(node->children[i]);
    }
    freeNode(node);
}

BPlusNode* BPlusTree::leafFor(const std::string& token) const {
    BPlusNode* node = root;
    while (!node->isLeaf)
        node = node->children[childIndex(node, token)];
    return node;
}

void BPlusTree::addPosting(const std::string& token, unsigned long long fileId, unsigned long long lineId) {
    Posting posting;
    posting.fileId = fileId;
    posting.lineId = lineId;
    std::string upKey;
    BPlusNode* sibling = insertInto(root, token, posting, upKey);
    if (sibling == nullptr)
        return;
    //The root split, so the tree grows one level
    BPlusNode* newRoot = makeNode(false);
    newRoot->keys[0] = upKey;
    newRoot->children[0] = root;
    newRoot->children[1] = sibling;
    newRoot->keyCount = 1;
    root = newRoot;
}

//Gives the new right sibling when the node split, and the key that goes up in upKey
BPlusNode* BPlusTree::insertInto(BPlusNode* node, const std::string& token, const Posting& posting,
                                 std::string& upKey) {
    if (!node->isLeaf)
    {
        int index = childIndex(node, token);
        std::string childKey;
        BPlusNode* sibling = insertInto(node->children[index], token, posting, childKey);
        if (sibling == nullptr)
            return nullptr;
        for (int i = node->keyCount; i > index; i--)
        {
            node->keys[i].swap(node->keys[i - 1]);
            node->children[i + 1] = node->children[i];
        }
        node->keys[index] = childKey;
        node->children[index + 1] = sibling;
        node->keyCount++;
        if (node->keyCount < order)
            return nullptr;
        return splitInternal(node, upKey);
    }

    int position = 0;
    while (position < node->keyCount && node->keys[position] < token)
        position++;
    if (position < node->keyCount && node->keys[position] == token)
    {
        DynamicArray<Posting>* list = node->postings[position];
        int spot = postingPosition(*list, posting);
        if (spot == list->size() || comparePostings(list->get(spot), posting) != 0)
            list->insertAt(spot, posting);
        return nullptr;
    }
    for (int i = node->keyCount; i > position; i--)
    {
        node->keys[i].swap(node->keys[i - 1]);
        node->postings[i] = node->postings[i - 1];
    }
    node->keys[position] = token;
    node->postings[position] = new DynamicArray<Posting>();
    node->postings[position]->push(posting);
    node->keyCount++;
    if (node->keyCount < order)
        return nullptr;
    return splitLeaf(node, upKey);
}

//Left keeps half (rounded down), the first key of the new right leaf is copied up
BPlusNode* BPlusTree::splitLeaf(BPlusNode* leaf, std::string& upKey) {
    BPlusNode* right = makeNode(true);
    int keep = leaf->keyCount / 2;
    for (int i = keep; i < leaf->keyCount; i++)
    {
        right->keys[i - keep].swap(leaf->keys[i]);
        right->postings[i - keep] = leaf->postings[i];
        leaf->postings[i] = nullptr;
    }
    right->keyCount = leaf->keyCount - keep;
    leaf->keyCount = keep;
    right->next = leaf->next;
    leaf->next = right;
    upKey = right->keys[0];
    return right;
}

//The middle key moves up and stays in neither half
BPlusNode* BPlusTree::splitInternal(BPlusNode* node, std::string& upKey) {
    BPlusNode* right = makeNode(false);
    int middle = node->keyCount / 2;
    upKey.swap(node->keys[middle]);
    for (int i = middle + 1; i < node->keyCount; i++)
        right->keys[i - middle - 1].swap(node->keys[i]);
    for (int i = middle + 1; i <= node->keyCount; i++)
    {
        right->children[i - middle - 1] = node->children[i];
        node->children[i] = nullptr;
    }
    right->keyCount = node->keyCount - middle - 1;
    node->keyCount = middle;
    return right;
}

const DynamicArray<Posting>* BPlusTree::find(const std::string& token) const {
    BPlusNode* leaf = leafFor(token);
    int position = keyPosition(leaf, token);
    if (position == leaf->keyCount)
        return nullptr;
    return leaf->postings[position];
}

void BPlusTree::prefixScan(const std::string& prefix, DynamicArray<Posting>& out) const {
    out.clear();
    BPlusNode* leaf = leafFor(prefix);
    int position = 0;
    while (position < leaf->keyCount && leaf->keys[position] < prefix)
        position++;
    //Matching keys are next to each other, so walk the leaf links until one does not match
    bool done = false;
    while (leaf != nullptr && !done)
    {
        if (position == leaf->keyCount)
        {
            leaf = leaf->next;
            position = 0;
        }
        else if (leaf->keys[position].compare(0, prefix.size(), prefix) == 0)
        {
            const DynamicArray<Posting>* list = leaf->postings[position];
            for (int i = 0; i < list->size(); i++)
                out.push(list->get(i));
            position++;
        }
        else
            done = true;
    }
    stableSort(out, comparePostings, false);
    int kept = 0;
    for (int i = 0; i < out.size(); i++)
    {
        if (kept == 0 || comparePostings(out.get(kept - 1), out.get(i)) != 0)
            out.set(kept++, out.get(i));
    }
    while (out.size() > kept)
        out.pop();
}

void BPlusTree::removePosting(const std::string& token, unsigned long long fileId, unsigned long long lineId) {
    BPlusNode* leaf = leafFor(token);
    int position = keyPosition(leaf, token);
    if (position == leaf->keyCount)
        return;
    Posting posting;
    posting.fileId = fileId;
    posting.lineId = lineId;
    DynamicArray<Posting>* list = leaf->postings[position];
    int spot = postingPosition(*list, posting);
    if (spot == list->size() || comparePostings(list->get(spot), posting) != 0)
        return;
    list->removeAt(spot);
    if (list->size() == 0)
        removeKey(token);
}

void BPlusTree::purgeFiles(const HashSet<unsigned long long>& ids) {
    BPlusNode* leaf = root;
    while (!leaf->isLeaf)
        leaf = leaf->children[0];
    //Keys are removed after the scan, because removing them changes the leaves being walked
    DynamicArray<std::string> emptied;
    while (leaf != nullptr)
    {
        for (int i = 0; i < leaf->keyCount; i++)
        {
            DynamicArray<Posting>* list = leaf->postings[i];
            int kept = 0;
            for (int j = 0; j < list->size(); j++)
            {
                if (!ids.contains(list->get(j).fileId))
                    list->set(kept++, list->get(j));
            }
            while (list->size() > kept)
                list->pop();
            if (kept == 0)
                emptied.push(leaf->keys[i]);
        }
        leaf = leaf->next;
    }
    for (int i = 0; i < emptied.size(); i++)
        removeKey(emptied.get(i));
}

void BPlusTree::removeKey(const std::string& token) {
    removeFrom(root, token);
    if (!root->isLeaf && root->keyCount == 0)
    {
        BPlusNode* oldRoot = root;
        root = root->children[0];
        freeNode(oldRoot);
    }
    fixSeparator(token);
}

void BPlusTree::removeFrom(BPlusNode* node, const std::string& token) {
    if (!node->isLeaf)
    {
        int index = childIndex(node, token);
        removeFrom(node->children[index], token);
        repairChild(node, index);
        return;
    }
    int position = keyPosition(node, token);
    if (position == node->keyCount)
        return;
    delete node->postings[position];
    for (int i = position; i < node->keyCount - 1; i++)
    {
        node->keys[i].swap(node->keys[i + 1]);
        node->postings[i] = node->postings[i + 1];
    }
    node->keyCount--;
    node->keys[node->keyCount].clear();
    node->postings[node->keyCount] = nullptr;
}

void BPlusTree::repairChild(BPlusNode* parent, int index) {
    BPlusNode* child = parent->children[index];
    if (child->isLeaf && child->keyCount < order / 2)
        repairLeaf(parent, index);
    else if (!child->isLeaf && child->keyCount + 1 < (order + 1) / 2)
        repairInternal(parent, index);
}

//Borrow from the left, borrow from the right, merge with the left, merge with the right
void BPlusTree::repairLeaf(BPlusNode* parent, int index) {
    BPlusNode* child = parent->children[index];
    BPlusNode* left = index > 0 ? parent->children[index - 1] : nullptr;
    BPlusNode* right = index < parent->keyCount ? parent->children[index + 1] : nullptr;
    int minimum = order / 2;
    if (left != nullptr && left->keyCount > minimum)
    {
        for (int i = child->keyCount; i > 0; i--)
        {
            child->keys[i].swap(child->keys[i - 1]);
            child->postings[i] = child->postings[i - 1];
        }
        left->keyCount--;
        child->keys[0].swap(left->keys[left->keyCount]);
        child->postings[0] = left->postings[left->keyCount];
        left->postings[left->keyCount] = nullptr;
        child->keyCount++;
        parent->keys[index - 1] = child->keys[0];
    }
    else if (right != nullptr && right->keyCount > minimum)
    {
        child->keys[child->keyCount].swap(right->keys[0]);
        child->postings[child->keyCount] = right->postings[0];
        child->keyCount++;
        for (int i = 0; i < right->keyCount - 1; i++)
        {
            right->keys[i].swap(right->keys[i + 1]);
            right->postings[i] = right->postings[i + 1];
        }
        right->keyCount--;
        right->postings[right->keyCount] = nullptr;
        parent->keys[index] = right->keys[0];
    }
    else if (left != nullptr)
    {
        for (int i = 0; i < child->keyCount; i++)
        {
            left->keys[left->keyCount + i].swap(child->keys[i]);
            left->postings[left->keyCount + i] = child->postings[i];
        }
        left->keyCount += child->keyCount;
        left->next = child->next;
        removeFromParent(parent, index - 1);
        freeNode(child);
    }
    else
    {
        for (int i = 0; i < right->keyCount; i++)
        {
            child->keys[child->keyCount + i].swap(right->keys[i]);
            child->postings[child->keyCount + i] = right->postings[i];
        }
        child->keyCount += right->keyCount;
        child->next = right->next;
        removeFromParent(parent, index);
        freeNode(right);
    }
}

//Same order as for leaves; borrowing rotates a child through the parent, merging pulls the separator down
void BPlusTree::repairInternal(BPlusNode* parent, int index) {
    BPlusNode* child = parent->children[index];
    BPlusNode* left = index > 0 ? parent->children[index - 1] : nullptr;
    BPlusNode* right = index < parent->keyCount ? parent->children[index + 1] : nullptr;
    int minimum = (order + 1) / 2;
    if (left != nullptr && left->keyCount + 1 > minimum)
    {
        for (int i = child->keyCount; i > 0; i--)
            child->keys[i].swap(child->keys[i - 1]);
        for (int i = child->keyCount + 1; i > 0; i--)
            child->children[i] = child->children[i - 1];
        child->keys[0].swap(parent->keys[index - 1]);
        child->children[0] = left->children[left->keyCount];
        left->children[left->keyCount] = nullptr;
        child->keyCount++;
        left->keyCount--;
        parent->keys[index - 1].swap(left->keys[left->keyCount]);
    }
    else if (right != nullptr && right->keyCount + 1 > minimum)
    {
        child->keys[child->keyCount].swap(parent->keys[index]);
        child->children[child->keyCount + 1] = right->children[0];
        child->keyCount++;
        parent->keys[index].swap(right->keys[0]);
        for (int i = 0; i < right->keyCount - 1; i++)
            right->keys[i].swap(right->keys[i + 1]);
        for (int i = 0; i < right->keyCount; i++)
            right->children[i] = right->children[i + 1];
        right->children[right->keyCount] = nullptr;
        right->keyCount--;
    }
    else if (left != nullptr)
    {
        int base = left->keyCount;
        left->keys[base].swap(parent->keys[index - 1]);
        for (int i = 0; i < child->keyCount; i++)
            left->keys[base + 1 + i].swap(child->keys[i]);
        for (int i = 0; i <= child->keyCount; i++)
            left->children[base + 1 + i] = child->children[i];
        left->keyCount = base + 1 + child->keyCount;
        removeFromParent(parent, index - 1);
        freeNode(child);
    }
    else
    {
        int base = child->keyCount;
        child->keys[base].swap(parent->keys[index]);
        for (int i = 0; i < right->keyCount; i++)
            child->keys[base + 1 + i].swap(right->keys[i]);
        for (int i = 0; i <= right->keyCount; i++)
            child->children[base + 1 + i] = right->children[i];
        child->keyCount = base + 1 + right->keyCount;
        removeFromParent(parent, index);
        freeNode(right);
    }
}

//Removes keys[keyIndex] and the child to its right
void BPlusTree::removeFromParent(BPlusNode* parent, int keyIndex) {
    for (int i = keyIndex; i < parent->keyCount - 1; i++)
    {
        parent->keys[i].swap(parent->keys[i + 1]);
        parent->children[i + 1] = parent->children[i + 2];
    }
    parent->keyCount--;
    parent->keys[parent->keyCount].clear();
    parent->children[parent->keyCount + 1] = nullptr;
}

//A removed key can still be a separator (at most one, on its own search path).
//It becomes the new smallest key of the subtree on its right.
void BPlusTree::fixSeparator(const std::string& token) {
    BPlusNode* node = root;
    while (!node->isLeaf)
    {
        for (int i = 0; i < node->keyCount; i++)
        {
            if (node->keys[i] == token)
            {
                node->keys[i] = leftmostKey(node->children[i + 1]);
                return;
            }
        }
        node = node->children[childIndex(node, token)];
    }
}

bool BPlusTree::check(std::string& name, std::string& detail) const {
    int leafDepth = -1;
    DynamicArray<const BPlusNode*> leaves;
    if (!checkNode(root, 0, nullptr, nullptr, leafDepth, leaves, name, detail))
        return false;
    const BPlusNode* leaf = root;
    while (!leaf->isLeaf)
        leaf = leaf->children[0];
    for (int i = 0; i < leaves.size(); i++)
    {
        if (leaf != leaves.get(i))
        {
            name = "bplus-links";
            detail = "leaf chain differs at leaf " + std::to_string(i + 1);
            return false;
        }
        leaf = leaf->next;
    }
    if (leaf != nullptr)
    {
        name = "bplus-links";
        detail = "leaf chain goes past the last leaf";
        return false;
    }
    return true;
}

//Every key under this node must be in [low, high); a null bound is open
bool BPlusTree::checkNode(const BPlusNode* node, int depth, const std::string* low, const std::string* high,
                          int& leafDepth, DynamicArray<const BPlusNode*>& leaves, std::string& name,
                          std::string& detail) const {
    for (int i = 0; i < node->keyCount; i++)
    {
        bool belowLow = low != nullptr && node->keys[i] < *low;
        bool aboveHigh = high != nullptr && node->keys[i] >= *high;
        if (belowLow || aboveHigh || (i > 0 && node->keys[i - 1] >= node->keys[i]))
        {
            name = "bplus-order";
            detail = "node " + nodeText(node) + ", key " + node->keys[i] + " out of order";
            return false;
        }
    }

    if (node->isLeaf)
    {
        if (node != root && (node->keyCount < order / 2 || node->keyCount > order - 1))
        {
            name = "bplus-fill";
            detail = "leaf " + nodeText(node) + ", " + std::to_string(node->keyCount) + " keys";
            return false;
        }
        if (leafDepth == -1)
            leafDepth = depth;
        if (depth != leafDepth)
        {
            name = "bplus-depth";
            detail = "leaf " + nodeText(node) + " at depth " + std::to_string(depth) + ", expected " +
                     std::to_string(leafDepth);
            return false;
        }
        for (int i = 0; i < node->keyCount; i++)
        {
            const DynamicArray<Posting>* list = node->postings[i];
            bool sorted = list != nullptr && list->size() > 0;
            for (int j = 1; sorted && j < list->size(); j++)
                sorted = comparePostings(list->get(j - 1), list->get(j)) < 0;
            if (!sorted)
            {
                name = "bplus-posting";
                detail = "token " + node->keys[i] + ", list empty, unsorted or with duplicates";
                return false;
            }
        }
        leaves.push(node);
        return true;
    }

    int minimum = node == root ? 2 : (order + 1) / 2;
    if (node->keyCount + 1 < minimum || node->keyCount + 1 > order)
    {
        name = "bplus-fill";
        detail = "node " + nodeText(node) + ", " + std::to_string(node->keyCount + 1) + " children";
        return false;
    }
    for (int i = 0; i <= node->keyCount; i++)
    {
        const std::string* childLow = i == 0 ? low : &node->keys[i - 1];
        const std::string* childHigh = i == node->keyCount ? high : &node->keys[i];
        if (!checkNode(node->children[i], depth + 1, childLow, childHigh, leafDepth, leaves, name, detail))
            return false;
    }
    for (int i = 0; i < node->keyCount; i++)
    {
        if (node->keys[i] != leftmostKey(node->children[i + 1]))
        {
            name = "bplus-separator";
            detail = "node " + nodeText(node) + ", separator " + node->keys[i] + " is not the smallest on its right";
            return false;
        }
    }
    return true;
}

BPlusNode* BPlusTree::rootNode() const {
    return root;
}

std::string BPlusTree::dump() const {
    std::string text;
    DynamicArray<const BPlusNode*> level;
    level.push(root);
    while (level.size() > 0)
    {
        DynamicArray<const BPlusNode*> below;
        for (int i = 0; i < level.size(); i++)
        {
            const BPlusNode* node = level.get(i);
            if (i > 0)
                text += " ";
            text += nodeText(node);
            if (!node->isLeaf)
            {
                for (int j = 0; j <= node->keyCount; j++)
                    below.push(node->children[j]);
            }
        }
        text += "\n";
        level = below;
    }
    return text;
}
