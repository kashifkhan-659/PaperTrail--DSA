#include "Checker.h"
#include "DocGraph.h"
#include "TextUtils.h"

static bool fail(std::string& name, std::string& detail, const char* invariant, const std::string& text) {
    name = invariant;
    detail = text;
    return false;
}

static std::string lineName(const LineNode* node) {
    return "L" + std::to_string(node->lineId);
}

static std::string commitName(const Commit* commit) {
    return "c" + std::to_string(commit->id);
}

static const Document* documentWithId(const Engine& engine, unsigned long long id) {
    Document* const* found = engine.documents.find(id);
    return found == nullptr ? nullptr : *found;
}

static bool hasToken(const DynamicArray<std::string>& tokens, const std::string& token) {
    for (int i = 0; i < tokens.size(); i++)
    {
        if (tokens.get(i) == token)
            return true;
    }
    return false;
}

static void addOne(HashMap<unsigned long long, int>& counts, unsigned long long id) {
    int* count = counts.find(id);
    if (count == nullptr)
        counts.put(id, 1);
    else
        (*count)++;
}

InvariantChecker::InvariantChecker() : enabled(false), commandsChecked(0) {}

InvariantChecker::~InvariantChecker() {
    clearCache();
}

void InvariantChecker::clearCache() {
    DynamicArray<unsigned long long> ids;
    cache.collectKeys(ids);
    for (int i = 0; i < ids.size(); i++)
        delete *cache.find(ids.get(i));
    cache.clear();
}

const DocText& InvariantChecker::savedText(const Engine& engine, const Document* doc) {
    Snapshot** found = cache.find(doc->fileId);
    Snapshot* snapshot;
    if (found != nullptr)
        snapshot = *found;
    else
    {
        snapshot = new Snapshot;
        cache.put(doc->fileId, snapshot);
    }
    //Commits never change and their IDs are never reused, so the same head means the same text
    if (snapshot->headId != doc->head->id)
    {
        engine.replaySavedText(doc->head, snapshot->text);
        snapshot->headId = doc->head->id;
    }
    return snapshot->text;
}

bool InvariantChecker::checkAll(const Engine& engine, std::string& name, std::string& detail) {
    return checkTexts(engine, name, detail) && checkDag(engine, name, detail) && engine.index.check(name, detail) &&
           checkIndex(engine, name, detail) && checkFilters(engine, name, detail) &&
           checkGraph(engine, engine.links, false, name, detail) &&
           checkGraph(engine, engine.embeds, true, name, detail) && checkEmbedCycle(engine, name, detail) &&
           checkBlocklist(engine, name, detail);
}

static std::string nodeName(const std::string& docName, const LineNode* node) {
    return docName + ", node " + lineName(node);
}

//Works out the real height and size from the children and compares them with the stored ones
static bool checkSubtree(const LineNode* node, const LineNode* parent, const std::string& docName, int& height,
                         int& size, std::string& name, std::string& detail) {
    height = 0;
    size = 0;
    if (node == nullptr)
        return true;
    if (node->parent != parent)
        return fail(name, detail, "avl-parent", nodeName(docName, node) + ", wrong parent link");
    int leftHeight;
    int leftSize;
    int rightHeight;
    int rightSize;
    if (!checkSubtree(node->left, node, docName, leftHeight, leftSize, name, detail))
        return false;
    if (!checkSubtree(node->right, node, docName, rightHeight, rightSize, name, detail))
        return false;
    int balance = leftHeight - rightHeight;
    if (balance > 1 || balance < -1)
        return fail(name, detail, "avl-balance", nodeName(docName, node) + ", balance factor " +
                    std::to_string(balance));
    height = 1 + (leftHeight > rightHeight ? leftHeight : rightHeight);
    if (node->height != height)
        return fail(name, detail, "avl-height", nodeName(docName, node) + ", height " + std::to_string(node->height) +
                    ", expected " + std::to_string(height));
    size = 1 + leftSize + rightSize;
    if (node->size != size)
        return fail(name, detail, "avl-size", nodeName(docName, node) + ", size " + std::to_string(node->size) +
                    ", expected " + std::to_string(size));
    return true;
}

