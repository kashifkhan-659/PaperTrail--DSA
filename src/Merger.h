#ifndef merger_h
#define merger_h

#include <string>
#include "Engine.h"

//Where conflict answers come from: the console, or the fuzzer later on
class AnswerSource {
public:
    virtual ~AnswerSource() {}
    virtual bool readAnswer(std::string& answer) = 0;   //False when input has ended
};

struct TouchInfo {
    bool edited = false;
    bool deleted = false;
    unsigned long long deletePrev = 0;   //Line above it in the target's newest DeleteLine
};

//One merge: replays the incoming ops on a copy of the target, which only changes once everything worked
class Merger {
public:
    Merger(Engine& world, AnswerSource& source);
    Merger(const Merger&) = delete;
    Merger& operator=(const Merger&) = delete;

    void run(Document* incoming, Document* target);

private:
    Engine& engine;
    AnswerSource& answers;
    DocText working;
    HashMap<unsigned long long, TouchInfo> touched;   //Lines the target edited or deleted since the LCA
    HashMap<unsigned long long, bool> answered;   //True when the line's conflict was answered take
    RingQueue<Op> applied;
    bool aborted;
    int skipped;
    int kept;
    int noted;

    void replay(const Op& op);
    void replayInsert(const Op& op);
    void replayDelete(const Op& op);
    void replayEdit(const Op& op);
    void apply(const Op& op);
    bool takeConflict(const Op& op, const LineNode* line);
    bool askTake(bool& takeIt);
};

#endif
