#ifndef filecommands_h
#define filecommands_h

#include "Engine.h"
#include "CommandLine.h"

//The explorer commands: pwd cd ls mkdir new open star unstar props rm bin restore emptybin
class FileCommands {
public:
    FileCommands(Engine& world);

    void pwd(const CommandLine& cmd);
    void cd(const CommandLine& cmd);
    void ls(const CommandLine& cmd);
    void mkdir(const CommandLine& cmd);
    void newDocument(const CommandLine& cmd);
    void open(const CommandLine& cmd);
    void star(const CommandLine& cmd);
    void unstar(const CommandLine& cmd);
    void props(const CommandLine& cmd);
    void rm(const CommandLine& cmd);
    void bin(const CommandLine& cmd);
    void restore(const CommandLine& cmd);
    void emptybin(const CommandLine& cmd);

private:
    Engine& engine;

    Document* requireFile(const std::string& path, const char* folderError);
    void checkNewName(const std::string& name);
    std::string fileRow(const Document* doc) const;
};

#endif