bool InvariantChecker::checkTexts(const Engine& engine, std::string& name, std::string& detail) {
    for (unsigned long long id = 1; id < engine.nextFileId; id++)
    {
        const Document* doc = documentWithId(engine, id);
        if (doc == nullptr)
            continue;
        int height;
        int size;
        if (!checkSubtree(doc->text.lineTree().rootNode(), nullptr, doc->name(), height, size, name, detail))
            return false;
        const HashMap<unsigned long long, LineNode*>& map = doc->text.lineMap();
        if (map.size() != size)
            return fail(name, detail, "avl-linemap", doc->name() + ", the map holds " + plural(map.size(), "line") +
                        ", the tree " + std::to_string(size));
        for (LineNode* line = doc->text.first(); line != nullptr; line = LineTree::next(line))
        {
            LineNode* const* mapped = map.find(line->lineId);
            if (mapped == nullptr || *mapped != line)
                return fail(name, detail, "avl-linemap", doc->name() + ", " + lineName(line) +
                            " is not mapped to its node");
        }
    }
    return true;
}

bool InvariantChecker::checkDag(const Engine& engine, std::string& name, std::string& detail) {
    HashMap<unsigned long long, int> references;
    for (unsigned long long id = 1; id < engine.dag.nextCommitId; id++)
    {
        const Commit* commit = engine.dag.find(id);
        if (commit == nullptr)
            continue;
        int depth = 0;
        const Commit* parents[2] = {commit->parent1, commit->parent2};
        for (int i = 0; i < 2; i++)
        {
            const Commit* parent = parents[i];
            if (parent == nullptr)
                continue;
            //Parents are always made first, so a parent with a larger ID would mean a loop
            if (parent->id >= commit->id)
                return fail(name, detail, "dag-acyclic", commitName(commit) + " has parent " + commitName(parent));
            if (engine.dag.find(parent->id) != parent)
                return fail(name, detail, "dag-acyclic", commitName(commit) + " has a parent outside the DAG");
            if (parent->depth + 1 > depth)
                depth = parent->depth + 1;
            addOne(references, parent->id);
        }
        if (commit->depth != depth)
            return fail(name, detail, "dag-depth", commitName(commit) + ", depth " + std::to_string(commit->depth) +
                        ", expected " + std::to_string(depth));
    }
    for (unsigned long long id = 1; id < engine.nextFileId; id++)
    {
        const Document* doc = documentWithId(engine, id);
        if (doc == nullptr)
            continue;
        if (doc->head == nullptr || engine.dag.find(doc->head->id) != doc->head)
            return fail(name, detail, "dag-head", doc->name() + ", its head is not in the DAG");
        addOne(references, doc->head->id);
    }
    for (unsigned long long id = 1; id < engine.dag.nextCommitId; id++)
    {
        const Commit* commit = engine.dag.find(id);
        if (commit == nullptr)
            continue;
        const int* counted = references.find(id);
        int expected = counted == nullptr ? 0 : *counted;
        if (commit->refCount != expected || expected == 0)
            return fail(name, detail, "dag-refcount", commitName(commit) + ", refCount " +
                        std::to_string(commit->refCount) + ", expected " + std::to_string(expected));
    }
    return true;
}

static std::string postingName(const std::string& token, const Posting& posting) {
    return "token " + token + ", F" + std::to_string(posting.fileId) + " L" + std::to_string(posting.lineId);
}

//Binary search: the list is sorted by (FileID, LineID)
static bool hasPosting(const DynamicArray<Posting>* list, unsigned long long fileId, unsigned long long lineId) {
    if (list == nullptr)
        return false;
    int low = 0;
    int high = list->size() - 1;
    while (low <= high)
    {
        int middle = (low + high) / 2;
        const Posting& posting = list->get(middle);
        if (posting.fileId == fileId && posting.lineId == lineId)
            return true;
        if (posting.fileId < fileId || (posting.fileId == fileId && posting.lineId < lineId))
            low = middle + 1;
        else
            high = middle - 1;
    }
    return false;
}

