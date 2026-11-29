#include "FileCommands.h"
#include "CommandError.h"
#include "TextUtils.h"
#include "Sort.h"

static int compareByName(Document* const& a, Document* const& b) {
    return compareIgnoreCase(a->name(), b->name());
}

static int compareByModified(Document* const& a, Document* const& b) {
    if (a->lastModified == b->lastModified)
        return 0;
    return a->lastModified < b->lastModified ? -1 : 1;
}

static int compareBySize(Document* const& a, Document* const& b) {
    if (a->sizeBytes() == b->sizeBytes())
        return 0;
    return a->sizeBytes() < b->sizeBytes() ? -1 : 1;
}

static int compareByExtension(Document* const& a, Document* const& b) {
    return compareIgnoreCase(extensionOf(a->name()), extensionOf(b->name()));
}

static int compareFolders(FsNode* const& a, FsNode* const& b) {
    return compareIgnoreCase(a->name, b->name);
}

FileCommands::FileCommands(Engine& world) : engine(world) {}

void FileCommands::pwd(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "pwd");
    engine.out << engine.explorer.absolutePath(engine.explorer.cwd) << "\n";
}

void FileCommands::cd(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "cd <path>");
    FsNode* node = engine.requireNode(cmd.words.get(1));
    if (!node->isFolder)
        throw CommandError(cmd.words.get(1) + " is not a folder");
    engine.explorer.cwd = node;
    engine.current = nullptr;
}

void FileCommands::ls(const CommandLine& cmd) {
    const char* usage = "ls [name|modified|size|ext] [asc|desc]";
    requireWords(cmd, 1, 3, usage);
    int (*compare)(Document* const&, Document* const&) = compareByName;
    bool descending = false;
    if (cmd.words.size() >= 2)
    {
        std::string key = cmd.words.get(1);
        if (key == "name")
            compare = compareByName;
        else if (key == "modified")
            compare = compareByModified;
        else if (key == "size")
            compare = compareBySize;
        else if (key == "ext")
            compare = compareByExtension;
        else
            throwUsage(usage);
    }
    if (cmd.words.size() == 3)
    {
        std::string direction = cmd.words.get(2);
        if (direction == "desc")
            descending = true;
        else if (direction != "asc")
            throwUsage(usage);
    }

    DynamicArray<Document*> starred;
    DynamicArray<FsNode*> folders;
    DynamicArray<Document*> others;
    FsNode* folder = engine.explorer.cwd;
    for (int i = 0; i < folder->children.size(); i++)
    {
        FsNode* child = folder->children.get(i);
        if (child->isFolder)
            folders.push(child);
        else if (engine.documentOf(child)->starred)
            starred.push(engine.documentOf(child));
        else
            others.push(engine.documentOf(child));
    }
    stableSort(starred, compare, descending);
    stableSort(folders, compareFolders, false);
    stableSort(others, compare, descending);

    for (int i = 0; i < starred.size(); i++)
        engine.out << fileRow(starred.get(i)) << "\n";
    for (int i = 0; i < folders.size(); i++)
        engine.out << "  " << folders.get(i)->name << "/\n";
    for (int i = 0; i < others.size(); i++)
        engine.out << fileRow(others.get(i)) << "\n";
}

std::string FileCommands::fileRow(const Document* doc) const {
    std::string row = doc->starred ? "* " : "  ";
    row += padRight(doc->name(), 17);
    //Exactly 7 wide here, the transcript has no extra space after "3 lines"
    std::string lines = plural(doc->lineCount(), "line");
    while ((int)lines.size() < 7)
        lines += " ";
    row += lines;
    std::string size = padLeft(std::to_string(doc->sizeBytes()), 6);
    if (size[0] != ' ')
        size = " " + size;
    row += size + " B  t=" + std::to_string(doc->lastModified);
    return row;
}

void FileCommands::checkNewName(const std::string& name) {
    if (!isValidName(name))
        throw CommandError("invalid name \"" + name + "\"");
    FsNode* folder = engine.explorer.cwd;
    if (engine.explorer.childNamed(folder, name) != nullptr)
        throw CommandError(name + " already exists in " + engine.explorer.absolutePath(folder));
}

void FileCommands::mkdir(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "mkdir <name>");
    std::string name = cmd.words.get(1);
    checkNewName(name);
    engine.explorer.addFolder(engine.explorer.cwd, name);
}

void FileCommands::newDocument(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "new <name>");
    std::string name = cmd.words.get(1);
    checkNewName(name);
    if (engine.documentCount >= maxDocuments)
        throw CommandError("limit of " + std::to_string(maxDocuments) + " documents reached");
    Document* doc = engine.createDocument(engine.explorer.cwd, name);
    engine.out << "created " << name << " (F" << doc->fileId << ")\n";
}

