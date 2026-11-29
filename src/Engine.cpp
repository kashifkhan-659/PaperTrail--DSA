#include "Engine.h"
#include "CommandError.h"
#include "TextUtils.h"

Engine::Engine(int bplusOrder, std::ostream& output)
    : out(output), index(bplusOrder), documentCount(0), nextFileId(1), nextLineId(1), tick(0), current(nullptr) {}

Engine::~Engine() {
    for (unsigned long long id = 1; id < nextFileId; id++)
    {
        Document** doc = documents.find(id);
        if (doc != nullptr)
        {
            dag.release((*doc)->head);
            delete *doc;
        }
    }
}

long long Engine::now() const {
    return tick;
}

void Engine::advanceTick() {
    tick++;
}

Document* Engine::requireOpenDocument() const {
    if (current == nullptr)
        throw CommandError("no document is open");
    return current;
}

FsNode* Engine::requireNode(const std::string& path) const {
    FsNode* node = explorer.resolve(path);
    if (node == nullptr)
        throw CommandError(path + " does not exist");
    return node;
}

Document* Engine::resolveDocument(const std::string& path) const {
    FsNode* node = requireNode(path);
    if (node->isFolder)
        throw CommandError(path + " is a folder, not a document");
    return documentOf(node);
}

Document* Engine::documentOf(const FsNode* node) const {
    Document* const* doc = documents.find(node->fileId);
    if (doc == nullptr)
        return nullptr;
    return *doc;
}

std::string Engine::pathOf(const Document* doc) const {
    return explorer.absolutePath(doc->node);
}

std::string Engine::displayName(const Document* doc) const {
    if (doc->node->parent == explorer.cwd)
        return doc->name();
    return pathOf(doc);
}

std::string Engine::displayPath(const std::string& path) const {
    //Only a direct child of cwd prints by name
    std::string::size_type slash = path.rfind('/');
    if (slash == std::string::npos)
        return path;
    std::string folder = slash == 0 ? "/" : path.substr(0, slash);
    if (folder == explorer.absolutePath(explorer.cwd))
        return path.substr(slash + 1);
    return path;
}

Document* Engine::createDocument(FsNode* folder, const std::string& name) {
    FsNode* node = explorer.addFile(folder, name, nextFileId);
    Document* doc = new Document(nextFileId, node, now());
    documents.put(nextFileId, doc);
    nextFileId++;
    documentCount++;
    setHead(doc, dag.createRoot(now()));
    links.addVertex(doc->fileId);
    embeds.addVertex(doc->fileId);
    resolveReferencesTo(doc);
    return doc;
}

Document* Engine::forkDocument(Document* source, const std::string& name) {
    FsNode* node = explorer.addFile(source->node->parent, name, nextFileId);
    Document* doc = new Document(nextFileId, node, now());
    documents.put(nextFileId, doc);
    nextFileId++;
    documentCount++;
    doc->text.copyFrom(source->text);
    setHead(doc, source->head);
    //The source has nothing staged, so its working text is its saved text
    for (LineNode* line = doc->text.first(); line != nullptr; line = LineTree::next(line))
    {
        DynamicArray<std::string> tokens;
        distinctTokens(line->text, tokens);
        for (int i = 0; i < tokens.size(); i++)
            index.addPosting(tokens.get(i), doc->fileId, line->lineId);
    }
    links.addVertex(doc->fileId);
    embeds.addVertex(doc->fileId);
    addTextReferences(doc);
    resolveReferencesTo(doc);
    return doc;
}

int Engine::moveToBin(FsNode* node) {
    DynamicArray<FsNode*> files;
    explorer.collectFiles(node, files);
    for (int i = 0; i < files.size(); i++)
    {
        Document* doc = documentOf(files.get(i));
        if (doc == current)
            current = nullptr;
        doc->inBin = true;
        //Its path before the move: links into it become pending under that path
        std::string path = pathOf(doc);
        links.removeVertex(doc->fileId, path);
        embeds.removeVertex(doc->fileId, path);
    }
    return explorer.moveToBin(node);
}

