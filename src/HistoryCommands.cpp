#include "HistoryCommands.h"
#include "CommandError.h"
#include "TextUtils.h"
#include "Sort.h"
#include "Merger.h"

HistoryCommands::HistoryCommands(Engine& world) : engine(world) {}

static int compareCommitIds(Commit* const& a, Commit* const& b) {
    if (a->id < b->id)
        return -1;
    if (a->id > b->id)
        return 1;
    return 0;
}

std::string HistoryCommands::logLine(const Commit* commit) const {
    std::string line = padRight("c" + std::to_string(commit->id), 4) +
                       padRight("t=" + std::to_string(commit->tick), 6) + "depth " +
                       std::to_string(commit->depth) + "  ";
    if (commit->parent1 == nullptr)
        return line + "root";
    line += "ops " + std::to_string(commit->ops.size());
    if (commit->parent2 != nullptr)
        line += "  merges c" + std::to_string(commit->parent2->id);
    //Distinct authors in the order their first op appears
    HashSet<std::string> seen;
    std::string authors;
    for (int i = 0; i < commit->ops.size(); i++)
    {
        const std::string& author = commit->ops.get(i).author;
        if (!seen.add(author))
            continue;
        if (!authors.empty())
            authors += ", ";
        authors += author;
    }
    if (!authors.empty())
        line += "  authors " + authors;
    return line;
}

void HistoryCommands::log(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "log");
    Document* doc = engine.requireOpenDocument();
    for (const Commit* commit = doc->head; commit != nullptr; commit = commit->parent1)
        engine.out << logLine(commit) << "\n";
}

void HistoryCommands::view(const CommandLine& cmd) {
    const char* usage = "view <commit>";
    requireWords(cmd, 2, 2, usage);
    std::string word = cmd.words.get(1);
    long long id = 0;
    if (word.size() < 2 || word[0] != 'c' || !parseCount(word.substr(1), id))
        throwUsage(usage);
    Document* doc = engine.requireOpenDocument();
    Commit* target = doc->head;
    while (target != nullptr && target->id != (unsigned long long)id)
        target = target->parent1;
    if (target == nullptr)
        throw CommandError("c" + std::to_string(id) + " is not in the first-parent history of " + doc->name());

    DocText text;
    engine.replaySavedText(target, text);
    engine.out << "view c" << target->id << " (read-only, " << plural(text.lineCount(), "line") << ")\n";
    int number = 1;
    for (LineNode* line = text.first(); line != nullptr; line = LineTree::next(line))
    {
        engine.out << number << " [" << line->author << "] " << line->text << "\n";
        number++;
    }
}

void HistoryCommands::fork(const CommandLine& cmd) {
    requireWords(cmd, 3, 3, "fork <doc> <new-name>");
    Document* source = engine.resolveDocument(cmd.words.get(1));
    std::string name = cmd.words.get(2);
    if (!isValidName(name))
        throw CommandError("invalid name \"" + name + "\"");
    if (source->staged.size() > 0)
        throw CommandError(source->name() + " has staged changes; save or discard first");
    FsNode* folder = source->node->parent;
    if (engine.explorer.childNamed(folder, name) != nullptr)
        throw CommandError(name + " already exists in " + engine.explorer.absolutePath(folder));
    if (engine.documentCount >= maxDocuments)
        throw CommandError("limit of " + std::to_string(maxDocuments) + " documents reached");
    Document* doc = engine.forkDocument(source, name);
    engine.out << "created " << name << " (F" << doc->fileId << ") as a fork of " << source->name() << " at c"
               << doc->head->id << "\n";
}

//Newest first: commit IDs only grow, so the larger ID is the newer commit
std::string HistoryCommands::aheadLine(const Document* doc, DynamicArray<Commit*>& ahead) const {
    stableSort(ahead, compareCommitIds, true);
    std::string line = doc->name() + " is " + plural(ahead.size(), "commit") + " ahead";
    if (ahead.size() == 0)
        return line;
    line += " (";
    for (int i = 0; i < ahead.size(); i++)
    {
        if (i > 0)
            line += ", ";
        line += "c" + std::to_string(ahead.get(i)->id);
    }
    return line + ")";
}

void HistoryCommands::common(const CommandLine& cmd) {
    requireWords(cmd, 3, 3, "common <doc1> <doc2>");
    Document* first = engine.resolveDocument(cmd.words.get(1));
    Document* second = engine.resolveDocument(cmd.words.get(2));
    DynamicArray<Commit*> aheadFirst;
    DynamicArray<Commit*> aheadSecond;
    Commit* ancestor = engine.dag.lowestCommonAncestor(first->head, second->head, aheadFirst, aheadSecond);
    if (ancestor == nullptr)
        throw CommandError(first->name() + " and " + second->name() + " share no common ancestor");
    engine.out << "common ancestor: c" << ancestor->id << " (depth " << ancestor->depth << ")\n";
    engine.out << aheadLine(first, aheadFirst) << "\n";
    engine.out << aheadLine(second, aheadSecond) << "\n";
}

void HistoryCommands::merge(const CommandLine& cmd, AnswerSource& answers) {
    const char* usage = "merge <incoming> into <current>";
    requireWords(cmd, 4, 4, usage);
    if (cmd.words.get(2) != "into")
        throwUsage(usage);
    Document* incoming = engine.resolveDocument(cmd.words.get(1));
    Document* target = engine.resolveDocument(cmd.words.get(3));
    Merger merger(engine, answers);
    merger.run(incoming, target);
}
