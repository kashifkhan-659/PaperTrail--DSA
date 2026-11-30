#include "Console.h"
#include "CommandError.h"
#include "TextUtils.h"
#include "Fuzzer.h"
#include <fstream>

Console::Console(Engine& world, std::ostream& output, std::ostream& toolOutput, bool echoScripts)
    : exitRequested(false), stopRequested(false), answerOverride(nullptr), engine(world), out(output),
      toolOut(toolOutput), echo(echoScripts), scriptDepth(0), input(nullptr), files(world), edits(world),
      history(world), queries(world) {}

std::string Console::prompt() const {
    std::string docName = engine.current == nullptr ? "" : engine.current->name();
    return engine.explorer.breadcrumb(docName) + " $ ";
}

static std::string trimmed(const std::string& text) {
    int start = 0;
    int end = (int)text.size();
    while (start < end && (text[start] == ' ' || text[start] == '\t'))
        start++;
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t'))
        end--;
    return text.substr(start, end - start);
}

//Answers do not tick; in a script they are echoed after the question, like commands after the prompt
bool Console::readAnswer(std::string& answer) {
    if (input == nullptr)
        return false;
    out.flush();
    std::string line;
    while (std::getline(*input, line))
    {
        line = stripCarriageReturn(line);
        if (isSkippedLine(line))
            continue;
        if (echo && scriptDepth > 0)
            out << line << "\n";
        answer = trimmed(line);
        return true;
    }
    return false;
}

void Console::runInteractive(std::istream& in) {
    input = &in;
    std::string line;
    while (!exitRequested)
    {
        out << prompt();
        out.flush();
        //End of keyboard input counts as exit
        if (!std::getline(in, line))
        {
            out << "\n";
            return;
        }
        line = stripCarriageReturn(line);
        if (!isSkippedLine(line))
            executeLine(line);
    }
}

void Console::runTopScript(const std::string& path) {
    try {
        runScript(path);
    } catch (const CommandError& error) {
        out << "error: " << error.message << "\n";
    }
}

void Console::runScript(const std::string& path) {
    if (scriptDepth >= maxScriptDepth)
        throw CommandError("scripts nested too deeply");
    std::ifstream file(path.c_str());
    if (!file.is_open())
        throw CommandError("cannot open " + path);
    scriptDepth++;
    std::istream* outer = input;
    input = &file;
    std::string line;
    while (!exitRequested && std::getline(file, line))
    {
        line = stripCarriageReturn(line);
        if (isSkippedLine(line))
            continue;
        if (echo)
            out << prompt() << line << "\n";
        executeLine(line);
    }
    input = outer;
    scriptDepth--;
}

void Console::executeLine(const std::string& raw) {
    std::string line = stripCarriageReturn(raw);
    engine.advanceTick();
    CommandLine cmd;
    parseCommandLine(line, cmd);
    bool wasChecking = checker.enabled;
    try {
        dispatch(cmd, line);
    } catch (const CommandError& error) {
        out << "error: " << error.message << "\n";
    }
    //The check command itself is not counted (PRD 5.12); a run line counts once its script is done.
    //It counts only if the checker was on both when the line started and when it ended (D84).
    bool checkCommand = cmd.words.size() > 0 && cmd.words.get(0) == "check";
    if (!wasChecking || !checker.enabled || checkCommand || stopRequested)
        return;
    checker.commandsChecked++;
    std::string name;
    std::string detail;
    if (!checker.checkAll(engine, name, detail))
    {
        out.flush();
        toolOut << "INVARIANT FAILED: " << name << ": " << detail << "\n";
        stopRequested = true;
        exitRequested = true;
    }
}

void Console::check(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "check on|off");
    std::string mode = cmd.words.get(1);
    if (mode != "on" && mode != "off")
        throwUsage("check on|off");
    if (mode == "on" && !checker.enabled)
    {
        checker.enabled = true;
        checker.commandsChecked = 0;
    }
    else if (mode == "off" && checker.enabled)
    {
        printCheckSummary();
        checker.enabled = false;
        checker.clearCache();
    }
}