RestoreResult Engine::restoreFromBin(int index) {
    RestoreResult result = explorer.restoreFromBin(index);
    DynamicArray<FsNode*> files;
    explorer.collectFiles(result.node, files);
    //Every vertex first, so links between restored documents resolve straight away
    for (int i = 0; i < files.size(); i++)
    {
        Document* doc = documentOf(files.get(i));
        doc->inBin = false;
        links.addVertex(doc->fileId);
        embeds.addVertex(doc->fileId);
    }
    for (int i = 0; i < files.size(); i++)
        addTextReferences(documentOf(files.get(i)));
    for (int i = 0; i < files.size(); i++)
        resolveReferencesTo(documentOf(files.get(i)));
    return result;
}

void Engine::emptyBin(int& itemsDeleted, int& documentsFreed) {
    itemsDeleted = explorer.binSize();
    documentsFreed = 0;
    HashSet<unsigned long long> ids;
    for (int i = 0; i < explorer.binSize(); i++)
    {
        DynamicArray<FsNode*> files;
        explorer.collectFiles(explorer.binItem(i).node, files);
        for (int j = 0; j < files.size(); j++)
            ids.add(files.get(j)->fileId);
    }
    index.purgeFiles(ids);
    for (int i = 0; i < explorer.binSize(); i++)
    {
        DynamicArray<FsNode*> files;
        explorer.collectFiles(explorer.binItem(i).node, files);
        for (int j = 0; j < files.size(); j++)
        {
            unsigned long long id = files.get(j)->fileId;
            Document* doc = documentOf(files.get(j));
            dag.release(doc->head);
            delete doc;
            documents.remove(id);
            documentCount--;
            documentsFreed++;
        }
    }
    explorer.emptyBin();
}

unsigned long long Engine::takeLineId() {
    return nextLineId++;
}

void Engine::warnBlocked(const Document* doc, const LineNode* line) {
    DynamicArray<std::string> tokens;
    tokenize(line->text, tokens);
    HashSet<std::string> warned;
    for (int i = 0; i < tokens.size(); i++)
    {
        //Every occurrence is checked, so each one that hits a zero counter is an avoided lookup
        if (blocklist.isBlocked(tokens.get(i), true) && warned.add(tokens.get(i)))
            out << "warning: line " << doc->text.lineNumberOf(line->lineId) << " contains blocked word \""
                << tokens.get(i) << "\"\n";
    }
}

int Engine::blockedLineCount(const Document* doc) {
    int blocked = 0;
    for (LineNode* line = doc->text.first(); line != nullptr; line = LineTree::next(line))
    {
        DynamicArray<std::string> tokens;
        tokenize(line->text, tokens);
        for (int i = 0; i < tokens.size(); i++)
        {
            if (blocklist.isBlocked(tokens.get(i), false))
            {
                blocked++;
                break;
            }
        }
    }
    return blocked;
}

void Engine::setHead(Document* doc, Commit* commit) {
    dag.addRef(commit);
    Commit* old = doc->head;
    doc->head = commit;
    dag.release(old);
}

void Engine::replaySavedText(Commit* head, DocText& result) const {
    result.clear();
    Stack<Commit*> chain;
    for (Commit* commit = head; commit != nullptr; commit = commit->parent1)
        chain.push(commit);
    while (!chain.isEmpty())
    {
        Commit* commit = chain.pop();
        for (int i = 0; i < commit->ops.size(); i++)
            result.applyOp(commit->ops.get(i));
    }
}

void Engine::updateDerived(Document* doc, const RingQueue<Op>& ops) {
    for (int i = 0; i < ops.size(); i++)
    {
        indexOp(doc, ops.get(i));
        graphOp(doc, ops.get(i));
    }
}

static bool hasToken(const DynamicArray<std::string>& tokens, const std::string& token) {
    for (int i = 0; i < tokens.size(); i++)
    {
        if (tokens.get(i) == token)
            return true;
    }
    return false;
}

