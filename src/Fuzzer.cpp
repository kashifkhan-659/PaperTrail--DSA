#include "Fuzzer.h"
#include "Console.h"
#include "CommandError.h"
#include "TextUtils.h"
#include <fstream>

//Mixed case, digits and punctuation so the tokenizer gets some work; spam and junk are the usual blocked words
const char* const fuzzWords[] = {"apple", "maple", "river", "stone.", "Cloud", "paper", "trail", "green", "sugar,",
                                 "honey", "2026", "spam", "junk"};
const int fuzzWordCount = sizeof(fuzzWords) / sizeof(fuzzWords[0]);
const char* const fuzzAuthors[] = {"alice", "bob", "cara"};
const int fuzzAuthorCount = sizeof(fuzzAuthors) / sizeof(fuzzAuthors[0]);
const char* const fuzzBlockWords[] = {"spam", "junk", "maple", "honey"};
const int fuzzBlockWordCount = sizeof(fuzzBlockWords) / sizeof(fuzzBlockWords[0]);

Fuzzer::Fuzzer(unsigned long long seedValue)
    : seed(seedValue), random(seedValue), engine(nullptr), file(nullptr), forkFamily(0), nextName(1) {}

bool Fuzzer::run(long long count, std::ostream& out, std::ostream& toolOut) {
    std::string fileName = "fuzz_" + std::to_string(seed) + ".txt";
    std::ofstream output(fileName.c_str());
    if (!output.is_open())
        throw CommandError("cannot open " + fileName);
    std::ostream nullOut(nullptr);
    Engine world(fuzzBplusOrder, nullOut);
    Console console(world, nullOut, toolOut, false);
    console.checker.enabled = true;
    console.answerOverride = this;
    engine = &world;
    file = &output;
    family.push(0);
    long long done = 0;
    while (done < count && !console.stopRequested)
    {
        std::string line = nextCommand();
        output << line << "\n";
        output.flush();
        console.executeLine(line);
        //A new FileID is its own family unless the command forked it
        while (family.size() < (int)world.nextFileId)
            family.push(forkFamily != 0 ? forkFamily : family.size());
        forkFamily = 0;
        done++;
    }
    engine = nullptr;
    file = nullptr;
    if (console.stopRequested)
        return false;
    out << "fuzz " << seed << ": " << plural(done, "command") << " run, written to " << fileName << "\n";
    out.flush();
    console.finish();
    return true;
}

bool Fuzzer::readAnswer(std::string& answer) {
    long long roll = random.below(10);
    if (roll == 0)
        answer = "abort";
    else if (roll % 2 == 0)
        answer = "keep";
    else
        answer = "take";
    *file << answer << "\n";
    file->flush();
    return true;
}

void Fuzzer::collectState() {
    liveDocs.clear();
    for (unsigned long long id = 1; id < engine->nextFileId; id++)
    {
        Document* const* doc = engine->documents.find(id);
        if (doc != nullptr && !(*doc)->inBin)
            liveDocs.push(*doc);
    }
    folders.clear();
    collectFolders(engine->explorer.root);
}

void Fuzzer::collectFolders(FsNode* folder) {
    folders.push(folder);
    for (int i = 0; i < folder->children.size(); i++)
    {
        if (folder->children.get(i)->isFolder)
            collectFolders(folder->children.get(i));
    }
}

std::string Fuzzer::nextCommand() {
    collectState();
    if (liveDocs.size() == 0)
        return newCommand();
    if (engine->current != nullptr && random.below(100) < 60)
        return editCommand(engine->current);
    return otherCommand();
}

