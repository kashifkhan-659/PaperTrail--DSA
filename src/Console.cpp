#include "Console.h"
#include "CommandError.h"
#include "TextUtils.h"
#include <fstream>

Console::Console(Engine& world, std::ostream& output, bool echoScripts)
    : exitRequested(false), engine(world), out(output), echo(echoScripts), scriptDepth(0), input(nullptr),
      files(world), edits(world), history(world) {}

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
    try {
        dispatch(cmd, line);
    } catch (const CommandError& error) {
        out << "error: " << error.message << "\n";
    }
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
        history.merge(cmd, *this);
    else if (word == "run")
    {
        requireWords(cmd, 2, 2, "run <file>");
        runScript(cmd.words.get(1));
    }
    else if (word == "exit")
    {
        requireWords(cmd, 1, 1, "exit");
        exitRequested = true;
    }
    else if (!checkLaterCommand(cmd))
        throw CommandError("unknown command \"" + word + "\"");
}

//Commands built in later steps: the word is known, the arguments are checked, then "not available yet"
bool Console::checkLaterCommand(const CommandLine& cmd) {
    std::string word = cmd.words.get(0);
    bool needsDocument = false;
    if (word == "backlinks")
    {
        requireWords(cmd, 1, 1, word.c_str());
        needsDocument = true;
    }
    else if (word == "broken" || word == "orphans" || word == "blocked")
        requireWords(cmd, 1, 1, word.c_str());
    else if (word == "search")
        requireWords(cmd, 2, 2, "search <word> or search <prefix>*");
    else if (word == "related")
    {
        requireWords(cmd, 2, 2, "related <h>");
        numberArgument(cmd, 1, "related <h>");
        needsDocument = true;
    }
    else if (word == "similar")
    {
        const char* usage = "similar <k> [percent]";
        requireWords(cmd, 2, 3, usage);
        if (numberArgument(cmd, 1, usage) < 1)
            throwUsage(usage);
        if (cmd.words.size() == 3 && numberArgument(cmd, 2, usage) > 100)
            throwUsage(usage);
    }
    else if (word == "block")
        requireWords(cmd, 2, 2, "block <word>");
    else if (word == "unblock")
        requireWords(cmd, 2, 2, "unblock <word>");
    else if (word == "fptest")
    {
        const char* usage = "fptest <bloom|counting> <m> <k> <n>";
        requireWords(cmd, 5, 5, usage);
        std::string kind = cmd.words.get(1);
        if (kind != "bloom" && kind != "counting")
            throwUsage(usage);
        if (numberArgument(cmd, 2, usage) < 1 || numberArgument(cmd, 3, usage) < 1)
            throwUsage(usage);
        numberArgument(cmd, 4, usage);
    }
    else if (word == "check")
    {
        requireWords(cmd, 2, 2, "check on|off");
        if (cmd.words.get(1) != "on" && cmd.words.get(1) != "off")
            throwUsage("check on|off");
    }
    else if (word == "fuzz")
    {
        const char* usage = "fuzz <seed> <count>";
        requireWords(cmd, 3, 3, usage);
        numberArgument(cmd, 1, usage);
        numberArgument(cmd, 2, usage);
    }
    else
        return false;
    if (needsDocument)
        engine.requireOpenDocument();
    throw CommandError("not available yet");
}
