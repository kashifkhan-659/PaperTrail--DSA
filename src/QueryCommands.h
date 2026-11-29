#ifndef querycommands_h
#define querycommands_h

#include "Engine.h"
#include "CommandLine.h"

//The query commands: search (the graph, similarity and blocklist ones come in steps 5c and 6a)
class QueryCommands {
public:
    QueryCommands(Engine& world);

    void search(const CommandLine& cmd);

private:
    Engine& engine;
};

#endif