//The structure is already checked. Every token of every saved line must have its posting.
//Equal totals then mean there is nothing else in the index (lists have no duplicates).
bool InvariantChecker::checkIndex(const Engine& engine, std::string& name, std::string& detail) {
    long long expected = 0;
    for (unsigned long long id = 1; id < engine.nextFileId; id++)
    {
        const Document* doc = documentWithId(engine, id);
        if (doc == nullptr)
            continue;
        const DocText& text = savedText(engine, doc);
        for (LineNode* line = text.first(); line != nullptr; line = LineTree::next(line))
        {
            DynamicArray<std::string> tokens;
            distinctTokens(line->text, tokens);
            for (int i = 0; i < tokens.size(); i++)
            {
                if (!hasPosting(engine.index.find(tokens.get(i)), id, line->lineId))
                    return fail(name, detail, "bplus-posting", "token " + tokens.get(i) + ", F" +
                                std::to_string(id) + " " + lineName(line) + ", missing from the index");
            }
            expected += tokens.size();
        }
    }

    const BPlusNode* first = engine.index.rootNode();
    while (!first->isLeaf)
        first = first->children[0];
    long long postings = 0;
    for (const BPlusNode* leaf = first; leaf != nullptr; leaf = leaf->next)
    {
        for (int i = 0; i < leaf->keyCount; i++)
            postings += leaf->postings[i]->size();
    }
    if (postings == expected)
        return true;

    //Only on failure: find the posting that has no saved line behind it
    for (const BPlusNode* leaf = first; leaf != nullptr; leaf = leaf->next)
    {
        for (int i = 0; i < leaf->keyCount; i++)
        {
            const std::string& token = leaf->keys[i];
            const DynamicArray<Posting>& list = *leaf->postings[i];
            for (int j = 0; j < list.size(); j++)
            {
                const Posting& posting = list.get(j);
                const Document* doc = documentWithId(engine, posting.fileId);
                if (doc == nullptr)
                    return fail(name, detail, "bplus-posting", postingName(token, posting) + ", no such document");
                const LineNode* line = savedText(engine, doc).find(posting.lineId);
                if (line == nullptr)
                    return fail(name, detail, "bplus-posting", postingName(token, posting) +
                                ", the line is not in the saved text");
                DynamicArray<std::string> tokens;
                distinctTokens(line->text, tokens);
                if (!hasToken(tokens, token))
                    return fail(name, detail, "bplus-posting", postingName(token, posting) +
                                ", the line does not have the token");
            }
        }
    }
    return fail(name, detail, "bplus-posting", "the index holds " + std::to_string(postings) +
                " postings, the saved texts give " + std::to_string(expected));
}

bool InvariantChecker::checkFilters(const Engine& engine, std::string& name, std::string& detail) {
    for (unsigned long long id = 1; id < engine.nextFileId; id++)
    {
        const Document* doc = documentWithId(engine, id);
        if (doc == nullptr)
            continue;
        const DocText& text = savedText(engine, doc);
        for (LineNode* line = text.first(); line != nullptr; line = LineTree::next(line))
        {
            DynamicArray<std::string> tokens;
            distinctTokens(line->text, tokens);
            for (int i = 0; i < tokens.size(); i++)
            {
                if (!doc->head->filter.mightContain(tokens.get(i)))
                    return fail(name, detail, "bloom-false-negative", doc->name() + ", token " + tokens.get(i) +
                                " is not in the filter of head " + commitName(doc->head));
            }
        }
    }
    return true;
}

