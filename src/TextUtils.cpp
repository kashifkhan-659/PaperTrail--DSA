#include "TextUtils.h"

bool isLetterOrDigit(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

char toLowerAscii(char c) {
    if (c >= 'A' && c <= 'Z')
        return (char)(c - 'A' + 'a');
    return c;
}

std::string toLowerString(const std::string& text) {
    std::string lower = text;
    int length = (int)lower.size();
    for (int i = 0; i < length; i++)
        lower[i] = toLowerAscii(lower[i]);
    return lower;
}

void tokenize(const std::string& line, DynamicArray<std::string>& out) {
    std::string token;
    int length = (int)line.size();
    for (int i = 0; i < length; i++)
    {
        if (isLetterOrDigit(line[i]))
            token += toLowerAscii(line[i]);
        else if (!token.empty())
        {
            out.push(token);
            token.clear();
        }
    }
    if (!token.empty())
        out.push(token);
}

void distinctTokens(const std::string& line, DynamicArray<std::string>& out) {
    DynamicArray<std::string> all;
    tokenize(line, all);
    int start = out.size();
    for (int i = 0; i < all.size(); i++)
    {
        //A 200-character line has at most 100 tokens, so a plain scan is enough
        bool seen = false;
        for (int j = start; j < out.size() && !seen; j++)
            seen = out.get(j) == all.get(i);
        if (!seen)
            out.push(all.get(i));
    }
}

int compareIgnoreCase(const std::string& a, const std::string& b) {
    int length = (int)(a.size() < b.size() ? a.size() : b.size());
    for (int i = 0; i < length; i++)
    {
        unsigned char x = toLowerAscii(a[i]);
        unsigned char y = toLowerAscii(b[i]);
        if (x != y)
            return x < y ? -1 : 1;
    }
    if (a.size() == b.size())
        return 0;
    return a.size() < b.size() ? -1 : 1;
}

bool isValidName(const std::string& name) {
    int length = (int)name.size();
    if (length < 1 || length > 32 || name == "." || name == "..")
        return false;
    for (int i = 0; i < length; i++)
    {
        char c = name[i];
        if (!isLetterOrDigit(c) && c != '.' && c != '_' && c != '-')
            return false;
    }
    return true;
}

bool isValidAuthor(const std::string& author) {
    return author.size() <= 16 && isWordToken(author);
}

bool isWordToken(const std::string& word) {
    int length = (int)word.size();
    if (length == 0)
        return false;
    for (int i = 0; i < length; i++)
    {
        if (!isLetterOrDigit(word[i]))
            return false;
    }
    return true;
}

bool parseCount(const std::string& text, long long& value) {
    if (text.empty())
        return false;
    long long number = 0;
    int length = (int)text.size();
    for (int i = 0; i < length; i++)
    {
        if (text[i] < '0' || text[i] > '9')
            return false;
        number = number * 10 + (text[i] - '0');
        if (number > 999999999)
            return false;
    }
    value = number;
    return true;
}

std::string extensionOf(const std::string& name) {
    for (int i = (int)name.size() - 1; i >= 0; i--)
    {
        if (name[i] == '.')
            return name.substr(i + 1);
    }
    return "";
}

std::string padRight(const std::string& text, int width) {
    if ((int)text.size() >= width)
        return text + " ";
    return text + std::string(width - (int)text.size(), ' ');
}

std::string padLeft(const std::string& text, int width) {
    if ((int)text.size() >= width)
        return text;
    return std::string(width - (int)text.size(), ' ') + text;
}

std::string plural(long long count, const std::string& word) {
    if (count == 1)
        return "1 " + word;
    return std::to_string(count) + " " + word + "s";
}

int roundPercent(long long num, long long den) {
    //Whole percent with halves rounded up, all in integers
    return (int)((200 * num + den) / (2 * den));
}

std::string formatHundredths(long long hundredths) {
    long long cents = hundredths % 100;
    std::string digits = std::to_string(cents);
    if (cents < 10)
        digits = "0" + digits;
    return std::to_string(hundredths / 100) + "." + digits;
}

double expApprox(double x) {
    //Halve x until it is small, sum the Taylor series, then square back up once per halving
    int halvings = 0;
    while (x >= 0.5 || x <= -0.5)
    {
        x = x / 2;
        halvings++;
    }
    double sum = 1;
    double term = 1;
    for (int n = 1; n <= 20; n++)
    {
        term = term * x / n;
        sum += term;
    }
    for (int i = 0; i < halvings; i++)
        sum = sum * sum;
    return sum;
}

double powInt(double base, int exponent) {
    double result = 1;
    for (int i = 0; i < exponent; i++)
        result *= base;
    return result;
}
