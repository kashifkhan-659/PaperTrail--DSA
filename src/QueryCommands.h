#ifndef querycommands_h
#define querycommands_h

#include "Engine.h"
#include "CommandLine.h"

//The query commands: search, the link and embed graphs, similarity and the blocklist
class QueryCommands {
public:
    QueryCommands(Engine& world);

    void search(const CommandLine& cmd);
    void backlinks(const CommandLine& cmd);
    void related(const CommandLine& cmd);
    void broken(const CommandLine& cmd);
    void orphans(const CommandLine& cmd);
    void similar(const CommandLine& cmd);
    void block(const CommandLine& cmd);
    void unblock(const CommandLine& cmd);
    void blocked(const CommandLine& cmd);
    void fptest(const CommandLine& cmd);

private:
    Engine& engine;

    std::string nameOf(unsigned long long fileId) const;
    void printBroken(const Document* doc, const DocGraph& graph, const char* kind);
};

#endif
