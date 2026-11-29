#include "DocGraph.h"
#include "Stack.h"
#include "RingQueue.h"
#include "TextUtils.h"

DocGraph::DocGraph() : highestId(0) {}

DocGraph::~DocGraph() {
    for (unsigned long long id = 1; id <= highestId; id++)
    {
        Vertex** found = vertices.find(id);
        if (found != nullptr)
            delete *found;
    }
}

Vertex* DocGraph::vertexFor(unsigned long long id) const {
    Vertex* const* found = vertices.find(id);
    if (found == nullptr)
        return nullptr;
    return *found;
}

const Vertex* DocGraph::vertex(unsigned long long id) const {
    return vertexFor(id);
}

void DocGraph::addVertex(unsigned long long id) {
    Vertex* created = new Vertex;
    created->fileId = id;
    vertices.put(id, created);
    if (id > highestId)
        highestId = id;
}

static int edgeIndex(const DynamicArray<Edge>& list, unsigned long long other) {
    for (int i = 0; i < list.size(); i++)
    {
        if (list.get(i).other == other)
            return i;
    }
    return -1;
}

static int pendingIndex(const DynamicArray<PendingRef>& list, const std::string& path) {
    for (int i = 0; i < list.size(); i++)
    {
        if (list.get(i).path == path)
            return i;
    }
    return -1;
}

int DocGraph::edgeCount(unsigned long long source, unsigned long long target) const {
    const Vertex* from = vertexFor(source);
    int index = edgeIndex(from->out, target);
    return index < 0 ? 0 : from->out.get(index).count;
}

int DocGraph::pendingCount(unsigned long long source, const std::string& path) const {
    const Vertex* from = vertexFor(source);
    int index = pendingIndex(from->unresolved, path);
    return index < 0 ? 0 : from->unresolved.get(index).count;
}

void DocGraph::removeVertex(unsigned long long id, const std::string& pathOfRemoved) {
    Vertex* removed = vertexFor(id);
    for (int i = 0; i < removed->out.size(); i++)
    {
        Vertex* target = vertexFor(removed->out.get(i).other);
        if (target != removed)
            target->in.removeAt(edgeIndex(target->in, id));
    }
    for (int i = 0; i < removed->in.size(); i++)
    {
        Vertex* source = vertexFor(removed->in.get(i).other);
        if (source == removed)
            continue;
        source->out.removeAt(edgeIndex(source->out, id));
        addPending(source, pathOfRemoved, removed->in.get(i).count);
    }
    vertices.remove(id);
    delete removed;
}

void DocGraph::addPending(Vertex* source, const std::string& path, int count) {
    int index = pendingIndex(source->unresolved, path);
    if (index >= 0)
    {
        source->unresolved.get(index).count += count;
        return;
    }
    PendingRef entry;
    entry.path = path;
    entry.count = count;
    source->unresolved.push(entry);
}

//A new edge goes to the end of both lists; at 0 it leaves both, keeping the order of the rest
void DocGraph::changeEdge(Vertex* source, Vertex* target, int delta) {
    int outIndex = edgeIndex(source->out, target->fileId);
    if (outIndex < 0)
    {
        Edge forward;
        forward.other = target->fileId;
        forward.count = delta;
        source->out.push(forward);
        Edge backward;
        backward.other = source->fileId;
        backward.count = delta;
        target->in.push(backward);
        return;
    }
    int inIndex = edgeIndex(target->in, source->fileId);
    source->out.get(outIndex).count += delta;
    target->in.get(inIndex).count += delta;
    if (source->out.get(outIndex).count <= 0)
    {
        source->out.removeAt(outIndex);
        target->in.removeAt(inIndex);
    }
}

void DocGraph::addReference(unsigned long long source, unsigned long long target, const std::string& path, int count) {
    Vertex* from = vertexFor(source);
    if (target == 0)
        addPending(from, path, count);
    else
        changeEdge(from, vertexFor(target), count);
}

void DocGraph::removeReference(unsigned long long source, unsigned long long target, const std::string& path,
                               int count) {
    Vertex* from = vertexFor(source);
    if (target != 0 && edgeIndex(from->out, target) >= 0)
    {
        changeEdge(from, vertexFor(target), -count);
        return;
    }
    int index = pendingIndex(from->unresolved, path);
    if (index < 0)
        return;
    from->unresolved.get(index).count -= count;
    if (from->unresolved.get(index).count <= 0)
        from->unresolved.removeAt(index);
}

