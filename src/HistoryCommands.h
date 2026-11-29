#ifndef historycommands_h
#define historycommands_h

#include "Engine.h"
#include "CommandLine.h"

class AnswerSource;

//The history commands: log, view, fork, common (merge comes in step 4a)
class HistoryCommands {
public:
    HistoryCommands(Engine& world);

    void log(const CommandLine& cmd);
    void view(const CommandLine& cmd);
    void fork(const CommandLine& cmd);
    void common(const CommandLine& cmd);
    void merge(const CommandLine& cmd, AnswerSource& answers);

private:
    Engine& engine;

    std::string logLine(const Commit* commit) const;
    std::string aheadLine(const Document* doc, DynamicArray<Commit*>& ahead) const;
};

#endif