std::string Fuzzer::editCommand(Document* doc) {
    std::string author = fuzzAuthors[random.below(fuzzAuthorCount)];
    long long lines = doc->lineCount();
    long long roll = random.below(100);
    if ((roll < 25 || lines == 0) && lines < maxLines)
        return "as " + author + " add \"" + lineText() + "\"";
    if (roll < 37 && lines < maxLines)
        return "as " + author + " insert " + std::to_string(random.below(lines + 1) + 1) + " \"" + lineText() + "\"";
    if (roll < 52)
        return "as " + author + " edit " + std::to_string(randomLine(lines)) + " \"" + lineText() + "\"";
    if (roll < 64)
        return "as " + author + " delete " + std::to_string(randomLine(lines));
    if (roll < 68)
    {
        //A document beside it by name, any document by path, or one that does not exist (a pending embed).
        //Never the document itself: that is always a cycle (D42).
        Document* target = randomDocument();
        long long kind = random.below(10);
        if (kind == 0 || target == doc)
        {
            //Names start at d1.txt, so d0.txt never exists and stands in for the document's own name
            std::string name = anyName();
            if (name == doc->name())
                name = "d0.txt";
            return "as " + author + " embed " + name;
        }
        if (kind < 5 && target->node->parent == doc->node->parent)
            return "as " + author + " embed " + target->name();
        return "as " + author + " embed " + pathOf(target);
    }
    if (roll < 90)
        return "save";
    if (roll < 92)
        return "discard";
    if (roll < 94)
        return "show";
    if (roll < 96)
        return "authors";
    if (roll < 98)
        return "log";
    Commit* commit = doc->head;
    for (long long steps = random.below(4); steps > 0 && commit->parent1 != nullptr; steps--)
        commit = commit->parent1;
    return "view c" + std::to_string(commit->id);
}

std::string Fuzzer::otherCommand() {
    long long roll = random.below(100);
    if (roll < 10)
        return newCommand();
    if (roll < 30)
    {
        //Staying in one fork family makes its documents drift apart, so their merges have work to do
        Document* doc = randomDocument();
        if (engine->current != nullptr && random.below(2) == 0)
            doc = familyMember(engine->current);
        return "open " + pathOf(doc);
    }
    if (roll < 35)
        return "mkdir " + std::string("f") + std::to_string(nextName++);
    if (roll < 42)
        return "cd " + engine->explorer.absolutePath(folders.get(random.below(folders.size())));
    if (roll < 47)
    {
        Document* doc = randomDocument();
        return (doc->starred ? "unstar " : "star ") + pathOf(doc);
    }
    if (roll < 52)
        return removeCommand();
    if (roll < 57)
    {
        int items = engine->explorer.binSize();
        if (items == 0)
            return "bin";
        return "restore " + std::to_string(engine->explorer.binItem(random.below(items)).number);
    }
    if (roll < 58)
        return "emptybin";
    if (roll < 66)
        return forkCommand(randomDocument());
    if (roll < 80)
        return mergeCommand();
    if (roll < 83)
    {
        Document* doc = randomDocument();
        return "common " + pathOf(doc) + " " + pathOf(familyMember(doc));
    }
    if (roll < 87)
    {
        DynamicArray<std::string> tokens;
        tokenize(randomWord(), tokens);
        std::string word = tokens.get(0);
        if (random.below(3) == 0)
            return "search " + word.substr(0, 2) + "*";
        return "search " + word;
    }
    if (roll < 90)
    {
        std::string word = fuzzBlockWords[random.below(fuzzBlockWordCount)];
        DynamicArray<std::string> blocked;
        engine->blocklist.sortedWords(blocked);
        for (int i = 0; i < blocked.size(); i++)
        {
            if (blocked.get(i) == word)
                return "unblock " + word;
        }
        return "block " + word;
    }
    return readOnlyCommand();
}

std::string Fuzzer::newCommand() {
    if (engine->documentCount >= maxDocuments)
        return makeRoomCommand();
    return "new " + freshName();
}

//At the document limit binned documents still count, so empty the bin or fill it
std::string Fuzzer::makeRoomCommand() {
    if (engine->explorer.binSize() > 0)
        return "emptybin";
    return removeCommand();
}

//The root, a folder holding the current folder and documents with staged changes cannot go
std::string Fuzzer::removeCommand() {
    FsNode* node = randomDocument()->node;
    if (random.below(2) == 0 && folders.size() > 1)
        node = folders.get(random.below(folders.size() - 1) + 1);
    if (engine->explorer.isAncestorOrSelf(node, engine->explorer.cwd))
        return "bin";
    DynamicArray<FsNode*> files;
    engine->explorer.collectFiles(node, files);
    for (int i = 0; i < files.size(); i++)
    {
        if (engine->documentOf(files.get(i))->staged.size() > 0)
            return "bin";
    }
    return "rm " + engine->explorer.absolutePath(node);
}