void DocGraph::joinPending(unsigned long long source, unsigned long long target, const std::string& path) {
    Vertex* from = vertexFor(source);
    int index = pendingIndex(from->unresolved, path);
    if (index < 0 || edgeIndex(from->out, target) < 0)
        return;
    int count = from->unresolved.get(index).count;
    from->unresolved.removeAt(index);
    changeEdge(from, vertexFor(target), count);
}

void DocGraph::resolvePending(const std::string& path, unsigned long long target, bool checkCycles) {
    Vertex* to = vertexFor(target);
    for (unsigned long long id = 1; id <= highestId; id++)
    {
        Vertex* source = vertexFor(id);
        if (source == nullptr)
            continue;
        int index = pendingIndex(source->unresolved, path);
        if (index < 0)
            continue;
        DynamicArray<unsigned long long> cycle;
        if (checkCycles && wouldCreateCycle(id, target, cycle))
            continue;
        int count = source->unresolved.get(index).count;
        source->unresolved.removeAt(index);
        changeEdge(source, to, count);
    }
}

bool DocGraph::wouldCreateCycle(unsigned long long u, unsigned long long v,
                                DynamicArray<unsigned long long>& cyclePath) const {
    if (u == v)
    {
        cyclePath.push(u);
        return true;
    }
    //Iterative DFS from v; parent remembers the edge each vertex was reached by
    HashSet<unsigned long long> visited;
    HashMap<unsigned long long, unsigned long long> parent;
    Stack<unsigned long long> pending;
    pending.push(v);
    bool found = false;
    while (!pending.isEmpty() && !found)
    {
        unsigned long long id = pending.pop();
        if (visited.contains(id))
            continue;
        visited.add(id);
        found = id == u;
        if (found)
            continue;
        const Vertex* current = vertexFor(id);
        //Pushed backwards so the first out edge is explored first
        for (int i = current->out.size() - 1; i >= 0; i--)
        {
            unsigned long long next = current->out.get(i).other;
            if (!visited.contains(next))
            {
                parent.put(next, id);
                pending.push(next);
            }
        }
    }
    if (!found)
        return false;
    Stack<unsigned long long> backwards;
    for (unsigned long long id = u; id != v; id = *parent.find(id))
        backwards.push(id);
    backwards.push(v);
    while (!backwards.isEmpty())
        cyclePath.push(backwards.pop());
    return true;
}

void DocGraph::bfs(unsigned long long start, int maxDepth, DynamicArray<unsigned long long>& order,
                   DynamicArray<int>& distance) const {
    HashMap<unsigned long long, int> depthOf;
    RingQueue<unsigned long long> queue;
    depthOf.put(start, 0);
    queue.push(start);
    while (queue.size() > 0)
    {
        unsigned long long id = queue.pop();
        int depth = *depthOf.find(id);
        if (depth == maxDepth)
            continue;
        const Vertex* current = vertexFor(id);
        for (int i = 0; i < current->out.size(); i++)
        {
            unsigned long long next = current->out.get(i).other;
            if (depthOf.contains(next))
                continue;
            depthOf.put(next, depth + 1);
            order.push(next);
            distance.push(depth + 1);
            queue.push(next);
        }
    }
}

bool isLinkTarget(const std::string& text) {
    if (text.empty() || text[0] != '/')
        return isValidName(text);
    //Absolute: valid names joined by single slashes
    int start = 1;
    int length = (int)text.size();
    while (true)
    {
        int end = start;
        while (end < length && text[end] != '/')
            end++;
        if (!isValidName(text.substr(start, end - start)))
            return false;
        if (end == length)
            return true;
        start = end + 1;
    }
}

static void scanMarked(const std::string& text, const std::string& open, const std::string& close,
                       DynamicArray<std::string>& targets) {
    std::string::size_type from = 0;
    while (true)
    {
        std::string::size_type start = text.find(open, from);
        if (start == std::string::npos)
            return;
        std::string::size_type contentStart = start + open.size();
        std::string::size_type end = text.find(close, contentStart);
        if (end == std::string::npos)
            return;
        std::string content = text.substr(contentStart, end - contentStart);
        //After an invalid opening the scan goes on from the next character
        if (isLinkTarget(content))
        {
            targets.push(content);
            from = end + close.size();
        }
        else
            from = start + 1;
    }
}

void scanLinks(const std::string& text, DynamicArray<std::string>& targets) {
    scanMarked(text, "[[", "]]", targets);
}

void scanEmbeds(const std::string& text, DynamicArray<std::string>& targets) {
    scanMarked(text, "{{embed:", "}}", targets);
}
