#ifndef engine_h
#define engine_h

#include <iostream>
#include <string>
#include "Explorer.h"
#include "Document.h"
#include "HashMap.h"

const int maxDocuments = 50;

//The world: every structure, the counters and the tick. Command classes are its controllers.
class Engine {
public:
    Engine(std::ostream& output);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    std::ostream& out;
    Explorer explorer;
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
    int moveToBin(FsNode* node);
    RestoreResult restoreFromBin(int index);
    void emptyBin(int& itemsDeleted, int& documentsFreed);
};

#endif
