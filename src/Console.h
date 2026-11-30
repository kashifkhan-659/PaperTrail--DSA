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
#include "Checker.h"

const int maxScriptDepth = 16;
const long long maxFuzzCommands = 100000;   //D85

//Reads command lines from the keyboard or scripts, ticks, dispatches and prints every error
class Console : public AnswerSource {
public:
    //Invariant failures and the checker summary go to toolOutput
    Console(Engine& world, std::ostream& output, std::ostream& toolOutput, bool echoScripts);
    Console(const Console&) = delete;
    Console& operator=(const Console&) = delete;

    void runInteractive(std::istream& in);
    //The script named on the command line; a missing file prints the error here
    void runTopScript(const std::string& path);
    void executeLine(const std::string& raw);
    std::string prompt() const;
    //Next line of the current input that is not blank or a comment; false at its end
    bool readAnswer(std::string& answer) override;
    //The checker summary at the end of the program, if the checker is on
    void finish();

    bool exitRequested;
    bool stopRequested;   //An invariant failed (D47)
    InvariantChecker checker;
    AnswerSource* answerOverride;   //Merge answers come from here instead of the input when set (the fuzzer)

private:
    Engine& engine;
    std::ostream& out;
    std::ostream& toolOut;
    bool echo;
    int scriptDepth;
    std::istream* input;   //Keyboard or the innermost script; merge answers come from here
    FileCommands files;
    EditCommands edits;
    HistoryCommands history;
    QueryCommands queries;

    void runScript(const std::string& path);
    void dispatch(const CommandLine& cmd, const std::string& line);
    void check(const CommandLine& cmd);
    void printCheckSummary();
    void fuzz(const CommandLine& cmd);
};

#endif
