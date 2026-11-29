#ifndef commitdag_h
#define commitdag_h

#include "RingQueue.h"
#include "Operation.h"
#include "Bloom.h"
#include "HashMap.h"
#include "Stack.h"

struct Commit {
    Commit(unsigned long long commitId, long long createdAt);
    Commit(unsigned long long commitId, long long createdAt, const BloomFilter& startFilter);
    Commit(const Commit&) = delete;
    Commit& operator=(const Commit&) = delete;

    unsigned long long id;
    Commit* parent1;
    Commit* parent2;          //Only merge commits
    long long tick;
    int depth;                //Root 0, else 1 + larger parent depth
    RingQueue<Op> ops;        //Immutable after creation, read with get(i)
    BloomFilter filter;
    int refCount;             //Child commits + document heads
};

//Owns every commit. A commit lives while a child commit or a document head points at it.
class CommitDag {
public:
    CommitDag();
    ~CommitDag();
    CommitDag(const CommitDag&) = delete;
    CommitDag& operator=(const CommitDag&) = delete;

    Commit* createRoot(long long tick);
    //The filter starts as a copy of the parent's and gets the tokens of every inserted and edited text
    Commit* createCommit(Commit* parent, const RingQueue<Op>& ops, long long tick);

    void addRef(Commit* commit);
    //At 0 the commit is freed and its parents lose one reference each, cascading
    void release(Commit* commit);

    Commit* find(unsigned long long id) const;
    int commitCount() const;

    unsigned long long nextCommitId;

private:
    HashMap<unsigned long long, Commit*> commits;

    Commit* remember(Commit* commit);
};

#endif
