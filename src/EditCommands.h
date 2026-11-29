#ifndef editcommands_h
#define editcommands_h

#include "Engine.h"
#include "CommandLine.h"

const int maxEmbedLevels = 8;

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
    void checkLength(const std::string& text);
    void embed(Document* doc, const std::string& author, const std::string& target);
    void expandEmbeds(const Document* doc, const std::string& text, int level,
                      HashSet<unsigned long long>& expanding);
    int requireLine(long long number, const Document* doc);
    void checkLineLimit(const Document* doc);
    void stage(Document* doc, const Op& op);
};

#endif
