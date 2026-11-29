#ifndef console_h
#define console_h

#include <iostream>
#include <string>
#include "Engine.h"
#include "CommandLine.h"
#include "FileCommands.h"
#include "EditCommands.h"
#include "HistoryCommands.h"
#include "QueryCommands.h"
#include "Merger.h"

const int maxScriptDepth = 16;

//Reads command lines from the keyboard or scripts, ticks, dispatches and prints every error
class Console : public AnswerSource {
public:
    Console(Engine& world, std::ostream& output, bool echoScripts);
    Console(const Console&) = delete;
    Console& operator=(const Console&) = delete;

    void runInteractive(std::istream& in);
    //The script named on the command line; a missing file prints the error here
    void runTopScript(const std::string& path);
    void executeLine(const std::string& raw);
    std::string prompt() const;
    //Next line of the current input that is not blank or a comment; false at its end
    bool readAnswer(std::string& answer) override;

    bool exitRequested;

private:
    Engine& engine;
    std::ostream& out;
    bool echo;
    int scriptDepth;
    std::istream* input;   //Keyboard or the innermost script; merge answers come from here
    FileCommands files;
    EditCommands edits;
    HistoryCommands history;
    QueryCommands queries;

    void runScript(const std::string& path);
    void dispatch(const CommandLine& cmd, const std::string& line);
    bool checkLaterCommand(const CommandLine& cmd);
};

#endif
