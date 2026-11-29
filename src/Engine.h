#ifndef engine_h
#define engine_h

#include <iostream>
#include <string>
#include "Explorer.h"
#include "Document.h"
#include "CommitDag.h"
#include "BPlusTree.h"
#include "HashMap.h"

const int maxDocuments = 50;
const int maxLines = 5000;
const int maxLineLength = 200;

//The world: every structure, the counters and the tick. Command classes are its controllers.
class Engine {
public:
    Engine(int bplusOrder, std::ostream& output);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    std::ostream& out;
    Explorer explorer;
    CommitDag dag;
    BPlusTree index;                  //Follows the saved text of every live and binned document
    HashMap<unsigned long long, Document*> documents;   //Live and binned
    int documentCount;                //Live + binned (limit 50)
    unsigned long long nextFileId;
    unsigned long long nextLineId;
    long long tick;
    Document* current;                //Open document or nullptr

    long long now() const;
    void advanceTick();

    Document* requireOpenDocument() const;
    //Missing -> "<path> does not exist", exactly as typed
    FsNode* requireNode(const std::string& path) const;
    Document* resolveDocument(const std::string& path) const;
    Document* documentOf(const FsNode* node) const;
    std::string pathOf(const Document* doc) const;
    std::string displayName(const Document* doc) const;
    std::string displayPath(const std::string& path) const;

    Document* createDocument(FsNode* folder, const std::string& name);
    //Same folder as the source, a copy of its text with the same LineIDs, and the same head (no new commit)
    Document* forkDocument(Document* source, const std::string& name);
    int moveToBin(FsNode* node);
    RestoreResult restoreFromBin(int index);
    void emptyBin(int& itemsDeleted, int& documentsFreed);

    unsigned long long takeLineId();
    //Stubs until step 6a (blocklist): no warnings yet and no blocked lines
    void warnBlocked(const Document* doc, const LineNode* line);
    int blockedLineCount(const Document* doc) const;

    //The only way a head changes: the new head gains a reference before the old one loses its own
    void setHead(Document* doc, Commit* commit);
    //The saved text at a commit: its first-parent chain replayed oldest-first into an empty text
    void replaySavedText(Commit* head, DocText& result) const;
    //The index (and from 5c the graphs) follow the saved ops
    void updateDerived(Document* doc, const RingQueue<Op>& ops);
    void indexOp(const Document* doc, const Op& op);
};

#endif
