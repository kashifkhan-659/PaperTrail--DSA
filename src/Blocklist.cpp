#include "Blocklist.h"
#include "CommandError.h"
#include "Sort.h"
#include "TextUtils.h"

Blocklist::Blocklist() : filter(blocklistCounters, blocklistHashes), avoided(0) {}

static std::string checkedWord(const std::string& word) {
    if (!isWordToken(word))
        throw CommandError("a blocked word may contain only letters and digits");
    return toLowerString(word);
}

std::string Blocklist::block(const std::string& word) {
    std::string lower = checkedWord(word);
    if (words.contains(lower))
        throw CommandError(lower + " is already blocked");
    words.add(lower);
    filter.add(lower);
    return lower;
}

std::string Blocklist::unblock(const std::string& word) {
    std::string lower = checkedWord(word);
    if (!words.contains(lower))
        throw CommandError(lower + " is not blocked");
    words.remove(lower);
    filter.remove(lower);
    return lower;
}

bool Blocklist::isBlocked(const std::string& token, bool countAvoided) {
    if (!filter.mightContain(token))
    {
        if (countAvoided)
            avoided++;
        return false;
    }
    return words.contains(token);
}

static int compareWords(const std::string& a, const std::string& b) {
    return a.compare(b);
}

void Blocklist::sortedWords(DynamicArray<std::string>& out) const {
    words.collect(out);
    stableSort(out, compareWords, false);
}

long long Blocklist::avoidedLookups() const {
    return avoided;
}

const CountingBloomFilter& Blocklist::counters() const {
    return filter;
}
