#include "QueryCommands.h"
#include "CommandError.h"
#include "TextUtils.h"

QueryCommands::QueryCommands(Engine& world) : engine(world) {}

void QueryCommands::search(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "search <word> or search <prefix>*");
    std::string term = toLowerString(cmd.words.get(1));
    bool isPrefix = term.size() > 1 && term[term.size() - 1] == '*';
    if (isPrefix)
        term = term.substr(0, term.size() - 1);
    if (!isWordToken(term))
        throw CommandError("search takes one word or a prefix ending in *");

    HashSet<unsigned long long> passed;
    int liveCount = 0;
    const DynamicArray<Posting>* postings = nullptr;
    DynamicArray<Posting> scanned;
    if (isPrefix)
    {
        engine.index.prefixScan(term, scanned);
        postings = &scanned;
    }
    else
    {
        //Filters first: when every live document rejects the word the tree is never read
        for (unsigned long long id = 1; id < engine.nextFileId; id++)
        {
            Document** doc = engine.documents.find(id);
            if (doc == nullptr || (*doc)->inBin)
                continue;
            liveCount++;
            if ((*doc)->head->filter.mightContain(term))
                passed.add(id);
        }
        if (passed.size() > 0)
            postings = engine.index.find(term);
    }

    int matches = 0;
    int documents = 0;
    unsigned long long lastFile = 0;
    for (int i = 0; postings != nullptr && i < postings->size(); i++)
    {
        const Posting& posting = postings->get(i);
        Document** doc = engine.documents.find(posting.fileId);
        if (doc == nullptr || (*doc)->inBin || (!isPrefix && !passed.contains(posting.fileId)))
            continue;
        //The index follows the saved text, so a staged delete leaves a posting with no line
        LineNode* line = (*doc)->text.find(posting.lineId);
        if (line == nullptr)
            continue;
        engine.out << engine.displayName(*doc) << ":" << (*doc)->text.lineNumberOf(posting.lineId) << " ["
                   << line->author << "] " << line->text << "\n";
        matches++;
        if (posting.fileId != lastFile)
            documents++;
        lastFile = posting.fileId;
    }
    if (matches == 0)
    {
        engine.out << "no matches\n";
        return;
    }
    engine.out << matches << (matches == 1 ? " match" : " matches") << " in " << plural(documents, "document")
               << " (bloom: ";
    if (isPrefix)
        engine.out << "skipped for prefix queries)\n";
    else
        engine.out << passed.size() << " of " << plural(liveCount, "document") << " passed)\n";
}
