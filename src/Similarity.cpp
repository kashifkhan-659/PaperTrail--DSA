#include "Similarity.h"
#include "MinHeap.h"
#include "TextUtils.h"

const int shingleWidth = 3;
const int bitsPerShingle = 10;
const int shingleHashes = 7;

//One document's distinct shingles, as a list to walk, a set to check exactly and a filter to estimate
struct ShingleSet {
    unsigned long long fileId;
    DynamicArray<std::string> shingles;
    HashSet<std::string> exact;
    BloomFilter* filter;

    ShingleSet() : fileId(0), filter(nullptr) {}
    ~ShingleSet() {
        delete filter;
    }
    ShingleSet(const ShingleSet&) = delete;
    ShingleSet& operator=(const ShingleSet&) = delete;
};

static void buildShingles(const Document* doc, ShingleSet& set) {
    DynamicArray<std::string> tokens;
    for (LineNode* line = doc->text.first(); line != nullptr; line = LineTree::next(line))
        tokenize(line->text, tokens);
    for (int i = 0; i + shingleWidth <= tokens.size(); i++)
    {
        std::string shingle = tokens.get(i) + " " + tokens.get(i + 1) + " " + tokens.get(i + 2);
        if (set.exact.add(shingle))
            set.shingles.push(shingle);
    }
    if (set.shingles.size() > 0)
    {
        set.filter = new BloomFilter(bitsPerShingle * set.shingles.size(), shingleHashes);
        for (int i = 0; i < set.shingles.size(); i++)
            set.filter->add(set.shingles.get(i));
    }
}

//Shingles of a that the other document reports (by its filter, and by its exact set)
static void contained(const ShingleSet& a, const ShingleSet& b, long long& estimate, long long& exact) {
    estimate = 0;
    exact = 0;
    for (int i = 0; i < a.shingles.size(); i++)
    {
        if (b.filter->mightContain(a.shingles.get(i)))
            estimate++;
        if (b.exact.contains(a.shingles.get(i)))
            exact++;
    }
}

//True when p/q is larger than r/s
static bool largerFraction(long long p, long long q, long long r, long long s) {
    return p * s > r * q;
}

static bool lessSimilar(const SimilarPair& x, const SimilarPair& y) {
    if (largerFraction(y.num, y.den, x.num, x.den))
        return true;
    if (largerFraction(x.num, x.den, y.num, y.den))
        return false;
    //Equal scores: the pair visited later counts as smaller
    return x.visit > y.visit;
}

void Similarity::run(Engine& engine, int k, int threshold) {
    DynamicArray<ShingleSet*> sets;
    for (unsigned long long id = 1; id < engine.nextFileId; id++)
    {
        Document** doc = engine.documents.find(id);
        if (doc == nullptr || (*doc)->inBin)
            continue;
        ShingleSet* set = new ShingleSet();
        set->fileId = id;
        buildShingles(*doc, *set);
        if (set->shingles.size() == 0)
            delete set;
        else
            sets.push(set);
    }

    MinHeap<SimilarPair> best(k, lessSimilar);
    long long visit = 0;
    for (int i = 0; i < sets.size(); i++)
    {
        for (int j = i + 1; j < sets.size(); j++)
        {
            SimilarPair pair;
            pair.a = sets.get(i)->fileId;
            pair.b = sets.get(j)->fileId;
            pair.visit = visit++;
            long long aEstimate = 0;
            long long aExact = 0;
            long long bEstimate = 0;
            long long bExact = 0;
            contained(*sets.get(i), *sets.get(j), aEstimate, aExact);
            contained(*sets.get(j), *sets.get(i), bEstimate, bExact);
            long long aSize = sets.get(i)->shingles.size();
            long long bSize = sets.get(j)->shingles.size();
            //Each column takes its larger direction
            pair.num = aEstimate;
            pair.den = aSize;
            if (largerFraction(bEstimate, bSize, aEstimate, aSize))
            {
                pair.num = bEstimate;
                pair.den = bSize;
            }
            pair.exactNum = aExact;
            pair.exactDen = aSize;
            if (largerFraction(bExact, bSize, aExact, aSize))
            {
                pair.exactNum = bExact;
                pair.exactDen = bSize;
            }
            if (pair.num * 100 >= threshold * pair.den)
                best.offer(pair);
        }
    }
    for (int i = 0; i < sets.size(); i++)
        delete sets.get(i);

    if (best.size() == 0)
    {
        engine.out << "no pairs at or above " << threshold << "%\n";
        return;
    }
    //The heap gives the smallest first, so the report fills from the bottom
    DynamicArray<SimilarPair> ranked;
    while (best.size() > 0)
        ranked.push(best.pop());
    engine.out << "rank  A            B               bloom  exact  note\n";
    for (int i = ranked.size() - 1; i >= 0; i--)
    {
        const SimilarPair& pair = ranked.get(i);
        Document* a = *engine.documents.find(pair.a);
        Document* b = *engine.documents.find(pair.b);
        engine.out << padRight(std::to_string(ranked.size() - i), 6) << padRight(engine.displayName(a), 13)
                   << padRight(engine.displayName(b), 16)
                   << padLeft(std::to_string(roundPercent(pair.num, pair.den)) + "%", 5) << "  "
                   << padLeft(std::to_string(roundPercent(pair.exactNum, pair.exactDen)) + "%", 5);
        DynamicArray<Commit*> aheadA;
        DynamicArray<Commit*> aheadB;
        Commit* ancestor = engine.dag.lowestCommonAncestor(a->head, b->head, aheadA, aheadB);
        if (ancestor != nullptr)
            engine.out << "  fork-related (LCA c" << ancestor->id << ")";
        engine.out << "\n";
    }
}