std::string Fuzzer::forkCommand(Document* source) {
    if (engine->documentCount >= maxDocuments)
        return makeRoomCommand();
    if (source->staged.size() > 0)
        return "open " + pathOf(source);
    forkFamily = family.get((int)source->fileId);
    return "fork " + pathOf(source) + " " + freshName();
}

//Only documents with a common start can merge, so the target comes from the incoming one's family.
//A target that already holds the incoming head would only say "already up to date".
std::string Fuzzer::mergeCommand() {
    Document* incoming = randomDocument();
    if (incoming->staged.size() > 0)
        return "open " + pathOf(incoming);
    DynamicArray<Document*> targets;
    bool related = false;
    for (int i = 0; i < liveDocs.size(); i++)
    {
        Document* doc = liveDocs.get(i);
        if (doc == incoming || family.get((int)doc->fileId) != family.get((int)incoming->fileId))
            continue;
        related = true;
        if (doc->staged.size() == 0 && !engine->dag.isAncestor(incoming->head, doc->head))
            targets.push(doc);
    }
    if (!related)
        return forkCommand(incoming);
    if (targets.size() == 0)
        return "open " + pathOf(familyMember(incoming));
    Document* target = targets.get(random.below(targets.size()));
    return "merge " + pathOf(incoming) + " into " + pathOf(target);
}

std::string Fuzzer::readOnlyCommand() {
    long long roll = random.below(10);
    bool open = engine->current != nullptr;
    if (roll == 0)
        return "ls";
    if (roll == 1)
        return "pwd";
    if (roll == 2)
        return "bin";
    if (roll == 3 && open)
        return "backlinks";
    if (roll == 4 && open)
        return "related " + std::to_string(random.below(3) + 1);
    if (roll == 5)
        return "broken";
    if (roll == 6)
        return "orphans";
    if (roll == 7)
        return "similar 3 " + std::to_string(random.below(101));
    if (roll == 8)
        return "blocked";
    return "props " + pathOf(randomDocument());
}

//A few words, now and then a link by name or by path; never a quote and never over the length limit
std::string Fuzzer::lineText() {
    std::string text;
    long long words = random.below(6) + 1;
    for (long long i = 0; i < words; i++)
    {
        std::string word = randomWord();
        long long roll = random.below(12);
        if (roll == 0)
            word = "[[" + anyName() + "]]";
        else if (roll == 1)
            word = "[[" + pathOf(randomDocument()) + "]]";
        if (text.size() + word.size() + 1 > (unsigned)maxLineLength)
            break;
        if (text.size() > 0)
            text += " ";
        text += word;
    }
    return text;
}

std::string Fuzzer::randomWord() {
    return fuzzWords[random.below(fuzzWordCount)];
}

//Names count up, so a fresh name is never taken
std::string Fuzzer::freshName() {
    return "d" + std::to_string(nextName++) + ".txt";
}

//A link or embed target by name: it may exist, sit in another folder, be binned or never have existed
std::string Fuzzer::anyName() {
    return "d" + std::to_string(random.below(nextName) + 1) + ".txt";
}

//Half the time one of the first five lines, so forks touch the same lines and merges meet conflicts
long long Fuzzer::randomLine(long long lines) {
    if (lines > 5 && random.below(2) == 0)
        return random.below(5) + 1;
    return random.below(lines) + 1;
}

std::string Fuzzer::pathOf(Document* doc) const {
    return engine->pathOf(doc);
}

Document* Fuzzer::randomDocument() {
    return liveDocs.get(random.below(liveDocs.size()));
}

//A live document forked from the same start, possibly doc itself
Document* Fuzzer::familyMember(Document* doc) {
    DynamicArray<Document*> members;
    for (int i = 0; i < liveDocs.size(); i++)
    {
        if (family.get((int)liveDocs.get(i)->fileId) == family.get((int)doc->fileId))
            members.push(liveDocs.get(i));
    }
    return members.get(random.below(members.size()));
}
