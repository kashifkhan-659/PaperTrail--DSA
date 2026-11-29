#ifndef docgraph_h
#define docgraph_h

#include <string>
#include "DynamicArray.h"
#include "HashMap.h"

struct Edge {
    unsigned long long other = 0;
    int count = 0;
};

//Unresolved, absolute path
struct PendingRef {
    std::string path;
    int count = 0;
};

struct Vertex {
    unsigned long long fileId = 0;
    DynamicArray<Edge> out;          //Order of first creation
    DynamicArray<Edge> in;           //Mirror of out
    DynamicArray<PendingRef> unresolved;
};

//A directed graph over live documents with counted edges. Engine has two: links and embeds.
class DocGraph {
public:
    DocGraph();
    ~DocGraph();
    DocGraph(const DocGraph&) = delete;
    DocGraph& operator=(const DocGraph&) = delete;

    void addVertex(unsigned long long id);
    //Its out edges leave the neighbours' in lists, and edges into it become pending at their sources
    void removeVertex(unsigned long long id, const std::string& pathOfRemoved);
    //Target 0 means unresolved: the reference is kept by path
    void addReference(unsigned long long source, unsigned long long target, const std::string& path, int count);
    void removeReference(unsigned long long source, unsigned long long target, const std::string& path, int count);
    //A pending entry for path left beside the edge source -> target (a skipped cycle) joins the edge
    void joinPending(unsigned long long source, unsigned long long target, const std::string& path);
    //Pending entries for path become edges to target, in FileID order of their sources
    void resolvePending(const std::string& path, unsigned long long target, bool checkCycles);
    //True when embedding v in u would close a cycle; cyclePath (empty on entry) is then v ... u
    bool wouldCreateCycle(unsigned long long u, unsigned long long v,
                          DynamicArray<unsigned long long>& cyclePath) const;
    //Every vertex within maxDepth out edges of start, in BFS order, start left out
    void bfs(unsigned long long start, int maxDepth, DynamicArray<unsigned long long>& order,
             DynamicArray<int>& distance) const;

    const Vertex* vertex(unsigned long long id) const;
    int edgeCount(unsigned long long source, unsigned long long target) const;
    int pendingCount(unsigned long long source, const std::string& path) const;

private:
    HashMap<unsigned long long, Vertex*> vertices;
    unsigned long long highestId;

    Vertex* vertexFor(unsigned long long id) const;
    void addPending(Vertex* source, const std::string& path, int count);
    void changeEdge(Vertex* source, Vertex* target, int delta);
};

//A link or embed target is a valid name or an absolute path of valid names
bool isLinkTarget(const std::string& text);
//Both append every [[...]] / {{embed:...}} target in the text, repeats kept
void scanLinks(const std::string& text, DynamicArray<std::string>& targets);
void scanEmbeds(const std::string& text, DynamicArray<std::string>& targets);

#endif
