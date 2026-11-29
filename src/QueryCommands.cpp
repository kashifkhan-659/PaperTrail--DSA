#include "QueryCommands.h"
#include "CommandError.h"
#include "TextUtils.h"
#include "Similarity.h"

const long long fptestMaxSize = 1000000;
const long long fptestMaxHashes = 64;
const long long fptestMaxItems = 1000000;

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

void QueryCommands::similar(const CommandLine& cmd) {
    const char* usage = "similar <k> [percent]";
    requireWords(cmd, 2, 3, usage);
    long long k = numberArgument(cmd, 1, usage);
    long long threshold = 80;
    if (cmd.words.size() == 3)
        threshold = numberArgument(cmd, 2, usage);
    if (k < 1 || threshold > 100)
        throwUsage(usage);
    Similarity::run(engine, (int)k, (int)threshold);
}

void QueryCommands::block(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "block <word>");
    std::string word = engine.blocklist.block(cmd.words.get(1));
    engine.out << "blocked " << word << "\n";
}

void QueryCommands::unblock(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "unblock <word>");
    std::string word = engine.blocklist.unblock(cmd.words.get(1));
    engine.out << "unblocked " << word << "\n";
}

void QueryCommands::blocked(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "blocked");
    DynamicArray<std::string> words;
    engine.blocklist.sortedWords(words);
    for (int i = 0; i < words.size(); i++)
        engine.out << words.get(i) << "\n";
    engine.out << "exact lookups avoided: " << engine.blocklist.avoidedLookups() << "\n";
}

void QueryCommands::fptest(const CommandLine& cmd) {
    const char* usage = "fptest <bloom|counting> <m> <k> <n>";
    requireWords(cmd, 5, 5, usage);
    std::string kind = cmd.words.get(1);
    if (kind != "bloom" && kind != "counting")
        throwUsage(usage);
    long long m = numberArgument(cmd, 2, usage);
    long long k = numberArgument(cmd, 3, usage);
    long long n = numberArgument(cmd, 4, usage);
    //Upper bounds keep one experiment to about a second and a megabyte (D83)
    if (m < 1 || k < 1 || m > fptestMaxSize || k > fptestMaxHashes || n > fptestMaxItems)
        throwUsage(usage);

    const int queries = 10000;
    int hits = 0;
    int saturated = 0;
    if (kind == "bloom")
    {
        BloomFilter filter((int)m, (int)k);
        for (long long i = 0; i < n; i++)
            filter.add("w" + std::to_string(i));
        for (int i = 0; i < queries; i++)
        {
            if (filter.mightContain("x" + std::to_string(i)))
                hits++;
        }
    }
    else
    {
        CountingBloomFilter filter((int)m, (int)k);
        for (long long i = 0; i < n; i++)
            filter.add("w" + std::to_string(i));
        for (int i = 0; i < queries; i++)
        {
            if (filter.mightContain("x" + std::to_string(i)))
                hits++;
        }
        saturated = filter.saturatedCount();
    }

    //The formula is the one place floats are used: (1 - e^(-kn/m))^k, in hundredths of a percent
    double rate = powInt(1 - expApprox(-(double)k * n / m), (int)k);
    long long formula = (long long)(rate * 10000 + 0.5);
    engine.out << "fptest " << kind << " m=" << m << " k=" << k << " n=" << n << "\n";
    engine.out << "formula  : " << padRight(formatHundredths(formula) + "%", 8) << "(1 - e^(-kn/m))^k\n";
    //Out of 10,000 queries each one is a hundredth of a percent
    engine.out << "measured : " << padRight(formatHundredths(hits) + "%", 8) << "(" << hits << " of " << queries
               << " queries answered \"probably present\")\n";
    if (kind == "counting")
        engine.out << "saturated counters: " << saturated << "\n";
}
