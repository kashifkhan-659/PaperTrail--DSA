#ifndef querycommands_h
#define querycommands_h

#include "Engine.h"
#include "CommandLine.h"

//The query commands: search and the link graph ones (similarity and blocklist ones come in step 6a)
class QueryCommands {
public:
    QueryCommands(Engine& world);

    void search(const CommandLine& cmd);
    void backlinks(const CommandLine& cmd);
    void related(const CommandLine& cmd);
    void broken(const CommandLine& cmd);
    void orphans(const CommandLine& cmd);

private:
    Engine& engine;

    std::string nameOf(unsigned long long fileId) const;
    void printBroken(const Document* doc, const DocGraph& graph, const char* kind);
};

#endif
