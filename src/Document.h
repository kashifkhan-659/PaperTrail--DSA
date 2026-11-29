#ifndef document_h
#define document_h

#include <string>
#include "Explorer.h"

//Stub until step 3b adds the text, the staging queue and the head commit
class Document {
public:
    Document(unsigned long long id, FsNode* fileNode, long long createdAt);

    unsigned long long fileId;
    FsNode* node;            //Name and folder come from here
    bool starred;
    long long lastModified;  //Tick of last save or merge, or of creation
    bool inBin;

    std::string name() const;
    int lineCount() const;
    long long sizeBytes() const;   //Sum of line lengths + one per line
};

#endif
