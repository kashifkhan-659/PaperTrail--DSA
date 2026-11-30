#ifndef blocklist_h
#define blocklist_h

#include <string>
#include "Bloom.h"
#include "HashMap.h"
#include "DynamicArray.h"

//Blocked words: the counting filter answers "surely not" fast, the exact set decides the rest
class Blocklist {
public:
    Blocklist();
    Blocklist(const Blocklist&) = delete;
    Blocklist& operator=(const Blocklist&) = delete;

    //Both lowercase the word first and throw the PRD errors
    std::string block(const std::string& word);
    std::string unblock(const std::string& word);
    //Only edit warnings count the lookups the filter saved
    bool isBlocked(const std::string& token, bool countAvoided);
    void sortedWords(DynamicArray<std::string>& out) const;

    long long avoidedLookups() const;
    const CountingBloomFilter& counters() const;

private:
    CountingBloomFilter filter;
    HashSet<std::string> words;
    long long avoided;
};

#endif
