#include "LineTree.h"

LineTree::LineTree() : root(nullptr) {}

LineTree::~LineTree() {
    clear();
}

int LineTree::heightOf(const LineNode* node) {
    if (node == nullptr)
        return 0;
    return node->height;
}

int LineTree::sizeOf(const LineNode* node) {
    if (node == nullptr)
        return 0;
    return node->size;
}

void LineTree::update(LineNode* node) {
    int leftHeight = heightOf(node->left);
    int rightHeight = heightOf(node->right);
    if (leftHeight > rightHeight)
        node->height = leftHeight + 1;
    else
        node->height = rightHeight + 1;
    node->size = sizeOf(node->left) + sizeOf(node->right) + 1;
}

LineNode* LineTree::leftmost(LineNode* node) {
    while (node->left != nullptr)
        node = node->left;
    return node;
}

LineNode* LineTree::rightmost(LineNode* node) {
    while (node->right != nullptr)
        node = node->right;
    return node;
}

void LineTree::replaceChild(LineNode* parent, LineNode* oldChild, LineNode* newChild) {
    if (parent == nullptr)
        root = newChild;
    else if (parent->left == oldChild)
        parent->left = newChild;
    else
        parent->right = newChild;
    if (newChild != nullptr)
        newChild->parent = parent;
}

LineNode* LineTree::rotateLeft(LineNode* node) {
    LineNode* raised = node->right;
    node->right = raised->left;
    if (raised->left != nullptr)
        raised->left->parent = node;
    replaceChild(node->parent, node, raised);
    raised->left = node;
    node->parent = raised;
    //The lowered node first, because the raised one's size counts it
    update(node);
    update(raised);
    return raised;
}

LineNode* LineTree::rotateRight(LineNode* node) {
    LineNode* raised = node->left;
    node->left = raised->right;
    if (raised->right != nullptr)
        raised->right->parent = node;
    replaceChild(node->parent, node, raised);
    raised->right = node;
    node->parent = raised;
    update(node);
    update(raised);
    return raised;
}

void LineTree::rebalanceUp(LineNode* node) {
    //Goes all the way to the root: sizes change on every ancestor even when no rotation is needed
    while (node != nullptr)
    {
        update(node);
        int balance = heightOf(node->left) - heightOf(node->right);
        if (balance > 1)
        {
            if (heightOf(node->left->left) < heightOf(node->left->right))
                rotateLeft(node->left);
            node = rotateRight(node);
        }
        else if (balance < -1)
        {
            if (heightOf(node->right->right) < heightOf(node->right->left))
                rotateRight(node->right);
            node = rotateLeft(node);
        }
        node = node->parent;
    }
}

LineNode* LineTree::insertAfter(LineNode* anchor, unsigned long long lineId, const std::string& text,
                                const std::string& author) {
    LineNode* node = new LineNode;
    node->lineId = lineId;
    node->text = text;
    node->author = author;
    if (root == nullptr)
    {
        root = node;
        return node;
    }
    LineNode* spot;
    if (anchor == nullptr)
    {
        spot = leftmost(root);
        spot->left = node;
    }
    else if (anchor->right == nullptr)
    {
        spot = anchor;
        spot->right = node;
    }
    else
    {
        spot = leftmost(anchor->right);
        spot->left = node;
    }
    node->parent = spot;
    rebalanceUp(spot);
    return node;
}

void LineTree::erase(LineNode* node) {
    LineNode* lowestChanged;
    if (node->left == nullptr || node->right == nullptr)
    {
        LineNode* child = node->left != nullptr ? node->left : node->right;
        lowestChanged = node->parent;
        replaceChild(node->parent, node, child);
    }
    else
    {
        //The successor node itself moves into the removed node's place
        LineNode* successor = leftmost(node->right);
        if (successor->parent == node)
            lowestChanged = successor;
        else
        {
            lowestChanged = successor->parent;
            lowestChanged->left = successor->right;
            if (successor->right != nullptr)
                successor->right->parent = lowestChanged;
            successor->right = node->right;
            node->right->parent = successor;
        }
        successor->left = node->left;
        node->left->parent = successor;
        replaceChild(node->parent, node, successor);
    }
    delete node;
    rebalanceUp(lowestChanged);
}

LineNode* LineTree::select(int k) const {
    if (k < 1 || k > sizeOf(root))
        return nullptr;
    LineNode* node = root;
    while (node != nullptr)
    {
        int leftSize = sizeOf(node->left);
        if (k <= leftSize)
            node = node->left;
        else if (k == leftSize + 1)
            return node;
        else
        {
            k -= leftSize + 1;
            node = node->right;
        }
    }
    return nullptr;
}

