#ifndef editcommands_h
#define editcommands_h

#include "Engine.h"
#include "CommandLine.h"

//The editing commands: as <author> add/insert/edit/delete/embed, show, authors, save, discard
class EditCommands {
public:
    EditCommands(Engine& world);

    void as(const CommandLine& cmd);
    void show(const CommandLine& cmd);
    void authors(const CommandLine& cmd);
    void save(const CommandLine& cmd);
    void discard(const CommandLine& cmd);

private:
    Engine& engine;

    void checkAsUsage(const CommandLine& cmd);
    std::string requireText(const CommandLine& cmd);
    int requireLine(long long number, const Document* doc);
    void checkLineLimit(const Document* doc);
    void stage(Document* doc, const Op& op);
};

#endif
