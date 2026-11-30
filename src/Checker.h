#ifndef checker_h
#define checker_h

#include <string>
#include "Engine.h"
#include "HashMap.h"
#include "LineTree.h"
#include "DynamicArray.h"

//The saved text of one document at the head it was built from
struct Snapshot {
    unsigned long long headId = 0;
    DocText text;
    //Worked out once per head, so a check does not tokenize unchanged text again
    DynamicArray<unsigned long long> tokenLines;   //Line of each entry in tokens
    DynamicArray<std::string> tokens;              //Distinct tokens of each line, lines in order
    DynamicArray<std::string> links;               //Link and embed targets as written
    DynamicArray<std::string> embeds;
};

//Checks every structure against the others and against the saved texts; it never changes the engine
class InvariantChecker {
public:
    InvariantChecker();
    ~InvariantChecker();
    InvariantChecker(const InvariantChecker&) = delete;
    InvariantChecker& operator=(const InvariantChecker&) = delete;

    //First failure wins: false with the invariant's name and a detail
    bool checkAll(const Engine& engine, std::string& name, std::string& detail);
    void clearCache();

    bool enabled;
    long long commandsChecked;

private:
    HashMap<unsigned long long, Snapshot*> cache;   //By FileID, rebuilt only when the head changes

    const Snapshot& snapshotOf(const Engine& engine, const Document* doc);
    const DocText& savedText(const Engine& engine, const Document* doc);
    bool checkTexts(const Engine& engine, std::string& name, std::string& detail);
    bool checkDag(const Engine& engine, std::string& name, std::string& detail);
    bool checkIndex(const Engine& engine, std::string& name, std::string& detail);
    bool checkFilters(const Engine& engine, std::string& name, std::string& detail);
    bool checkGraph(const Engine& engine, const DocGraph& graph, bool embedGraph, std::string& name,
                    std::string& detail);
    bool checkEmbedCycle(const Engine& engine, std::string& name, std::string& detail);
    bool checkBlocklist(const Engine& engine, std::string& name, std::string& detail);
};

#endif