void FileCommands::open(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "open <name>");
    Document* doc = engine.resolveDocument(cmd.words.get(1));
    engine.explorer.cwd = doc->node->parent;
    engine.current = doc;
}

Document* FileCommands::requireFile(const std::string& path, const char* folderError) {
    FsNode* node = engine.requireNode(path);
    if (node->isFolder)
        throw CommandError(folderError);
    return engine.documentOf(node);
}

void FileCommands::star(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "star <name>");
    Document* doc = requireFile(cmd.words.get(1), "only files can be starred");
    if (doc->starred)
        throw CommandError(doc->name() + " is already starred");
    doc->starred = true;
}

void FileCommands::unstar(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "unstar <name>");
    Document* doc = requireFile(cmd.words.get(1), "only files can be starred");
    if (!doc->starred)
        throw CommandError(doc->name() + " is not starred");
    doc->starred = false;
}

void FileCommands::props(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "props <name>");
    Document* doc = requireFile(cmd.words.get(1), "only files have properties");
    std::string extension = extensionOf(doc->name());
    engine.out << "name: " << doc->name() << "\n";
    engine.out << "extension: " << (extension.empty() ? "(none)" : "." + extension) << "\n";
    engine.out << "lines: " << doc->lineCount() << "\n";
    engine.out << "size: " << plural(doc->sizeBytes(), "byte") << "\n";
    engine.out << "last modified: t=" << doc->lastModified << "\n";
    engine.out << "starred: " << (doc->starred ? "yes" : "no") << "\n";
}

void FileCommands::rm(const CommandLine& cmd) {
    requireWords(cmd, 2, 2, "rm <name>");
    FsNode* node = engine.requireNode(cmd.words.get(1));
    if (node == engine.explorer.root)
        throw CommandError("cannot remove the root");
    if (node->isFolder && engine.explorer.isAncestorOrSelf(node, engine.explorer.cwd))
        throw CommandError("cannot remove a folder that contains the current folder");
    DynamicArray<FsNode*> inside;
    engine.explorer.collectFiles(node, inside);
    for (int i = 0; i < inside.size(); i++)
    {
        Document* doc = engine.documentOf(inside.get(i));
        if (doc->staged.size() > 0)
            throw CommandError(doc->name() + " has staged changes; save or discard first");
    }
    std::string shown = node->isFolder ? node->name + "/" : node->name;
    int number = engine.moveToBin(node);
    engine.out << "moved " << shown << " to the recycle bin as item " << number << "\n";
}

void FileCommands::bin(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "bin");
    Explorer& explorer = engine.explorer;
    if (explorer.binSize() == 0)
    {
        engine.out << "the bin is empty\n";
        return;
    }
    for (int i = 0; i < explorer.binSize(); i++)
    {
        const BinItem& item = explorer.binItem(i);
        bool isFolder = item.node->isFolder;
        std::string row = padRight(std::to_string(item.number), 3);
        row += padRight(isFolder ? item.originalName + "/" : item.originalName, 15);
        row += "from " + item.originalParentPath;
        if (isFolder)
        {
            DynamicArray<FsNode*> files;
            explorer.collectFiles(item.node, files);
            row += "   (" + plural(files.size(), "document") + ")";
        }
        engine.out << row << "\n";
    }
}

void FileCommands::restore(const CommandLine& cmd) {
    const char* usage = "restore <n>";
    requireWords(cmd, 2, 2, usage);
    long long number = numberArgument(cmd, 1, usage);
    int index = engine.explorer.findBinItem((int)number);
    if (index < 0)
        throw CommandError("the bin has no item " + std::to_string(number));
    RestoreResult result = engine.restoreFromBin(index);
    std::string path = engine.explorer.absolutePath(result.node);
    engine.out << "restored " << path;
    if (result.folderMissing && result.nameTaken)
        engine.out << " (its folder is not available; " << result.oldName << " was taken)";
    else if (result.folderMissing)
        engine.out << " (its folder " << result.folderPath << " is not available)";
    else if (result.nameTaken)
        engine.out << " (" << result.oldName << " was taken)";
    engine.out << "\n";
}

void FileCommands::emptybin(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "emptybin");
    if (engine.explorer.binSize() == 0)
    {
        engine.out << "the bin is empty\n";
        return;
    }
    int items = 0;
    int documents = 0;
    engine.emptyBin(items, documents);
    engine.out << "emptied the bin: " << plural(items, "item") << " deleted permanently, "
               << plural(documents, "document") << " freed\n";
}