int LineTree::rank(const LineNode* node) const {
    int result = sizeOf(node->left) + 1;
    while (node->parent != nullptr)
    {
        //Coming up from a right child adds the parent and its left subtree
        if (node == node->parent->right)
            result += sizeOf(node->parent->left) + 1;
        node = node->parent;
    }
    return result;
}

LineNode* LineTree::first() const {
    if (root == nullptr)
        return nullptr;
    return leftmost(root);
}

LineNode* LineTree::last() const {
    if (root == nullptr)
        return nullptr;
    return rightmost(root);
}

LineNode* LineTree::next(LineNode* node) {
    if (node->right != nullptr)
        return leftmost(node->right);
    while (node->parent != nullptr && node == node->parent->right)
        node = node->parent;
    return node->parent;
}

LineNode* LineTree::previous(LineNode* node) {
    if (node->left != nullptr)
        return rightmost(node->left);
    while (node->parent != nullptr && node == node->parent->left)
        node = node->parent;
    return node->parent;
}

int LineTree::size() const {
    return sizeOf(root);
}

LineNode* LineTree::rootNode() const {
    return root;
}

LineNode* LineTree::copySubtree(const LineNode* node, LineNode* parent) {
    if (node == nullptr)
        return nullptr;
    LineNode* copy = new LineNode;
    copy->lineId = node->lineId;
    copy->text = node->text;
    copy->author = node->author;
    copy->height = node->height;
    copy->size = node->size;
    copy->parent = parent;
    copy->left = copySubtree(node->left, copy);
    copy->right = copySubtree(node->right, copy);
    return copy;
}

void LineTree::copyFrom(const LineTree& other) {
    if (this == &other)
        return;
    clear();
    root = copySubtree(other.root, nullptr);
}

void LineTree::freeSubtree(LineNode* node) {
    if (node == nullptr)
        return;
    freeSubtree(node->left);
    freeSubtree(node->right);
    delete node;
}

void LineTree::clear() {
    freeSubtree(root);
    root = nullptr;
}

void LineTree::swapWith(LineTree& other) {
    LineNode* mine = root;
    root = other.root;
    other.root = mine;
}

DocText::DocText() {}

LineNode* DocText::find(unsigned long long lineId) const {
    LineNode* const* node = lines.find(lineId);
    if (node == nullptr)
        return nullptr;
    return *node;
}

LineNode* DocText::insertLine(unsigned long long lineId, unsigned long long anchorId, const std::string& text,
                              const std::string& author) {
    LineNode* anchor = nullptr;
    if (anchorId != 0)
        anchor = find(anchorId);
    LineNode* node = tree.insertAfter(anchor, lineId, text, author);
    lines.put(lineId, node);
    return node;
}

void DocText::eraseLine(unsigned long long lineId) {
    LineNode* node = find(lineId);
    if (node == nullptr)
        return;
    lines.remove(lineId);
    tree.erase(node);
}

void DocText::editLine(unsigned long long lineId, const std::string& text, const std::string& author) {
    LineNode* node = find(lineId);
    if (node == nullptr)
        return;
    node->text = text;
    node->author = author;
}

void DocText::applyOp(const Op& op) {
    if (op.type == OpType::insertLine)
        insertLine(op.lineId, op.anchorId, op.newText, op.author);
    else if (op.type == OpType::deleteLine)
        eraseLine(op.lineId);
    else
        editLine(op.lineId, op.newText, op.author);
}

void DocText::applyInverse(const Op& op) {
    applyOp(inverseOf(op));
}

int DocText::lineCount() const {
    return tree.size();
}

int DocText::lineNumberOf(unsigned long long lineId) const {
    LineNode* node = find(lineId);
    if (node == nullptr)
        return 0;
    return tree.rank(node);
}

LineNode* DocText::nodeAt(int lineNumber) const {
    return tree.select(lineNumber);
}

LineNode* DocText::first() const {
    return tree.first();
}

LineNode* DocText::last() const {
    return tree.last();
}

void DocText::copyFrom(const DocText& other) {
    if (this == &other)
        return;
    tree.copyFrom(other.tree);
    lines.clear();
    for (LineNode* node = tree.first(); node != nullptr; node = LineTree::next(node))
        lines.put(node->lineId, node);
}

void DocText::swapWith(DocText& other) {
    tree.swapWith(other.tree);
    lines.swapWith(other.lines);
}

void DocText::clear() {
    lines.clear();
    tree.clear();
}

const LineTree& DocText::lineTree() const {
    return tree;
}

const HashMap<unsigned long long, LineNode*>& DocText::lineMap() const {
    return lines;
}
