#include "CommitDag.h"
#include "TextUtils.h"

Commit::Commit(unsigned long long commitId, long long createdAt)
    : id(commitId), parent1(nullptr), parent2(nullptr), tick(createdAt), depth(0),
      filter(commitBloomBits, commitBloomHashes), refCount(0), stampA(0), stampB(0) {}

Commit::Commit(unsigned long long commitId, long long createdAt, const BloomFilter& startFilter)
    : id(commitId), parent1(nullptr), parent2(nullptr), tick(createdAt), depth(0), filter(startFilter),
      refCount(0), stampA(0), stampB(0) {}

CommitDag::CommitDag() : nextCommitId(1), traversal(0) {}

CommitDag::~CommitDag() {
    DynamicArray<unsigned long long> ids;
    commits.collectKeys(ids);
    for (int i = 0; i < ids.size(); i++)
        delete *commits.find(ids.get(i));
}

Commit* CommitDag::remember(Commit* commit) {
    commits.put(commit->id, commit);
    nextCommitId++;
    return commit;
}

Commit* CommitDag::createRoot(long long tick) {
    return remember(new Commit(nextCommitId, tick));
}

Commit* CommitDag::createCommit(Commit* parent, const RingQueue<Op>& ops, long long tick) {
    Commit* commit = remember(new Commit(nextCommitId, tick, parent->filter));
    commit->parent1 = parent;
    commit->depth = parent->depth + 1;
    commit->ops = ops;
    for (int i = 0; i < ops.size(); i++)
    {
        const Op& op = ops.get(i);
        if (op.type == OpType::deleteLine)
            continue;
        DynamicArray<std::string> tokens;
        tokenize(op.newText, tokens);
        for (int j = 0; j < tokens.size(); j++)
            commit->filter.add(tokens.get(j));
    }
    addRef(parent);
    return commit;
}

Commit* CommitDag::createMerge(Commit* parent1, Commit* parent2, const RingQueue<Op>& ops, long long tick) {
    Commit* commit = createCommit(parent1, ops, tick);
    commit->parent2 = parent2;
    commit->filter.orWith(parent2->filter);
    if (parent2->depth >= parent1->depth)
        commit->depth = parent2->depth + 1;
    addRef(parent2);
    return commit;
}

void CommitDag::addRef(Commit* commit) {
    commit->refCount++;
}

void CommitDag::release(Commit* commit) {
    if (commit == nullptr)
        return;
    //A stack instead of recursion, a long history would be a deep call chain
    Stack<Commit*> pending;
    pending.push(commit);
    while (!pending.isEmpty())
    {
        Commit* top = pending.pop();
        top->refCount--;
        if (top->refCount > 0)
            continue;
        if (top->parent1 != nullptr)
            pending.push(top->parent1);
        if (top->parent2 != nullptr)
            pending.push(top->parent2);
        commits.remove(top->id);
        delete top;
    }
}

void CommitDag::stampAncestors(Commit* head, bool sideA, DynamicArray<Commit*>& visited) {
    Stack<Commit*> pending;
    pending.push(head);
    while (!pending.isEmpty())
    {
        Commit* top = pending.pop();
        unsigned int& stamp = sideA ? top->stampA : top->stampB;
        if (stamp == traversal)
            continue;
        stamp = traversal;
        visited.push(top);
        if (top->parent1 != nullptr)
            pending.push(top->parent1);
        if (top->parent2 != nullptr)
            pending.push(top->parent2);
    }
}

Commit* CommitDag::lowestCommonAncestor(Commit* a, Commit* b, DynamicArray<Commit*>& aheadA,
                                        DynamicArray<Commit*>& aheadB) {
    traversal++;
    DynamicArray<Commit*> visitedA;
    DynamicArray<Commit*> visitedB;
    stampAncestors(a, true, visitedA);
    stampAncestors(b, false, visitedB);
    Commit* best = nullptr;
    for (int i = 0; i < visitedA.size(); i++)
    {
        Commit* commit = visitedA.get(i);
        if (commit->stampB != traversal)
            aheadA.push(commit);
        else if (best == nullptr || commit->depth > best->depth ||
                 (commit->depth == best->depth && commit->id < best->id))
            best = commit;
    }
    for (int i = 0; i < visitedB.size(); i++)
    {
        if (visitedB.get(i)->stampA != traversal)
            aheadB.push(visitedB.get(i));
    }
    return best;
}

bool CommitDag::isAncestor(Commit* x, Commit* head) {
    traversal++;
    DynamicArray<Commit*> visited;
    stampAncestors(head, true, visited);
    return x->stampA == traversal;
}

Commit* CommitDag::find(unsigned long long id) const {
    Commit* const* commit = commits.find(id);
    if (commit == nullptr)
        return nullptr;
    return *commit;
}

int CommitDag::commitCount() const {
    return commits.size();
}
