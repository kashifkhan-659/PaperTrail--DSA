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
    }
    return explorer.moveToBin(node);
}

RestoreResult Engine::restoreFromBin(int index) {
    RestoreResult result = explorer.restoreFromBin(index);
    DynamicArray<FsNode*> files;
    explorer.collectFiles(result.node, files);
    for (int i = 0; i < files.size(); i++)
        documentOf(files.get(i))->inBin = false;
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

//Stub until step 6a: the blocklist does not exist yet, so there is nothing to warn about
void Engine::warnBlocked(const Document*, const LineNode*) {}

//Stub until step 6a
int Engine::blockedLineCount(const Document*) const {
    return 0;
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
        indexOp(doc, ops.get(i));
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
