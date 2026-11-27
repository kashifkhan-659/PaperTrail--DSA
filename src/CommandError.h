#ifndef commanderror_h
#define commanderror_h

#include <string>

//Thrown by any failing command and caught only in Console::executeLine
struct CommandError {
    std::string message;
    CommandError(const std::string& text) : message(text) {}
};

#endif
