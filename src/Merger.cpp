#include "Merger.h"
#include "CommandError.h"
#include "Stack.h"

Merger::Merger(Engine& world, AnswerSource& source)
    : engine(world), answers(source), skipped(0), kept(0), noted(0) {}

static void collectIds(const DynamicArray<Commit*>& commits, HashSet<unsigned long long>& ids) {
    for (int i = 0; i < commits.size(); i++)
        ids.add(commits.get(i)->id);
}

void Merger::run(Document* incoming, Document* target) {
    if (incoming == target)
        throw CommandError("a document cannot be merged into itself");
    if (target->staged.size() > 0)
        throw CommandError(target->name() + " has staged changes; save or discard first");
    if (incoming->staged.size() > 0)
        throw CommandError(incoming->name() + " has staged changes; save or discard first");
    DynamicArray<Commit*> aheadIncoming;
    DynamicArray<Commit*> aheadTarget;
    Commit* ancestor = engine.dag.lowestCommonAncestor(incoming->head, target->head, aheadIncoming, aheadTarget);
    if (ancestor == nullptr)
        throw CommandError(incoming->name() + " and " + target->name() + " share no common ancestor");
    //Nothing only the incoming side can reach means its head is already in the target's history
    if (aheadIncoming.size() == 0)
    {
        engine.out << "already up to date\n";
        return;
    }

    //A commit is an ancestor of the other head exactly when it is not on the ahead list
    HashSet<unsigned long long> incomingOnly;
    HashSet<unsigned long long> targetOnly;
    collectIds(aheadIncoming, incomingOnly);
    collectIds(aheadTarget, targetOnly);
    Stack<Commit*> pending;
    for (Commit* commit = incoming->head; commit != nullptr && incomingOnly.contains(commit->id);
         commit = commit->parent1)
        pending.push(commit);
    for (Commit* commit = target->head; commit != nullptr && targetOnly.contains(commit->id);
         commit = commit->parent1)
    {
        for (int i = 0; i < commit->ops.size(); i++)
        {
            const Op& op = commit->ops.get(i);
            if (op.type == OpType::insertLine)
                continue;
            if (!touched.contains(op.lineId))
                touched.put(op.lineId, TouchInfo());
            TouchInfo* info = touched.find(op.lineId);
            if (op.type == OpType::editLine)
                info->edited = true;
            else
                info->deleted = true;
        }
    }

    working.copyFrom(target->text);
    while (!pending.isEmpty())
    {
        Commit* commit = pending.pop();
        for (int i = 0; i < commit->ops.size(); i++)
            replay(commit->ops.get(i));
    }
    if (working.lineCount() > maxLines)
        throw CommandError("merge would exceed " + std::to_string(maxLines) + " lines; nothing changed");

    Commit* commit = engine.dag.createMerge(target->head, incoming->head, applied, engine.now());
    target->text.swapWith(working);
    engine.setHead(target, commit);
    engine.updateDerived(target, commit->ops);
    target->lastModified = engine.now();
    for (int i = 0; i < applied.size(); i++)
    {
        LineNode* line = target->text.find(applied.get(i).lineId);
        if (line != nullptr && applied.get(i).type != OpType::deleteLine)
            engine.warnBlocked(target, line);
    }
    engine.out << "merged " << incoming->name() << " into " << target->name() << " as c" << commit->id << ": "
               << applied.size() << " applied, " << skipped << " skipped, " << kept << " kept, " << noted
               << " noted\n";
}

void Merger::replay(const Op& op) {
    if (op.type == OpType::insertLine)
        replayInsert(op);
    else if (op.type == OpType::deleteLine)
        replayDelete(op);
    else
        replayEdit(op);
}

void Merger::replayInsert(const Op& op) {
    if (working.find(op.lineId) != nullptr)
    {
        skipped++;
        return;
    }
    if (op.anchorId == 0 || working.find(op.anchorId) != nullptr)
    {
        apply(op);
        return;
    }
    //The target deleted the anchor: append, and record the line it really went after
    LineNode* last = working.last();
    apply(makeInsert(op.lineId, last == nullptr ? 0 : last->lineId, op.newText, op.author));
    noted++;
    engine.out << "note: L" << op.lineId << " appended at the end because its anchor L" << op.anchorId
               << " no longer exists\n";
}

void Merger::replayDelete(const Op& op) {
    LineNode* line = working.find(op.lineId);
    if (line == nullptr)
    {
        skipped++;
        return;
    }
    const TouchInfo* info = touched.find(op.lineId);
    if (info != nullptr && info->edited)
    {
        conflict(op);
        return;
    }
    LineNode* above = LineTree::previous(line);
    apply(makeDelete(op.lineId, above == nullptr ? 0 : above->lineId, line->text, line->author, op.author));
}

void Merger::replayEdit(const Op& op) {
    LineNode* line = working.find(op.lineId);
    const TouchInfo* info = touched.find(op.lineId);
    if (line == nullptr)
    {
        if (info != nullptr && info->deleted)
            conflict(op);
        else
            skipped++;
        return;
    }
    if (line->text == op.newText)
        skipped++;
    else if (info != nullptr && info->edited)
        conflict(op);
    else
        apply(makeEdit(op.lineId, line->text, op.newText, line->author, op.author));
}

//The recorded op holds what the working copy had at this moment
void Merger::apply(const Op& op) {
    working.applyOp(op);
    applied.push(op);
}

//Stub until step 4b: conflicts stop the merge before anything has changed
void Merger::conflict(const Op&) {
    throw CommandError("not available yet");
}
