#include "Console.h"
#include "CommandError.h"
#include "TextUtils.h"
#include <fstream>

Console::Console(Engine& world, std::ostream& output, bool echoScripts)
    : exitRequested(false), engine(world), out(output), echo(echoScripts), scriptDepth(0), files(world) {}

std::string Console::prompt() const {
    std::string docName = engine.current == nullptr ? "" : engine.current->name();
    return engine.explorer.breadcrumb(docName) + " $ ";
}

void Console::runInteractive(std::istream& in) {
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

void Console::checkAsCommand(const CommandLine& cmd) {
    const char* general = "as <author> add|insert|edit|delete|embed ...";
    if (cmd.words.size() < 3)
        throwUsage(general);
    std::string action = cmd.words.get(2);
    if (action == "delete")
    {
        const char* usage = "as <author> delete <n>";
        requireWords(cmd, 4, 4, usage);
        numberArgument(cmd, 3, usage);
        return;
    }
    if (action == "embed")
    {
        requireWords(cmd, 4, 4, "as <author> embed <name>");
        return;
    }
    const char* usage = nullptr;
    int wordsBeforeText = 4;
    if (action == "add")
    {
        usage = "as <author> add \"text\"";
        wordsBeforeText = 3;
    }
    else if (action == "insert")
        usage = "as <author> insert <n> \"text\"";
    else if (action == "edit")
        usage = "as <author> edit <n> \"text\"";
    else
        throwUsage(general);

    int count = cmd.words.size();
    //Words but no quote is a text error (step 3b); nothing after the words is a usage error
    if (hasAnyQuote(cmd))
    {
        if (cmd.trailing || count != wordsBeforeText)
            throwUsage(usage);
    }
    else if (count <= wordsBeforeText)
        throwUsage(usage);
    if (wordsBeforeText == 4)
        numberArgument(cmd, 3, usage);
}

//Commands built in later steps: the word is known, the arguments are checked, then "not available yet"
bool Console::checkLaterCommand(const CommandLine& cmd) {
    std::string word = cmd.words.get(0);
    bool needsDocument = false;
    if (word == "as")
    {
        checkAsCommand(cmd);
        needsDocument = true;
    }
    else if (word == "show" || word == "authors" || word == "save" || word == "discard" || word == "log" ||
             word == "backlinks")
    {
        requireWords(cmd, 1, 1, word.c_str());
        needsDocument = true;
    }
    else if (word == "broken" || word == "orphans" || word == "blocked")
        requireWords(cmd, 1, 1, word.c_str());
    else if (word == "view")
    {
        const char* usage = "view <commit>";
        requireWords(cmd, 2, 2, usage);
        std::string commit = cmd.words.get(1);
        long long id = 0;
        if (commit.size() < 2 || commit[0] != 'c' || !parseCount(commit.substr(1), id))
            throwUsage(usage);
        needsDocument = true;
    }
    else if (word == "fork")
        requireWords(cmd, 3, 3, "fork <doc> <new-name>");
    else if (word == "common")
        requireWords(cmd, 3, 3, "common <doc1> <doc2>");
    else if (word == "merge")
    {
        const char* usage = "merge <incoming> into <current>";
        requireWords(cmd, 4, 4, usage);
        if (cmd.words.get(2) != "into")
            throwUsage(usage);
    }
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
