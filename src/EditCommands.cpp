#include "EditCommands.h"
#include "CommandError.h"
#include "TextUtils.h"

EditCommands::EditCommands(Engine& world) : engine(world) {}

void EditCommands::checkAsUsage(const CommandLine& cmd) {
    const char* general = "as <author> add|insert|edit|delete|embed ...";
    if (cmd.words.size() < 3)
        throwUsage(general);
    std::string action = cmd.words.get(2);
    if (action == "delete")
    {
        const char* usage = "as <author> delete <n>";
        requireWords(cmd, 4, 4, usage);
        numberArgument(cmd, 3, usage);
        return;
    }
    if (action == "embed")
    {
        requireWords(cmd, 4, 4, "as <author> embed <name>");
        return;
    }
    const char* usage = nullptr;
    int wordsBeforeText = 4;
    if (action == "add")
    {
        usage = "as <author> add \"text\"";
        wordsBeforeText = 3;
    }
    else if (action == "insert")
        usage = "as <author> insert <n> \"text\"";
    else if (action == "edit")
        usage = "as <author> edit <n> \"text\"";
    else
        throwUsage(general);

    int count = cmd.words.size();
    //Words but no quote is a text error (step 3b); nothing after the words is a usage error
    if (hasAnyQuote(cmd))
    {
        if (cmd.trailing || count != wordsBeforeText)
            throwUsage(usage);
    }
    else if (count <= wordsBeforeText)
        throwUsage(usage);
    if (wordsBeforeText == 4)
        numberArgument(cmd, 3, usage);
}

std::string EditCommands::requireText(const CommandLine& cmd) {
    if (!cmd.hasText)
        throw CommandError("text must be inside double quotes");
    checkLength(cmd.text);
    return cmd.text;
}

void EditCommands::checkLength(const std::string& text) {
    if ((int)text.size() > maxLineLength)
        throw CommandError("line text is longer than " + std::to_string(maxLineLength) + " characters");
}

//Edit and delete take an existing line, 1 to lines
int EditCommands::requireLine(long long number, const Document* doc) {
    if (number < 1 || number > doc->lineCount())
        throw CommandError("line " + std::to_string(number) + " does not exist (the document has " +
                           plural(doc->lineCount(), "line") + ")");
    return (int)number;
}

void EditCommands::checkLineLimit(const Document* doc) {
    if (doc->lineCount() >= maxLines)
        throw CommandError("limit of " + std::to_string(maxLines) + " lines per document reached");
}

void EditCommands::stage(Document* doc, const Op& op) {
    doc->text.applyOp(op);
    doc->staged.push(op);
    engine.out << "staged " << describeOp(op) << "\n";
    if (op.type != OpType::deleteLine)
        engine.warnBlocked(doc, doc->text.find(op.lineId));
}

void EditCommands::as(const CommandLine& cmd) {
    checkAsUsage(cmd);
    Document* doc = engine.requireOpenDocument();
    std::string action = cmd.words.get(2);
    std::string author = cmd.words.get(1);
    if (!isValidAuthor(author))
        throw CommandError("invalid author \"" + author + "\"");
    //Embeds need the embed graph for the cycle check (step 5c)
    if (action == "embed")
    {
        embed(doc, author, cmd.words.get(3));
        return;
    }
    //The usage check already made sure the number is digits only
    long long number = 0;
    if (action != "add")
        parseCount(cmd.words.get(3), number);

    if (action == "delete")
    {
        LineNode* node = doc->text.nodeAt(requireLine(number, doc));
        LineNode* above = LineTree::previous(node);
        unsigned long long prevId = above == nullptr ? 0 : above->lineId;
        stage(doc, makeDelete(node->lineId, prevId, node->text, node->author, author));
        return;
    }
    std::string text = requireText(cmd);
    if (action == "edit")
    {
        LineNode* node = doc->text.nodeAt(requireLine(number, doc));
        stage(doc, makeEdit(node->lineId, node->text, text, node->author, author));
        return;
    }

    unsigned long long anchorId = 0;
    if (action == "add")
    {
        checkLineLimit(doc);
        if (doc->text.last() != nullptr)
            anchorId = doc->text.last()->lineId;
    }
    else
    {
        int count = doc->lineCount();
        if (number < 1 || number > count + 1)
            throw CommandError("cannot insert at line " + std::to_string(number) + " (the document has " +
                               plural(count, "line") + "; use 1 to " + std::to_string(count + 1) + ")");
        checkLineLimit(doc);
        //The new line goes right after line number - 1
        if (number > 1)
            anchorId = doc->text.nodeAt((int)number - 1)->lineId;
    }
    stage(doc, makeInsert(engine.takeLineId(), anchorId, text, author));
}

