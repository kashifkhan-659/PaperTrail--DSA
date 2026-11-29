#ifndef engine_h
#define engine_h

#include <iostream>
#include <string>
#include "Explorer.h"
#include "Document.h"
#include "CommitDag.h"
#include "BPlusTree.h"
#include "DocGraph.h"
#include "Blocklist.h"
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
    DocGraph links;                   //Both graphs follow the saved text of live documents
    DocGraph embeds;
    Blocklist blocklist;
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
    //One warning per distinct blocked word in the line, in the order they first appear
    void warnBlocked(const Document* doc, const LineNode* line);
    //Lines with at least one blocked word (counts no avoided lookups)
    int blockedLineCount(const Document* doc);

    //The only way a head changes: the new head gains a reference before the old one loses its own
    void setHead(Document* doc, Commit* commit);
    //The saved text at a commit: its first-parent chain replayed oldest-first into an empty text
    void replaySavedText(Commit* head, DocText& result) const;
    //The index (and from 5c the graphs) follow the saved ops
    void updateDerived(Document* doc, const RingQueue<Op>& ops);
    void indexOp(const Document* doc, const Op& op);
    void graphOp(const Document* doc, const Op& op);

    //A link or embed target as an absolute path, relative to the document's folder
    std::string linkPath(const Document* doc, const std::string& target) const;
    //FileID of the live document at an absolute path, 0 if there is none
    unsigned long long liveDocumentAt(const std::string& path) const;
    //Every link and embed in the document's text, as on a save of the whole text
    void addTextReferences(const Document* doc);
    //Pending references to the document's path become edges
    void resolveReferencesTo(const Document* doc);
    //Would embedding target in doc close a cycle? cycleText is then "v -> ... -> u -> v"
    bool embedCycle(const Document* doc, unsigned long long target, std::string& cycleText) const;
    //Dry run of the embed edges the ops would add, tried one at a time and all taken back afterwards
    bool findEmbedCycle(const Document* doc, const RingQueue<Op>& ops, std::string& cycleText);
};

#endif