void Console::printCheckSummary() {
    out.flush();
    toolOut << "invariants: all ok (checked after " << plural(checker.commandsChecked, "command") << ")\n";
}

void Console::finish() {
    if (checker.enabled && !stopRequested)
        printCheckSummary();
}

void Console::dispatch(const CommandLine& cmd, const std::string& line) {
    if (cmd.words.size() == 0)
    {
        //Only quoted text on the line: report its first chunk as the command word
        std::string first;
        int i = 0;
        while (i < (int)line.size() && line[i] == ' ')
            i++;
        while (i < (int)line.size() && line[i] != ' ')
            first += line[i++];
        throw CommandError("unknown command \"" + first + "\"");
    }
    std::string word = cmd.words.get(0);
    if (word == "pwd")
        files.pwd(cmd);
    else if (word == "cd")
        files.cd(cmd);
    else if (word == "ls")
        files.ls(cmd);
    else if (word == "mkdir")
        files.mkdir(cmd);
    else if (word == "new")
        files.newDocument(cmd);
    else if (word == "open")
        files.open(cmd);
    else if (word == "star")
        files.star(cmd);
    else if (word == "unstar")
        files.unstar(cmd);
    else if (word == "props")
        files.props(cmd);
    else if (word == "rm")
        files.rm(cmd);
    else if (word == "bin")
        files.bin(cmd);
    else if (word == "restore")
        files.restore(cmd);
    else if (word == "emptybin")
        files.emptybin(cmd);
    else if (word == "as")
        edits.as(cmd);
    else if (word == "show")
        edits.show(cmd);
    else if (word == "authors")
        edits.authors(cmd);
    else if (word == "save")
        edits.save(cmd);
    else if (word == "discard")
        edits.discard(cmd);
    else if (word == "log")
        history.log(cmd);
    else if (word == "view")
        history.view(cmd);
    else if (word == "fork")
        history.fork(cmd);
    else if (word == "common")
        history.common(cmd);
    else if (word == "merge")
        history.merge(cmd, answerOverride != nullptr ? *answerOverride : *this);
    else if (word == "search")
        queries.search(cmd);
    else if (word == "backlinks")
        queries.backlinks(cmd);
    else if (word == "related")
        queries.related(cmd);
    else if (word == "broken")
        queries.broken(cmd);
    else if (word == "orphans")
        queries.orphans(cmd);
    else if (word == "similar")
        queries.similar(cmd);
    else if (word == "block")
        queries.block(cmd);
    else if (word == "unblock")
        queries.unblock(cmd);
    else if (word == "blocked")
        queries.blocked(cmd);
    else if (word == "fptest")
        queries.fptest(cmd);
    else if (word == "run")
    {
        requireWords(cmd, 2, 2, "run <file>");
        runScript(cmd.words.get(1));
    }
    else if (word == "check")
        check(cmd);
    else if (word == "fuzz")
        fuzz(cmd);
    else if (word == "exit")
    {
        requireWords(cmd, 1, 1, "exit");
        exitRequested = true;
    }
    else
        throw CommandError("unknown command \"" + word + "\"");
}

//A failed fuzz run stops this program too (D47)
void Console::fuzz(const CommandLine& cmd) {
    const char* usage = "fuzz <seed> <count>";
    requireWords(cmd, 3, 3, usage);
    long long seed = numberArgument(cmd, 1, usage);
    long long count = numberArgument(cmd, 2, usage);
    if (count > maxFuzzCommands)
        throwUsage(usage);
    out.flush();
    Fuzzer fuzzer(seed);
    if (!fuzzer.run(count, out, toolOut))
    {
        stopRequested = true;
        exitRequested = true;
    }
}
