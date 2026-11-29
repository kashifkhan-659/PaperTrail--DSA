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

std::string QueryCommands::nameOf(unsigned long long fileId) const {
    return engine.displayName(*engine.documents.find(fileId));
}

void QueryCommands::backlinks(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "backlinks");
    Document* doc = engine.requireOpenDocument();
    const DynamicArray<Edge>& in = engine.links.vertex(doc->fileId)->in;
    for (int i = 0; i < in.size(); i++)
        engine.out << nameOf(in.get(i).other) << "\n";
}

void QueryCommands::related(const CommandLine& cmd) {
    const char* usage = "related <h>";
    requireWords(cmd, 2, 2, usage);
    long long hops = numberArgument(cmd, 1, usage);
    Document* doc = engine.requireOpenDocument();
    DynamicArray<unsigned long long> order;
    DynamicArray<int> distance;
    engine.links.bfs(doc->fileId, (int)hops, order, distance);
    for (int i = 0; i < order.size(); i++)
        engine.out << distance.get(i) << " " << nameOf(order.get(i)) << "\n";
}

void QueryCommands::printBroken(const Document* doc, const DocGraph& graph, const char* kind) {
    const DynamicArray<PendingRef>& unresolved = graph.vertex(doc->fileId)->unresolved;
    for (int i = 0; i < unresolved.size(); i++)
        engine.out << engine.displayName(doc) << " -> " << engine.displayPath(unresolved.get(i).path) << " (" << kind
                   << ")\n";
}

void QueryCommands::broken(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "broken");
    for (unsigned long long id = 1; id < engine.nextFileId; id++)
    {
        Document** doc = engine.documents.find(id);
        if (doc == nullptr || (*doc)->inBin)
            continue;
        printBroken(*doc, engine.links, "link");
        printBroken(*doc, engine.embeds, "embed");
    }
}

void QueryCommands::orphans(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "orphans");
    for (unsigned long long id = 1; id < engine.nextFileId; id++)
    {
        Document** doc = engine.documents.find(id);
        if (doc != nullptr && !(*doc)->inBin && engine.links.vertex(id)->in.size() == 0)
            engine.out << engine.displayName(*doc) << "\n";
    }
}