//Rebuilds every live document's references from its saved text; list order is not compared (it depends on history)
bool InvariantChecker::checkGraph(const Engine& engine, const DocGraph& graph, bool embedGraph, std::string& name,
                                  std::string& detail) {
    const char* invariant = embedGraph ? "embed-graph" : "link-graph";
    long long outTotal = 0;
    long long inTotal = 0;
    for (unsigned long long id = 1; id < engine.nextFileId; id++)
    {
        const Document* doc = documentWithId(engine, id);
        bool live = doc != nullptr && !doc->inBin;
        const Vertex* vertex = graph.vertex(id);
        if (live != (vertex != nullptr))
            return fail(name, detail, invariant, "F" + std::to_string(id) +
                        (live ? " is live but has no vertex" : " has a vertex but is not live"));
        if (!live)
            continue;

        DynamicArray<std::string> paths;
        DynamicArray<int> counts;
        const DocText& text = savedText(engine, doc);
        for (LineNode* line = text.first(); line != nullptr; line = LineTree::next(line))
        {
            DynamicArray<std::string> targets;
            if (embedGraph)
                scanEmbeds(line->text, targets);
            else
                scanLinks(line->text, targets);
            for (int i = 0; i < targets.size(); i++)
            {
                std::string path = engine.linkPath(doc, targets.get(i));
                int slot = 0;
                while (slot < paths.size() && paths.get(slot) != path)
                    slot++;
                if (slot == paths.size())
                {
                    paths.push(path);
                    counts.push(0);
                }
                counts.get(slot)++;
            }
        }

        int edges = 0;
        int pending = 0;
        for (int i = 0; i < paths.size(); i++)
        {
            unsigned long long target = engine.liveDocumentAt(paths.get(i));
            int edgePart = target == 0 ? 0 : graph.edgeCount(id, target);
            int pendingPart = graph.pendingCount(id, paths.get(i));
            //A pending embed may name a live document when resolving it would have closed a cycle (D38).
            //It never sits beside an edge for the same path, because joinPending moves it into the edge.
            bool pendingAllowed = target == 0 || (embedGraph && edgePart == 0);
            if (edgePart < 0 || pendingPart < 0 || edgePart + pendingPart != counts.get(i) ||
                (!pendingAllowed && pendingPart > 0))
                return fail(name, detail, invariant, doc->name() + " -> " + paths.get(i) + ", edge " +
                            std::to_string(edgePart) + " and pending " + std::to_string(pendingPart) +
                            ", expected " + std::to_string(counts.get(i)) + " in all");
            if (edgePart > 0)
                edges++;
            if (pendingPart > 0)
                pending++;
        }
        if (vertex->out.size() != edges || vertex->unresolved.size() != pending)
            return fail(name, detail, invariant, doc->name() + ", out list " + std::to_string(vertex->out.size()) +
                        " and pending list " + std::to_string(vertex->unresolved.size()) + ", expected " +
                        std::to_string(edges) + " and " + std::to_string(pending));

        for (int i = 0; i < vertex->out.size(); i++)
        {
            const Edge& edge = vertex->out.get(i);
            const Vertex* other = graph.vertex(edge.other);
            bool mirrored = false;
            for (int j = 0; other != nullptr && j < other->in.size() && !mirrored; j++)
                mirrored = other->in.get(j).other == id && other->in.get(j).count == edge.count;
            if (!mirrored)
                return fail(name, detail, invariant, doc->name() + " -> F" + std::to_string(edge.other) +
                            ", no matching in-list entry");
        }
        outTotal += vertex->out.size();
        inTotal += vertex->in.size();
    }
    if (outTotal != inTotal)
        return fail(name, detail, invariant, "out lists hold " + std::to_string(outTotal) + " in all, in lists " +
                    std::to_string(inTotal));
    return true;
}

struct VisitFrame {
    unsigned long long id = 0;
    int next = 0;   //Next out edge to follow
};

bool InvariantChecker::checkEmbedCycle(const Engine& engine, std::string& name, std::string& detail) {
    //State 1 while the vertex is on the current path, 2 once all of it has been seen
    HashMap<unsigned long long, int> state;
    for (unsigned long long start = 1; start < engine.nextFileId; start++)
    {
        if (engine.embeds.vertex(start) == nullptr || state.contains(start))
            continue;
        DynamicArray<VisitFrame> path;
        VisitFrame first;
        first.id = start;
        path.push(first);
        state.put(start, 1);
        while (path.size() > 0)
        {
            VisitFrame& top = path.back();
            const Vertex* vertex = engine.embeds.vertex(top.id);
            if (top.next == vertex->out.size())
            {
                state.put(top.id, 2);
                path.pop();
                continue;
            }
            unsigned long long other = vertex->out.get(top.next).other;
            top.next++;
            const int* seen = state.find(other);
            if (seen == nullptr)
            {
                VisitFrame frame;
                frame.id = other;
                path.push(frame);
                state.put(other, 1);
            }
            else if (*seen == 1)
            {
                int from = 0;
                while (path.get(from).id != other)
                    from++;
                std::string cycle;
                for (int i = from; i < path.size(); i++)
                    cycle += documentWithId(engine, path.get(i).id)->name() + " -> ";
                return fail(name, detail, "embed-cycle", cycle + documentWithId(engine, other)->name());
            }
        }
    }
    return true;
}

bool InvariantChecker::checkBlocklist(const Engine& engine, std::string& name, std::string& detail) {
    const CountingBloomFilter& filter = engine.blocklist.counters();
    DynamicArray<std::string> words;
    engine.blocklist.sortedWords(words);
    for (int i = 0; i < words.size(); i++)
    {
        if (!filter.mightContain(words.get(i)))
            return fail(name, detail, "blocklist", words.get(i) + " is blocked but one of its counters is 0");
    }
    for (int i = 0; i < filter.size(); i++)
    {
        if (filter.counterAt(i) > counterLimit)
            return fail(name, detail, "blocklist", "counter " + std::to_string(i) + " is " +
                        std::to_string(filter.counterAt(i)));
    }
    return true;
}