//Appended like add; the line limit comes before the name check, and the cycle check is last (D17, D57)
void EditCommands::embed(Document* doc, const std::string& author, const std::string& target) {
    std::string text = "{{embed:" + target + "}}";
    checkLength(text);
    checkLineLimit(doc);
    if (!isLinkTarget(target))
        throw CommandError("invalid name \"" + target + "\"");
    unsigned long long targetId = engine.liveDocumentAt(engine.linkPath(doc, target));
    std::string cycle;
    if (targetId != 0 && engine.embedCycle(doc, targetId, cycle))
        throw CommandError("embed rejected, it would create a cycle\n  " + cycle);
    unsigned long long anchorId = doc->text.last() == nullptr ? 0 : doc->text.last()->lineId;
    stage(doc, makeInsert(engine.takeLineId(), anchorId, text, author));
}

//Lines of every live document embedded in this line, from the working text, 4 more spaces per level
void EditCommands::expandEmbeds(const Document* doc, const std::string& text, int level,
                                HashSet<unsigned long long>& expanding) {
    DynamicArray<std::string> targets;
    scanEmbeds(text, targets);
    std::string indent(4 * (level + 1), ' ');
    for (int i = 0; i < targets.size() && level < maxEmbedLevels; i++)
    {
        unsigned long long id = engine.liveDocumentAt(engine.linkPath(doc, targets.get(i)));
        if (id == 0)
            continue;
        if (expanding.contains(id))
        {
            engine.out << indent << "[embed cycle skipped]\n";
            continue;
        }
        const Document* inner = *engine.documents.find(id);
        expanding.add(id);
        for (LineNode* line = inner->text.first(); line != nullptr; line = LineTree::next(line))
        {
            engine.out << indent << "[" << line->author << "] " << line->text << "\n";
            expandEmbeds(inner, line->text, level + 1, expanding);
        }
        expanding.remove(id);
    }
}

void EditCommands::show(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "show");
    Document* doc = engine.requireOpenDocument();
    HashSet<unsigned long long> expanding;
    expanding.add(doc->fileId);
    int number = 1;
    for (LineNode* line = doc->text.first(); line != nullptr; line = LineTree::next(line))
    {
        engine.out << number << " [" << line->author << "] " << line->text << "\n";
        expandEmbeds(doc, line->text, 0, expanding);
        number++;
    }
    //Links out and backlinks stay 0 until the link graph (step 5c)
    const Vertex* vertex = engine.links.vertex(doc->fileId);
    engine.out << doc->name() << " | head c" << doc->head->id << " | " << plural(doc->lineCount(), "line")
               << " | staged " << doc->staged.size() << " | links out " << vertex->out.size() << " | backlinks "
               << vertex->in.size() << " | blocked " << engine.blockedLineCount(doc) << "\n";
}

void EditCommands::authors(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "authors");
    Document* doc = engine.requireOpenDocument();
    //One pass: each author's slot is where they first appear
    HashMap<std::string, int> slotOf;
    DynamicArray<std::string> names;
    DynamicArray<int> counts;
    for (LineNode* line = doc->text.first(); line != nullptr; line = LineTree::next(line))
    {
        int* slot = slotOf.find(line->author);
        if (slot == nullptr)
        {
            slotOf.put(line->author, names.size());
            names.push(line->author);
            counts.push(1);
        }
        else
            counts.get(*slot)++;
    }
    for (int i = 0; i < names.size(); i++)
        engine.out << names.get(i) << " " << plural(counts.get(i), "line") << "\n";
}

void EditCommands::save(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "save");
    Document* doc = engine.requireOpenDocument();
    if (doc->staged.size() == 0)
    {
        engine.out << "nothing to save\n";
        return;
    }
    std::string cycle;
    if (engine.findEmbedCycle(doc, doc->staged, cycle))
        throw CommandError("save rejected, it would create an embed cycle\n  " + cycle);
    Commit* commit = engine.dag.createCommit(doc->head, doc->staged, engine.now());
    engine.setHead(doc, commit);
    engine.updateDerived(doc, commit->ops);
    doc->lastModified = engine.now();
    doc->staged.clear();
    engine.out << "saved c" << commit->id << " (" << plural(commit->ops.size(), "op") << ")\n";
}

void EditCommands::discard(const CommandLine& cmd) {
    requireWords(cmd, 1, 1, "discard");
    Document* doc = engine.requireOpenDocument();
    int count = doc->staged.size();
    if (count == 0)
    {
        engine.out << "nothing to discard\n";
        return;
    }
    //Newest first, so every inverse sees the text right after its own op
    for (int i = count - 1; i >= 0; i--)
        doc->text.applyInverse(doc->staged.get(i));
    doc->staged.clear();
    engine.out << "discarded " << plural(count, "staged op") << "\n";
}