//An edit only touches the tokens that are in one of the two texts
void Engine::indexOp(const Document* doc, const Op& op) {
    DynamicArray<std::string> oldTokens;
    DynamicArray<std::string> newTokens;
    if (op.type != OpType::insertLine)
        distinctTokens(op.oldText, oldTokens);
    if (op.type != OpType::deleteLine)
        distinctTokens(op.newText, newTokens);
    for (int i = 0; i < oldTokens.size(); i++)
    {
        if (!hasToken(newTokens, oldTokens.get(i)))
            index.removePosting(oldTokens.get(i), doc->fileId, op.lineId);
    }
    for (int i = 0; i < newTokens.size(); i++)
    {
        if (!hasToken(oldTokens, newTokens.get(i)))
            index.addPosting(newTokens.get(i), doc->fileId, op.lineId);
    }
}

typedef void (*TargetScanner)(const std::string& text, DynamicArray<std::string>& targets);

//Adds sign to the count of every target path in the text, paths in order of first appearance
static void countTargets(const Engine& engine, const Document* doc, const std::string& text, TargetScanner scan,
                         int sign, DynamicArray<std::string>& paths, DynamicArray<int>& deltas) {
    DynamicArray<std::string> targets;
    scan(text, targets);
    for (int i = 0; i < targets.size(); i++)
    {
        std::string path = engine.linkPath(doc, targets.get(i));
        int slot = 0;
        while (slot < paths.size() && paths.get(slot) != path)
            slot++;
        if (slot == paths.size())
        {
            paths.push(path);
            deltas.push(0);
        }
        deltas.get(slot) += sign;
    }
}

//Old targets count down and new ones up, so a target in both texts nets 0 and its edge keeps its place
static void countOpTargets(const Engine& engine, const Document* doc, const Op& op, TargetScanner scan,
                           DynamicArray<std::string>& paths, DynamicArray<int>& deltas) {
    if (op.type != OpType::insertLine)
        countTargets(engine, doc, op.oldText, scan, -1, paths, deltas);
    if (op.type != OpType::deleteLine)
        countTargets(engine, doc, op.newText, scan, 1, paths, deltas);
}

static void applyTargetChanges(const Engine& engine, DocGraph& graph, const Document* doc, const Op& op,
                               TargetScanner scan) {
    DynamicArray<std::string> paths;
    DynamicArray<int> deltas;
    countOpTargets(engine, doc, op, scan, paths, deltas);
    for (int i = 0; i < paths.size(); i++)
    {
        if (deltas.get(i) < 0)
            graph.removeReference(doc->fileId, engine.liveDocumentAt(paths.get(i)), paths.get(i), -deltas.get(i));
    }
    for (int i = 0; i < paths.size(); i++)
    {
        if (deltas.get(i) <= 0)
            continue;
        unsigned long long target = engine.liveDocumentAt(paths.get(i));
        graph.addReference(doc->fileId, target, paths.get(i), deltas.get(i));
        //The edge passed the cycle check, so an entry D38 left pending for the same path can join it
        if (target != 0)
            graph.joinPending(doc->fileId, target, paths.get(i));
    }
}

void Engine::graphOp(const Document* doc, const Op& op) {
    applyTargetChanges(*this, links, doc, op, scanLinks);
    applyTargetChanges(*this, embeds, doc, op, scanEmbeds);
}

std::string Engine::linkPath(const Document* doc, const std::string& target) const {
    if (target[0] == '/')
        return target;
    return explorer.childPath(doc->node->parent, target);
}

unsigned long long Engine::liveDocumentAt(const std::string& path) const {
    //Binned documents are not in the path table
    FsNode* node = explorer.resolve(path);
    if (node == nullptr || node->isFolder)
        return 0;
    return node->fileId;
}

