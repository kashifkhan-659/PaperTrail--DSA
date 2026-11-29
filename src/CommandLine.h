#ifndef commandline_h
#define commandline_h

#include <string>
#include "DynamicArray.h"

//One command line split into words, plus the quoted text if there was one
struct CommandLine {
    DynamicArray<std::string> words;   //Split on spaces, up to the first double quote
    bool hasText = false;              //A quoted string was found and closed
    bool badQuote = false;             //A quote was opened and never closed
    bool trailing = false;             //Something after the closing quote
    std::string text;                  //Unescaped (\" -> ")
};

void parseCommandLine(const std::string& line, CommandLine& cmd);

//Blank lines and # lines are skipped by the console: no echo, no tick
bool isSkippedLine(const std::string& line);
std::string stripCarriageReturn(const std::string& line);

//Argument checks shared by every command class; each throws "usage: <usage>" on failure
bool hasAnyQuote(const CommandLine& cmd);
void requireWords(const CommandLine& cmd, int fewest, int most, const char* usage);
long long numberArgument(const CommandLine& cmd, int index, const char* usage);
void throwUsage(const char* usage);

#endif
