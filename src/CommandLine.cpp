#include "CommandLine.h"
#include "CommandError.h"
#include "TextUtils.h"

void parseCommandLine(const std::string& line, CommandLine& cmd) {
    int length = (int)line.size();
    int i = 0;
    std::string word;
    while (i < length && line[i] != '"')
    {
        if (line[i] == ' ')
        {
            if (!word.empty())
                cmd.words.push(word);
            word.clear();
        }
        else
            word += line[i];
        i++;
    }
    if (!word.empty())
        cmd.words.push(word);
    if (i == length)
        return;

    //From the opening quote to the first quote that is not escaped
    i++;
    bool closed = false;
    while (i < length && !closed)
    {
        if (line[i] == '\\' && i + 1 < length && line[i + 1] == '"')
        {
            cmd.text += '"';
            i += 2;
        }
        else if (line[i] == '"')
        {
            closed = true;
            i++;
        }
        else
        {
            cmd.text += line[i];
            i++;
        }
    }
    if (!closed)
    {
        cmd.badQuote = true;
        cmd.text.clear();
        return;
    }
    cmd.hasText = true;
    for (; i < length; i++)
    {
        if (line[i] != ' ')
            cmd.trailing = true;
    }
}

bool isSkippedLine(const std::string& line) {
    int length = (int)line.size();
    for (int i = 0; i < length; i++)
    {
        if (line[i] == '#')
            return true;
        if (line[i] != ' ' && line[i] != '\t')
            return false;
    }
    return true;
}

std::string stripCarriageReturn(const std::string& line) {
    if (!line.empty() && line[line.size() - 1] == '\r')
        return line.substr(0, line.size() - 1);
    return line;
}

bool hasAnyQuote(const CommandLine& cmd) {
    return cmd.hasText || cmd.badQuote;
}

void throwUsage(const char* usage) {
    throw CommandError(std::string("usage: ") + usage);
}

void requireWords(const CommandLine& cmd, int fewest, int most, const char* usage) {
    int count = cmd.words.size();
    if (hasAnyQuote(cmd) || count < fewest || count > most)
        throwUsage(usage);
}

long long numberArgument(const CommandLine& cmd, int index, const char* usage) {
    long long value = 0;
    if (!parseCount(cmd.words.get(index), value))
        throwUsage(usage);
    return value;
}
