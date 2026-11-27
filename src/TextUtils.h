#ifndef textutils_h
#define textutils_h

#include <string>
#include "DynamicArray.h"

bool isLetterOrDigit(char c);
char toLowerAscii(char c);
std::string toLowerString(const std::string& text);

//Both append to out. A token is a maximal run of letters and digits, lowercased.
//The distinct version keeps only the first appearance of each token in the line.
void tokenize(const std::string& line, DynamicArray<std::string>& out);
void distinctTokens(const std::string& line, DynamicArray<std::string>& out);

int compareIgnoreCase(const std::string& a, const std::string& b);
bool isValidName(const std::string& name);
bool isValidAuthor(const std::string& author);
bool isWordToken(const std::string& word);
bool parseCount(const std::string& text, long long& value);
std::string extensionOf(const std::string& name);

std::string padRight(const std::string& text, int width);
std::string padLeft(const std::string& text, int width);
std::string plural(long long count, const std::string& word);
int roundPercent(long long num, long long den);
std::string formatHundredths(long long hundredths);

double expApprox(double x);
double powInt(double base, int exponent);

#endif
