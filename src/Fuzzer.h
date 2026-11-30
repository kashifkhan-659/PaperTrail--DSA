#ifndef fuzzer_h
#define fuzzer_h

#include <iostream>
#include <string>
#include "Merger.h"
#include "Hashing.h"
#include "DynamicArray.h"

//Picks random valid commands from the state of its own engine, writes each to fuzz_<seed>.txt and runs it checked
class Fuzzer : public AnswerSource {
public:
    explicit Fuzzer(unsigned long long seedValue);
    Fuzzer(const Fuzzer&) = delete;
    Fuzzer& operator=(const Fuzzer&) = delete;

    //Prints the two summary lines; false when an invariant failed (the checker already printed it)
    bool run(long long count, std::ostream& out, std::ostream& toolOut);
    //A conflict answer drawn from the generator, written to the file like a command
    bool readAnswer(std::string& answer) override;

private:
    unsigned long long seed;
    Lcg random;
    Engine* engine;        //The fuzz engine and the file only live while run is going
    std::ostream* file;
    DynamicArray<Document*> liveDocs;
    DynamicArray<FsNode*> folders;
    DynamicArray<unsigned long long> family;   //Per FileID: the document its fork chain started from
    unsigned long long forkFamily;             //Family of the document the last command forked, 0 if none
    int nextName;

    void collectState();
    void collectFolders(FsNode* folder);
    std::string nextCommand();
    std::string editCommand(Document* doc);
    std::string otherCommand();
    std::string newCommand();
    std::string makeRoomCommand();
    std::string removeCommand();
    std::string forkCommand(Document* source);
    std::string mergeCommand();
    std::string readOnlyCommand();
    std::string lineText();
    std::string randomWord();
    std::string freshName();
    std::string anyName();
    long long randomLine(long long lines);
    std::string pathOf(Document* doc) const;
    Document* randomDocument();
    Document* familyMember(Document* doc);
};

#endif