void Engine::addTextReferences(const Document* doc) {
    for (LineNode* line = doc->text.first(); line != nullptr; line = LineTree::next(line))
    {
        DynamicArray<std::string> targets;
        scanLinks(line->text, targets);
        for (int i = 0; i < targets.size(); i++)
        {
            std::string path = linkPath(doc, targets.get(i));
            links.addReference(doc->fileId, liveDocumentAt(path), path, 1);
        }
        targets.clear();
        scanEmbeds(line->text, targets);
        for (int i = 0; i < targets.size(); i++)
        {
            std::string path = linkPath(doc, targets.get(i));
            unsigned long long target = liveDocumentAt(path);
            std::string cycle;
            //An embed that would close a cycle stays pending (D38)
            if (target != 0 && embedCycle(doc, target, cycle))
                target = 0;
            embeds.addReference(doc->fileId, target, path, 1);
        }
    }
}

void Engine::resolveReferencesTo(const Document* doc) {
    std::string path = pathOf(doc);
    links.resolvePending(path, doc->fileId, false);
    embeds.resolvePending(path, doc->fileId, true);
}

bool Engine::embedCycle(const Document* doc, unsigned long long target, std::string& cycleText) const {
    DynamicArray<unsigned long long> cycle;
    if (!embeds.wouldCreateCycle(doc->fileId, target, cycle))
        return false;
    cycleText.clear();
    for (int i = 0; i < cycle.size(); i++)
        cycleText += displayName(*documents.find(cycle.get(i))) + " -> ";
    cycleText += displayName(*documents.find(target));
    return true;
}

bool Engine::findEmbedCycle(const Document* doc, const RingQueue<Op>& ops, std::string& cycleText) {
    //Replays the counts the way graphOp will change them (D78)
    //A removal takes from the edge first, an addition goes to the edge and the pending entry joins it
    DynamicArray<std::string> paths;
    DynamicArray<unsigned long long> targets;
    DynamicArray<int> edgeCounts;
    DynamicArray<int> pendingCounts;
    for (int i = 0; i < ops.size(); i++)
    {
        DynamicArray<std::string> opPaths;
        DynamicArray<int> opDeltas;
        countOpTargets(*this, doc, ops.get(i), scanEmbeds, opPaths, opDeltas);
        for (int j = 0; j < opPaths.size(); j++)
        {
            int slot = 0;
            while (slot < paths.size() && paths.get(slot) != opPaths.get(j))
                slot++;
            if (slot == paths.size())
            {
                unsigned long long target = liveDocumentAt(opPaths.get(j));
                paths.push(opPaths.get(j));
                targets.push(target);
                edgeCounts.push(target == 0 ? 0 : embeds.edgeCount(doc->fileId, target));
                pendingCounts.push(embeds.pendingCount(doc->fileId, opPaths.get(j)));
            }
            int delta = opDeltas.get(j);
            if (targets.get(slot) == 0 || delta == 0)
                continue;
            if (delta > 0)
            {
                edgeCounts.get(slot) += delta + pendingCounts.get(slot);
                pendingCounts.get(slot) = 0;
                continue;
            }
            int fromEdge = -delta < edgeCounts.get(slot) ? -delta : edgeCounts.get(slot);
            edgeCounts.get(slot) -= fromEdge;
            pendingCounts.get(slot) -= -delta - fromEdge;
        }
    }
    //Only a target that ends up with an edge it does not have yet can close a cycle
    DynamicArray<int> tried;
    bool found = false;
    for (int i = 0; i < paths.size() && !found; i++)
    {
        unsigned long long target = targets.get(i);
        if (target == 0 || edgeCounts.get(i) <= 0 || embeds.edgeCount(doc->fileId, target) > 0)
            continue;
        found = embedCycle(doc, target, cycleText);
        if (!found)
        {
            embeds.addReference(doc->fileId, target, paths.get(i), edgeCounts.get(i));
            tried.push(i);
        }
    }
    for (int i = 0; i < tried.size(); i++)
    {
        int slot = tried.get(i);
        embeds.removeReference(doc->fileId, targets.get(slot), paths.get(slot), edgeCounts.get(slot));
    }
    return found;
}
