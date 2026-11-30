#include <iostream>
#include <string>
#include "../src/Tracker.h"
#include "../src/DynamicArray.h"
#include "../src/RingQueue.h"
#include "../src/Stack.h"
#include "../src/Hashing.h"
#include "../src/HashMap.h"
#include "../src/MinHeap.h"
#include "../src/Sort.h"
#include "../src/TextUtils.h"
#include "../src/CommandLine.h"
#include "../src/Operation.h"
#include "../src/LineTree.h"
#include "../src/Bloom.h"
#include "../src/Blocklist.h"
#include "../src/CommandError.h"
#include "../src/BPlusTree.h"
#include "../src/DocGraph.h"
#include "../src/CommitDag.h"
#include "../src/Engine.h"
#include "../src/Console.h"
#include "../src/Fuzzer.h"

struct Tagged {
    int key = 0;
    int order = 0;
};

static int passed = 0;
static int failed = 0;

static void check(bool condition, const std::string& what) {
    if (condition)
        passed++;
    else
    {
        failed++;
        std::cout << "FAILED: " << what << "\n";
    }
}

static void checkEqual(long long actual, long long expected, const std::string& what) {
    std::string values = " (got " + std::to_string(actual) + ", expected " + std::to_string(expected) + ")";
    check(actual == expected, what + values);
}

static void checkText(const std::string& actual, const std::string& expected, const std::string& what) {
    check(actual == expected, what + " (got \"" + actual + "\", expected \"" + expected + "\")");
}

static std::string joinWords(const DynamicArray<std::string>& words) {
    std::string joined;
    for (int i = 0; i < words.size(); i++)
    {
        if (i > 0)
            joined += " ";
        joined += words.get(i);
    }
    return joined;
}

static std::string ringSlots(const RingQueue<std::string>& queue) {
    std::string joined;
    for (int i = 0; i < queue.capacity(); i++)
    {
        if (i > 0)
            joined += " ";
        joined += queue.slotAt(i).empty() ? "_" : queue.slotAt(i);
    }
    return joined;
}

static std::string chainOf(const HashMap<unsigned long long, int>& map, int bucket) {
    DynamicArray<unsigned long long> keys;
    map.chainKeys(bucket, keys);
    std::string joined;
    for (int i = 0; i < keys.size(); i++)
    {
        if (i > 0)
            joined += " ";
        joined += "L" + std::to_string(keys.get(i));
    }
    return joined;
}

static std::string tokenRow(const std::string& line) {
    DynamicArray<std::string> tokens;
    tokenize(line, tokens);
    return std::to_string(tokens.size()) + ": " + joinWords(tokens);
}

static bool lessScore(const double& a, const double& b) {
    return a < b;
}

static bool heapIs(const MinHeap<double>& heap, double a, double b, double c) {
    return heap.size() == 3 && heap.at(0) == a && heap.at(1) == b && heap.at(2) == c;
}

static int compareExtension(const std::string& a, const std::string& b) {
    return compareIgnoreCase(extensionOf(a), extensionOf(b));
}

static int compareName(const std::string& a, const std::string& b) {
    return compareIgnoreCase(a, b);
}

static int compareTagged(const Tagged& a, const Tagged& b) {
    return a.key - b.key;
}

//Returns the real height; problem gets the first thing that is wrong
static int verifySubtree(const LineNode* node, const LineNode* parent, std::string& problem) {
    if (node == nullptr)
        return 0;
    std::string where = "L" + std::to_string(node->lineId);
    if (node->parent != parent && problem.empty())
        problem = where + ": wrong parent";
    int leftHeight = verifySubtree(node->left, node, problem);
    int rightHeight = verifySubtree(node->right, node, problem);
    int height = (leftHeight > rightHeight ? leftHeight : rightHeight) + 1;
    int leftSize = node->left == nullptr ? 0 : node->left->size;
    int rightSize = node->right == nullptr ? 0 : node->right->size;
    if (problem.empty())
    {
        if (node->height != height)
            problem = where + ": stored height " + std::to_string(node->height) + ", real " + std::to_string(height);
        else if (node->size != leftSize + rightSize + 1)
            problem = where + ": wrong size " + std::to_string(node->size);
        else if (leftHeight - rightHeight > 1 || rightHeight - leftHeight > 1)
            problem = where + ": balance factor " + std::to_string(leftHeight - rightHeight);
    }
    return height;
}

static std::string treeProblem(const LineTree& tree) {
    std::string problem;
    verifySubtree(tree.rootNode(), nullptr, problem);
    return problem;
}

//Line IDs in line order, through next()
static std::string lineOrder(const DocText& text) {
    std::string joined;
    for (LineNode* node = text.first(); node != nullptr; node = LineTree::next(node))
    {
        if (!joined.empty())
            joined += " ";
        joined += "L" + std::to_string(node->lineId);
    }
    return joined;
}

//Text with authors, e.g. "A.[alice] B.[alice]"
static std::string fullText(const DocText& text) {
    std::string joined;
    for (LineNode* node = text.first(); node != nullptr; node = LineTree::next(node))
    {
        if (!joined.empty())
            joined += " ";
        joined += "L" + std::to_string(node->lineId) + ":" + node->text + "[" + node->author + "]";
    }
    return joined;
}

//Tree shape as text: id(size,height){left,right}
static std::string shapeOf(const LineNode* node) {
    if (node == nullptr)
        return "_";
    std::string shape = "L" + std::to_string(node->lineId) + "(" + std::to_string(node->size) + "," +
                        std::to_string(node->height) + ")";
    if (node->left == nullptr && node->right == nullptr)
        return shape;
    return shape + "{" + shapeOf(node->left) + "," + shapeOf(node->right) + "}";
}

static std::string opFields(const Op& op) {
    return opTypeName(op.type) + "(L" + std::to_string(op.lineId) + ", L" + std::to_string(op.anchorId) + ", \"" +
           op.oldText + "\", \"" + op.newText + "\", " + op.oldAuthor + ", " + op.author + ")";
}

//A. B. C. by alice as L1 L2 L3
static void fillAbc(DocText& text) {
    text.insertLine(1, 0, "A.", "alice");
    text.insertLine(2, 1, "B.", "alice");
    text.insertLine(3, 2, "C.", "alice");
}

//The ops the console builds for add, insert n, edit n and delete n
static Op insertOpAt(const DocText& text, int lineNumber, unsigned long long newId, const std::string& line,
                     const std::string& author) {
    unsigned long long anchor = 0;
    if (lineNumber > 1)
        anchor = text.nodeAt(lineNumber - 1)->lineId;
    return makeInsert(newId, anchor, line, author);
}

static Op editOpAt(const DocText& text, int lineNumber, const std::string& line, const std::string& author) {
    LineNode* node = text.nodeAt(lineNumber);
    return makeEdit(node->lineId, node->text, line, node->author, author);
}

static Op deleteOpAt(const DocText& text, int lineNumber, const std::string& author) {
    LineNode* node = text.nodeAt(lineNumber);
    LineNode* above = LineTree::previous(node);
    unsigned long long prevId = above == nullptr ? 0 : above->lineId;
    return makeDelete(node->lineId, prevId, node->text, node->author, author);
}

static void testDynamicArray() {
    DynamicArray<std::string> letters;
    letters.push("a");
    letters.push("b");
    letters.push("c");
    letters.push("d");
    checkEqual(letters.capacity(), 4, "array: capacity 4 holding a b c d");
    letters.push("e");
    checkEqual(letters.capacity(), 8, "array: push e doubles to 8");
    checkEqual(letters.size(), 5, "array: size 5 after push e");
    checkText(joinWords(letters), "a b c d e", "array: e written at index 4");

    letters.insertAt(0, "z");
    letters.insertAt(6, "y");
    letters.insertAt(3, "x");
    checkText(joinWords(letters), "z a b x c d e y", "array: insertAt front, end and middle");
    letters.removeAt(0);
    letters.removeAt(2);
    letters.removeAt(letters.size() - 1);
    checkText(joinWords(letters), "a b c d e", "array: removeAt keeps order");

    DynamicArray<std::string> copy = letters;
    copy.set(0, "changed");
    DynamicArray<std::string> assigned;
    assigned.push("old");
    assigned = letters;
    letters.pop();
    checkText(joinWords(copy), "changed b c d e", "array: copy is deep");
    checkText(joinWords(assigned), "a b c d e", "array: assignment is deep");
    checkText(letters.back(), "d", "array: pop removes the last item");

    //Pushing an item that lives in the array itself while the array grows
    DynamicArray<std::string> words;
    for (int i = 0; i < 4; i++)
        words.push("a word long enough to live on the heap " + std::to_string(i));
    words.push(words.get(0));
    checkText(words.back(), words.get(0), "array: push of its own item while growing");
    words.clear();
    checkEqual(words.size(), 0, "array: clear empties");
    checkEqual(words.capacity(), 8, "array: clear keeps the buffer");
}

static void testRingQueue() {
    RingQueue<std::string> queue;
    //Two pushes and two pops leave the head at slot 2
    queue.push("x");
    queue.push("y");
    queue.pop();
    queue.pop();
    queue.push("op1");
    queue.push("op2");
    queue.push("op3");
    queue.push("op4");
    checkEqual(queue.capacity(), 4, "ring: capacity 4 before");
    checkEqual(queue.headIndex(), 2, "ring: head 2 before");
    checkEqual(queue.size(), 4, "ring: size 4 before");
    checkText(ringSlots(queue), "op3 op4 op1 op2", "ring: slots before");
    checkText(queue.get(0), "op1", "ring: get(0) is slot 2");
    checkText(queue.get(3), "op4", "ring: get(3) wraps to slot 1");

    queue.push("op5");
    checkEqual(queue.capacity(), 8, "ring: capacity 8 after");
    checkEqual(queue.headIndex(), 0, "ring: head 0 after");
    checkEqual(queue.size(), 5, "ring: size 5 after");
    checkText(ringSlots(queue), "op1 op2 op3 op4 op5 _ _ _", "ring: slots after, front to back");

    RingQueue<std::string> copy = queue;
    std::string popped;
    while (queue.size() > 0)
        popped += queue.pop() + " ";
    checkText(popped, "op1 op2 op3 op4 op5 ", "ring: pops in push order");
    checkText(copy.front(), "op1", "ring: copy keeps the front");
    checkText(copy.get(4), "op5", "ring: copy keeps every item");
    copy.clear();
    checkEqual(copy.size(), 0, "ring: clear empties");
    checkEqual(copy.capacity(), 4, "ring: clear goes back to capacity 4");

    //A copy only makes room for the items, not for the other queue's empty slots
    RingQueue<int> wide;
    for (int i = 0; i < 20; i++)
        wide.push(i);
    for (int i = 0; i < 19; i++)
        wide.pop();
    RingQueue<int> narrow;
    narrow = wide;
    check(wide.capacity() == 32 && narrow.capacity() == 4 && narrow.size() == 1 && narrow.get(0) == 19,
          "ring: copy of 1 item from a 32-slot queue has 4 slots");
    RingQueue<int> five;
    for (int i = 0; i < 5; i++)
        five.push(i);
    RingQueue<int> fiveCopy(five);
    check(fiveCopy.capacity() == 8 && fiveCopy.get(4) == 4, "ring: copy of 5 items has 8 slots");
    fiveCopy.push(5);
    fiveCopy.push(6);
    fiveCopy.push(7);
    fiveCopy.push(8);
    check(fiveCopy.capacity() == 16 && fiveCopy.size() == 9 && fiveCopy.get(8) == 8, "ring: a copy still grows");

    RingQueue<int> numbers;
    int nextIn = 0;
    int nextOut = 0;
    bool inOrder = true;
    for (int round = 0; round < 200; round++)
    {
        numbers.push(nextIn++);
        numbers.push(nextIn++);
        if (numbers.pop() != nextOut++)
            inOrder = false;
        for (int i = 0; i < numbers.size(); i++)
        {
            if (numbers.get(i) != nextOut + i)
                inOrder = false;
        }
    }
    check(inOrder, "ring: 200 rounds of push, push, pop stay in order");
}

static void testStack() {
    Stack<std::string> chain;
    chain.push("c4");
    chain.push("c2");
    chain.push("c1");
    checkText(chain.top(), "c1", "stack: c1 on top");
    checkEqual(chain.size(), 3, "stack: size 3");
    std::string popped = chain.pop();
    popped += " " + chain.pop();
    popped += " " + chain.pop();
    checkText(popped, "c1 c2 c4", "stack: pops c1, c2, c4 for view c4");
    check(chain.isEmpty(), "stack: empty after three pops");
}

static void testHashing() {
    checkEqual(intHash(1), 2654435761, "hash: intHash(1)");
    checkEqual(intHash(2), 1013904226, "hash: intHash(2)");
    checkEqual(intHash(9), 2415085369, "hash: intHash(9)");
    checkEqual(intHash(10), 774553834, "hash: intHash(10)");
    checkEqual(fnv1a(""), 2166136261, "hash: fnv1a of the empty string");
    checkEqual(fnv1a("a"), 3826002220, "hash: fnv1a of a");
    checkEqual(djb2(""), 5381, "hash: djb2 of the empty string");
    checkEqual(djb2("a"), 177670, "hash: djb2 of a");
    check(djb2("a sentence long enough to overflow thirty-two bits") <= 0xFFFFFFFF, "hash: djb2 stays in 32 bits");
    checkEqual(bloomPosition(1000, 37, 0, 64), 40, "hash: bloom position 0");
    checkEqual(bloomPosition(1000, 37, 1, 64), 13, "hash: bloom position 1");
    checkEqual(bloomPosition(1000, 37, 2, 64), 50, "hash: bloom position 2");
    Lcg random(42);
    checkEqual(random.next(), 1250496027, "lcg: first value from seed 42");
    checkEqual(random.next(), 1116302264, "lcg: second value");
    checkEqual(random.next(), 1000676753, "lcg: third value");

    //The lowest bit of the state just alternates, so below(2) must not follow it
    Lcg coin(42);
    bool repeated = false;
    long long previous = coin.below(2);
    for (int i = 0; i < 20; i++)
    {
        long long side = coin.below(2);
        if (side == previous)
            repeated = true;
        previous = side;
    }
    check(repeated, "lcg: below(2) does not simply alternate");
    Lcg high(42);
    checkEqual(high.below(1000), (1250496027 >> 16) % 1000, "lcg: below uses the high bits");
}

static void testHashMap() {
    //PRD 5.1: 8 buckets holding L1-L5 and L9
    HashMap<unsigned long long, int> lines;
    lines.put(1, 101);
    lines.put(2, 102);
    lines.put(3, 103);
    lines.put(4, 104);
    lines.put(5, 105);
    lines.put(9, 109);
    checkText(chainOf(lines, 1), "L1 L9", "map: bucket 1 is L1 -> L9");
    checkEqual(lines.bucketCount(), 8, "map: 6 entries in 8 buckets is 0.75, no rehash");
    lines.put(10, 110);
    checkEqual(lines.bucketCount(), 16, "map: the 7th entry grows the table to 16");
    checkText(chainOf(lines, 1), "L1", "map: L1 in bucket 1 after the rehash");
    checkText(chainOf(lines, 9), "L9", "map: L9 in bucket 9 after the rehash");
    checkText(chainOf(lines, 2), "L2", "map: L2 in bucket 2 after the rehash");
    checkText(chainOf(lines, 10), "L10", "map: L10 in bucket 10 after the rehash");
    checkEqual(lines.size(), 7, "map: 7 entries");
    checkEqual(*lines.find(10), 110, "map: find after the rehash");
    check(lines.find(6) == nullptr, "map: a missing key gives nullptr");

    //Without a rehash, L10 joins bucket 2 at the end of the chain
    HashMap<unsigned long long, int> small;
    small.put(2, 102);
    small.put(10, 110);
    checkText(chainOf(small, 2), "L2 L10", "map: L10 at the end of bucket 2's chain");
    small.put(18, 118);
    small.put(10, 210);
    checkEqual(small.size(), 3, "map: overwriting does not add");
    checkEqual(*small.find(10), 210, "map: overwriting replaces the value");
    check(small.remove(10), "map: remove from the middle of a chain");
    checkText(chainOf(small, 2), "L2 L18", "map: chain after removing the middle");
    check(small.remove(2), "map: remove from the front of a chain");
    check(small.remove(18), "map: remove from the end of a chain");
    check(!small.remove(18), "map: removing twice fails");
    checkEqual(small.size(), 0, "map: empty after the removals");

    HashMap<std::string, int> paths;
    paths.put("/", 0);
    paths.put("/university", 1);
    paths.put("/university/notes.txt", 2);
    check(paths.contains("/university"), "map: string key found");
    check(!paths.contains("/University"), "map: string keys are case-sensitive");

    HashMap<unsigned long long, unsigned long long> many;
    for (unsigned long long id = 1; id <= 1000; id++)
        many.put(id, id * 7);
    checkEqual(many.bucketCount(), 2048, "map: 1000 entries end in 2048 buckets");
    for (unsigned long long id = 2; id <= 1000; id += 2)
        many.remove(id);
    bool allRight = many.size() == 500;
    for (unsigned long long id = 1; id <= 1000; id++)
    {
        const unsigned long long* value = many.find(id);
        if (id % 2 == 1 && (value == nullptr || *value != id * 7))
            allRight = false;
        if (id % 2 == 0 && value != nullptr)
            allRight = false;
    }
    check(allRight, "map: 1000 puts and 500 removes");
    DynamicArray<unsigned long long> keys;
    many.collectKeys(keys);
    checkEqual(keys.size(), 500, "map: collectKeys returns every key");
    many.clear();
    checkEqual(many.size(), 0, "map: clear empties");
    many.put(5, 1);
    check(many.contains(5), "map: usable after clear");

    HashSet<std::string> words;
    check(words.add("spam"), "set: first add");
    check(!words.add("spam"), "set: adding the same word again fails");
    words.add("scam");
    check(words.contains("scam") && words.contains("spam"), "set: contains both words");
    checkEqual(words.size(), 2, "set: size 2");
    check(words.remove("spam") && !words.contains("spam"), "set: remove");
    DynamicArray<std::string> left;
    words.collect(left);
    checkText(joinWords(left), "scam", "set: collect");
}

static void testMinHeap() {
    //PRD 5.1: k = 3, scores 0.10, 0.71, 0.05, 0.40, 0.92
    MinHeap<double> heap(3, lessScore);
    heap.offer(0.10);
    heap.offer(0.71);
    heap.offer(0.05);
    check(heapIs(heap, 0.05, 0.71, 0.10), "heap: three pushes give [0.05 0.71 0.10]");
    heap.offer(0.40);
    check(heapIs(heap, 0.10, 0.71, 0.40), "heap: 0.40 replaces the root, [0.10 0.71 0.40]");
    heap.offer(0.92);
    check(heapIs(heap, 0.40, 0.71, 0.92), "heap: 0.92 replaces the root, [0.40 0.71 0.92]");
    heap.offer(0.20);
    heap.offer(0.40);
    check(heapIs(heap, 0.40, 0.71, 0.92), "heap: smaller than or equal to the root is dropped");
    double third = heap.pop();
    double second = heap.pop();
    double first = heap.pop();
    check(first == 0.92 && second == 0.71 && third == 0.40, "heap: result 0.92, 0.71, 0.40");
    checkEqual(heap.size(), 0, "heap: empty after three pops");
}

static void testSort() {
    DynamicArray<std::string> files;
    files.push("notes.txt");
    files.push("draft.txt");
    files.push("data.csv");
    files.push("todo.md");
    DynamicArray<std::string> up = files;
    stableSort(up, compareExtension, false);
    checkText(joinWords(up), "data.csv todo.md notes.txt draft.txt", "sort: by extension, notes.txt stays ahead");
    DynamicArray<std::string> down = files;
    stableSort(down, compareExtension, true);
    checkText(joinWords(down), "notes.txt draft.txt todo.md data.csv", "sort: descending keeps ties in order");

    DynamicArray<std::string> names;
    names.push("b.txt");
    names.push("A.txt");
    names.push("a.txt");
    names.push("C.txt");
    DynamicArray<std::string> namesDown = names;
    stableSort(names, compareName, false);
    checkText(joinWords(names), "A.txt a.txt b.txt C.txt", "sort: names ignore case, ties keep creation order");
    stableSort(namesDown, compareName, true);
    checkText(joinWords(namesDown), "C.txt b.txt A.txt a.txt", "sort: names descending, ties keep creation order");

    DynamicArray<std::string> one;
    one.push("only");
    stableSort(one, compareName, false);
    checkText(joinWords(one), "only", "sort: a single item");

    Lcg random(7);
    DynamicArray<Tagged> tagged;
    for (int i = 0; i < 500; i++)
    {
        Tagged item;
        item.key = (int)random.below(10);
        item.order = i;
        tagged.push(item);
    }
    stableSort(tagged, compareTagged, false);
    bool stable = true;
    for (int i = 1; i < tagged.size(); i++)
    {
        const Tagged& before = tagged.get(i - 1);
        const Tagged& after = tagged.get(i);
        if (before.key > after.key || (before.key == after.key && before.order > after.order))
            stable = false;
    }
    check(stable, "sort: 500 items with 10 keys come out sorted and stable");
}

static void testTextUtils() {
    //PRD 2.2 token table
    checkText(tokenRow("Eggs, Flour!"), "2: eggs flour", "tokens: Eggs, Flour!");
    checkText(tokenRow("Room 101"), "2: room 101", "tokens: Room 101");
    checkText(tokenRow("Pay $5 by 5pm"), "4: pay 5 by 5pm", "tokens: Pay $5 by 5pm");
    checkText(tokenRow("don't stop"), "3: don t stop", "tokens: don't stop");
    checkText(tokenRow("well-known"), "2: well known", "tokens: well-known");
    checkText(tokenRow("snake_case"), "2: snake case", "tokens: snake_case");
    checkText(tokenRow("notes.txt"), "2: notes txt", "tokens: notes.txt");
    checkText(tokenRow("See [[notes.txt]]"), "3: see notes txt", "tokens: See [[notes.txt]]");
    checkText(tokenRow("Caf\xc3\xa9 au lait"), "3: caf au lait", "tokens: Cafe au lait with the accent");
    checkText(tokenRow("to be or not to be"), "6: to be or not to be", "tokens: to be or not to be");
    checkText(tokenRow("--- !!! ---"), "0: ", "tokens: --- !!! ---");
    checkText(tokenRow(""), "0: ", "tokens: empty line");
    DynamicArray<std::string> distinct;
    distinct.push("kept");
    distinctTokens("to be or not to be", distinct);
    checkText(joinWords(distinct), "kept to be or not", "tokens: 4 distinct, appended after what was there");
    DynamicArray<std::string> document;
    tokenize("Eggs and flour.", document);
    tokenize("Add milk.", document);
    checkText(joinWords(document), "eggs and flour add milk", "tokens: two lines joined in order");

    //PRD 3.2 names, extensions and authors
    check(isValidName("notes.txt"), "name: notes.txt");
    check(isValidName("my_notes-2.md"), "name: my_notes-2.md");
    check(isValidName("README"), "name: README");
    check(isValidName(std::string(32, 'a')), "name: 32 characters");
    check(!isValidName("notes@home.txt"), "name: notes@home.txt is invalid");
    check(!isValidName("my notes.txt"), "name: a space is invalid");
    check(!isValidName("a/b"), "name: a slash is invalid");
    check(!isValidName(""), "name: empty is invalid");
    check(!isValidName(std::string(33, 'a')), "name: 33 characters is invalid");
    check(!isValidName(".") && !isValidName(".."), "name: . and .. are invalid");
    checkText(extensionOf("notes.txt"), "txt", "extension: notes.txt");
    checkText(extensionOf("archive.tar.gz"), "gz", "extension: archive.tar.gz");
    checkText(extensionOf("README"), "", "extension: README has none");
    check(isValidAuthor("alice") && isValidAuthor("Bob7"), "author: alice and Bob7");
    check(isValidAuthor(std::string(16, 'b')), "author: 16 characters");
    check(!isValidAuthor("bob-1"), "author: bob-1 is invalid");
    check(!isValidAuthor(""), "author: empty is invalid");
    check(!isValidAuthor(std::string(17, 'b')), "author: 17 characters is invalid");
    check(isWordToken("spam") && !isWordToken("Spam!") && !isWordToken(""), "word: letters and digits only");
    checkEqual(compareIgnoreCase("Notes.txt", "notes.txt"), 0, "compare: case is ignored");
    check(compareIgnoreCase("apple", "Banana") < 0, "compare: apple before Banana");
    check(compareIgnoreCase("abcd", "abc") > 0, "compare: a longer name after its prefix");
    checkText(toLowerString("SPAM-free 2"), "spam-free 2", "lowercase: letters only");

    long long value = -1;
    check(parseCount("42", value) && value == 42, "number: 42");
    check(parseCount("007", value) && value == 7, "number: leading zeros");
    check(parseCount("999999999", value) && value == 999999999, "number: nine digits");
    check(!parseCount("1000000000", value), "number: ten digits is too big");
    check(!parseCount("", value) && !parseCount("-1", value) && !parseCount("2a", value), "number: digits only");

    checkText(padRight("ab", 4), "ab  ", "pad: right");
    checkText(padRight("abcd", 4), "abcd ", "pad: right still adds one space when full");
    checkText(padLeft("36", 6), "    36", "pad: left");
    checkText(padLeft("1234567", 6), "1234567", "pad: left when already wide");
    checkText(plural(1, "line"), "1 line", "plural: 1 line");
    checkText(plural(2, "line"), "2 lines", "plural: 2 lines");
    checkText(plural(0, "document"), "0 documents", "plural: 0 documents");
    checkEqual(roundPercent(5, 7), 71, "percent: 5/7");
    checkEqual(roundPercent(4, 7), 57, "percent: 4/7");
    checkEqual(roundPercent(4, 21), 19, "percent: 4/21");
    checkEqual(roundPercent(1, 200), 1, "percent: a half rounds up");
    checkText(formatHundredths(91), "0.91", "hundredths: 91");
    checkText(formatHundredths(1234), "12.34", "hundredths: 1234");
    checkText(formatHundredths(5), "0.05", "hundredths: 5");

    double rate = powInt(1 - expApprox(-0.7), 7);
    checkText(formatHundredths((long long)(rate * 10000 + 0.5)), "0.82", "formula: (1 - e^-0.7)^7 is 0.82 percent");
    check(expApprox(0) == 1, "exp: e^0 is 1");
    double e = expApprox(1);
    check(e > 2.718281828 && e < 2.718281829, "exp: e^1");
    double tiny = expApprox(-20);
    check(tiny > 2.0611536e-9 && tiny < 2.0611537e-9, "exp: e^-20");
}

static void testCommandLine() {
    CommandLine plain;
    parseCommandLine("  ls   name  desc ", plain);
    checkText(joinWords(plain.words), "ls name desc", "parse: runs of spaces count as one");
    check(!plain.hasText && !plain.badQuote && !plain.trailing, "parse: no quote");

    CommandLine quoted;
    parseCommandLine("as alice add \"She said \\\"hi\\\".\"", quoted);
    checkText(joinWords(quoted.words), "as alice add", "parse: words stop at the first quote");
    checkText(quoted.text, "She said \"hi\".", "parse: \\\" becomes a quote");
    checkEqual((long long)quoted.text.size(), 14, "parse: the PRD example stores 14 characters");
    check(quoted.hasText && !quoted.trailing, "parse: closed quote");

    CommandLine backslash;
    parseCommandLine("as a add \"C:\\temp\"   ", backslash);
    checkText(backslash.text, "C:\\temp", "parse: other backslashes stay");
    check(backslash.hasText && !backslash.trailing, "parse: spaces after the quote are fine");

    CommandLine empty;
    parseCommandLine("as a add \"\"", empty);
    check(empty.hasText && empty.text.empty(), "parse: empty text");

    CommandLine trailing;
    parseCommandLine("as a add \"Hi.\" x", trailing);
    check(trailing.hasText && trailing.trailing, "parse: text after the closing quote");

    CommandLine open;
    parseCommandLine("as a add \"Hi.", open);
    check(open.badQuote && !open.hasText, "parse: quote never closed");

    CommandLine glued;
    parseCommandLine("as a add\"Hi.\"", glued);
    checkText(joinWords(glued.words), "as a add", "parse: a quote also ends the word before it");
    checkText(glued.text, "Hi.", "parse: glued text");

    check(isSkippedLine(""), "skip: empty line");
    check(isSkippedLine("  \t "), "skip: spaces and tabs only");
    check(isSkippedLine("   # note"), "skip: comment after spaces");
    check(!isSkippedLine("pwd # not a comment"), "skip: # later in the line");
    checkText(stripCarriageReturn("pwd\r"), "pwd", "strip: trailing \\r");
    checkText(stripCarriageReturn("pwd"), "pwd", "strip: nothing to strip");
}

static void testLineTreeRotations() {
    //PRD 5.3.1: adding A, B, C rotates left at A
    LineTree abc;
    LineNode* a = abc.insertAfter(nullptr, 1, "A", "alice");
    LineNode* b = abc.insertAfter(a, 2, "B", "alice");
    checkText(shapeOf(abc.rootNode()), "L1(2,2){_,L2(1,1)}", "avl: A then B, A has right child B");
    LineNode* c = abc.insertAfter(b, 3, "C", "alice");
    checkText(shapeOf(abc.rootNode()), "L2(3,2){L1(1,1),L3(1,1)}", "avl: C rotates left at A");
    check(abc.rootNode() == b && a->parent == b && c->parent == b && b->parent == nullptr,
          "avl: parents after the left rotation");
    check(abc.select(3) == c, "avl: select(3) is C");
    check(abc.select(1) == a && abc.select(2) == b, "avl: select(1) and select(2)");
    check(abc.select(0) == nullptr && abc.select(4) == nullptr, "avl: select out of range");
    checkEqual(abc.rank(c), 3, "avl: rank(C)");
    checkEqual(abc.rank(a), 1, "avl: rank(A)");
    check(abc.first() == a && abc.last() == c, "avl: first and last");
    check(LineTree::next(c) == nullptr && LineTree::previous(a) == nullptr, "avl: no line after C or before A");

    //A with right child C; insert B after A goes under C and needs a right-left double rotation
    LineTree doubled;
    LineNode* da = doubled.insertAfter(nullptr, 1, "A", "alice");
    LineNode* dc = doubled.insertAfter(da, 3, "C", "alice");
    checkText(shapeOf(doubled.rootNode()), "L1(2,2){_,L3(1,1)}", "avl: A (size 2) with right child C");
    LineNode* db = doubled.insertAfter(da, 2, "B", "bob");
    checkText(shapeOf(doubled.rootNode()), "L2(3,2){L1(1,1),L3(1,1)}", "avl: right-left double rotation");
    check(da->parent == db && dc->parent == db && db->parent == nullptr, "avl: parents after the double rotation");
    check(doubled.select(2) == db, "avl: B is line 2");

    //D(5){B(3){A,C}, E}, built by inserting D, B on top, E after D, A on top, C after B
    LineTree five;
    LineNode* nd = five.insertAfter(nullptr, 4, "D", "alice");
    LineNode* nb = five.insertAfter(nullptr, 2, "B", "alice");
    LineNode* ne = five.insertAfter(nd, 5, "E", "alice");
    LineNode* na = five.insertAfter(nullptr, 1, "A", "alice");
    LineNode* nc = five.insertAfter(nb, 3, "C", "alice");
    checkText(shapeOf(five.rootNode()), "L4(5,3){L2(3,2){L1(1,1),L3(1,1)},L5(1,1)}", "avl: D(5){B(3){A,C}, E}");
    checkEqual(five.rank(ne), 5, "avl: E is line 5");
    five.erase(ne);
    checkText(shapeOf(five.rootNode()), "L2(4,3){L1(1,1),L4(2,2){L3(1,1),_}}",
              "avl: delete 5 gives one right rotation at D");
    check(five.rootNode() == nb && na->parent == nb && nd->parent == nb && nc->parent == nd,
          "avl: parents after the delete rotation");
    checkText(treeProblem(five), "", "avl: tree valid after delete 5");

    //The same delete one level down: the parent above still loses one from its size
    LineTree deeper;
    LineNode* top = deeper.insertAfter(nullptr, 10, "T", "alice");
    LineNode* d2 = deeper.insertAfter(top, 4, "D", "alice");
    LineNode* x1 = deeper.insertAfter(nullptr, 20, "X", "alice");
    LineNode* x2 = deeper.insertAfter(x1, 21, "Y", "alice");
    LineNode* x3 = deeper.insertAfter(x2, 22, "Z", "alice");
    LineNode* b2 = deeper.insertAfter(top, 2, "B", "alice");
    LineNode* e2 = deeper.insertAfter(d2, 5, "E", "alice");
    LineNode* a2 = deeper.insertAfter(top, 1, "A", "alice");
    deeper.insertAfter(b2, 3, "C", "alice");
    deeper.insertAfter(x3, 23, "W", "alice");
    checkText(shapeOf(deeper.rootNode()),
              "L10(10,4){L21(4,3){L20(1,1),L22(2,2){_,L23(1,1)}},L4(5,3){L2(3,2){L1(1,1),L3(1,1)},L5(1,1)}}",
              "avl: D(5){B(3){A,C}, E} as the right subtree of T");
    checkText(treeProblem(deeper), "", "avl: bigger tree valid");
    deeper.erase(e2);
    checkText(shapeOf(deeper.rootNode()),
              "L10(9,4){L21(4,3){L20(1,1),L22(2,2){_,L23(1,1)}},L2(4,3){L1(1,1),L4(2,2){L3(1,1),_}}}",
              "avl: rotation below T keeps height 3 and T's size drops to 9");
    check(deeper.rootNode()->right == b2 && b2->parent == top && a2->parent == b2, "avl: B relinked under T");
}

static void testLineTreeErase() {
    DocText text;
    LineNode* nodes[8];
    nodes[0] = nullptr;
    for (unsigned long long id = 1; id <= 7; id++)
        nodes[id] = text.insertLine(id, id - 1, "line " + std::to_string(id), "alice");
    const LineTree& tree = text.lineTree();
    checkText(shapeOf(tree.rootNode()), "L4(7,3){L2(3,2){L1(1,1),L3(1,1)},L6(3,2){L5(1,1),L7(1,1)}}",
              "erase: seven added lines form a perfect tree");

    //Two children, successor deeper down: L5 itself moves to the root
    text.eraseLine(4);
    checkText(shapeOf(tree.rootNode()), "L5(6,3){L2(3,2){L1(1,1),L3(1,1)},L6(2,2){_,L7(1,1)}}",
              "erase: root with two children, successor L5 relinked");
    check(tree.rootNode() == nodes[5], "erase: the successor node object is now the root");
    bool samePointers = true;
    for (unsigned long long id = 1; id <= 7; id++)
    {
        if (id == 4)
            continue;
        if (text.find(id) != nodes[id] || nodes[id]->lineId != id || nodes[id]->text != "line " + std::to_string(id))
            samePointers = false;
    }
    check(samePointers, "erase: every other line keeps its node, ID and text");
    check(text.find(4) == nullptr, "erase: L4 gone from the map");
    checkText(lineOrder(text), "L1 L2 L3 L5 L6 L7", "erase: order after removing L4");
    checkText(treeProblem(tree), "", "erase: tree valid after removing L4");

    //Two children, successor is the right child itself
    text.eraseLine(2);
    checkText(shapeOf(tree.rootNode()), "L5(5,3){L3(2,2){L1(1,1),_},L6(2,2){_,L7(1,1)}}",
              "erase: successor L3 is the right child");
    check(text.find(3) == nodes[3] && nodes[1]->parent == nodes[3], "erase: L3 takes L2's place with L1 below");

    text.eraseLine(5);
    checkText(shapeOf(tree.rootNode()), "L6(4,3){L3(2,2){L1(1,1),_},L7(1,1)}", "erase: root again, L6 moves up");
    //Leaf removal that unbalances the root
    text.eraseLine(7);
    checkText(shapeOf(tree.rootNode()), "L3(3,2){L1(1,1),L6(1,1)}", "erase: leaf L7, right rotation at the root");
    checkText(treeProblem(tree), "", "erase: tree valid after the rotation");
    checkEqual(text.lineMap().size(), 3, "erase: map holds three lines");

    text.eraseLine(3);
    text.eraseLine(1);
    text.eraseLine(6);
    check(tree.rootNode() == nullptr && text.lineCount() == 0 && text.first() == nullptr, "erase: down to empty");
    text.eraseLine(6);
    checkEqual(text.lineCount(), 0, "erase: missing line does nothing");

    //Insert at the top: anchor 0
    DocText abc;
    fillAbc(abc);
    abc.insertLine(4, 0, "Z.", "bob");
    checkText(lineOrder(abc), "L4 L1 L2 L3", "top: anchor 0 inserts before line 1");
    check(abc.nodeAt(1) == abc.find(4), "top: line 1 is L4");
    checkEqual(abc.lineNumberOf(3), 4, "top: L3 is line 4");
    checkEqual(abc.lineNumberOf(9), 0, "top: missing line has number 0");
    check(abc.nodeAt(5) == nullptr && abc.nodeAt(0) == nullptr, "top: nodeAt out of range");
    DocText empty;
    empty.insertLine(7, 0, "only", "carol");
    checkText(fullText(empty), "L7:only[carol]", "top: first line of an empty text");
    check(empty.lineTree().rootNode()->parent == nullptr, "top: root has no parent");
}

static void testLineTreeEdgeCases() {
    //Left-right double rotation on insert: C, A on top, B after A
    LineTree leftRight;
    LineNode* lc = leftRight.insertAfter(nullptr, 3, "C", "alice");
    LineNode* la = leftRight.insertAfter(nullptr, 1, "A", "alice");
    LineNode* lb = leftRight.insertAfter(la, 2, "B", "alice");
    checkText(shapeOf(leftRight.rootNode()), "L2(3,2){L1(1,1),L3(1,1)}",
              "edge: left-right double rotation on insert");
    check(leftRight.rootNode() == lb && la->parent == lb && lc->parent == lb, "edge: parents after left-right");

    //Left-right double rotation on erase: L4{L1{_,L2},L5} loses L5
    DocText eraseLr;
    eraseLr.insertLine(4, 0, "D", "alice");
    eraseLr.insertLine(1, 0, "A", "alice");
    eraseLr.insertLine(5, 4, "E", "alice");
    eraseLr.insertLine(2, 1, "B", "alice");
    checkText(shapeOf(eraseLr.lineTree().rootNode()), "L4(4,3){L1(2,2){_,L2(1,1)},L5(1,1)}", "edge: L4{L1{_,L2},L5}");
    eraseLr.eraseLine(5);
    checkText(shapeOf(eraseLr.lineTree().rootNode()), "L2(3,2){L1(1,1),L4(1,1)}",
              "edge: left-right double rotation on erase");
    checkText(treeProblem(eraseLr.lineTree()), "", "edge: valid after left-right erase");

    //Root with only one child
    DocText rightOnly;
    rightOnly.insertLine(1, 0, "A", "alice");
    LineNode* onlyRight = rightOnly.insertLine(2, 1, "B", "alice");
    rightOnly.eraseLine(1);
    check(rightOnly.lineTree().rootNode() == onlyRight && onlyRight->parent == nullptr,
          "edge: root with right child only");
    checkText(shapeOf(rightOnly.lineTree().rootNode()), "L2(1,1)", "edge: right child becomes the root");
    DocText leftOnly;
    leftOnly.insertLine(2, 0, "B", "alice");
    LineNode* onlyLeft = leftOnly.insertLine(1, 0, "A", "alice");
    leftOnly.eraseLine(2);
    check(leftOnly.lineTree().rootNode() == onlyLeft && onlyLeft->parent == nullptr, "edge: root with left child only");
    check(leftOnly.first() == onlyLeft && leftOnly.last() == onlyLeft, "edge: one line is first and last");

    //Two children where the successor has a right child of its own
    DocText deep;
    deep.insertLine(3, 0, "c", "alice");
    deep.insertLine(2, 0, "b", "alice");
    deep.insertLine(6, 3, "f", "alice");
    deep.insertLine(1, 0, "a", "alice");
    LineNode* successor = deep.insertLine(4, 3, "d", "alice");
    deep.insertLine(7, 6, "g", "alice");
    LineNode* successorChild = deep.insertLine(5, 4, "e", "alice");
    deep.insertLine(8, 7, "h", "alice");
    checkText(shapeOf(deep.lineTree().rootNode()),
              "L3(8,4){L2(2,2){L1(1,1),_},L6(5,3){L4(2,2){_,L5(1,1)},L7(2,2){_,L8(1,1)}}}",
              "edge: successor L4 has right child L5");
    deep.eraseLine(3);
    checkText(shapeOf(deep.lineTree().rootNode()),
              "L4(7,4){L2(2,2){L1(1,1),_},L6(4,3){L5(1,1),L7(2,2){_,L8(1,1)}}}",
              "edge: L4 moves to the root, L5 goes under L6");
    check(deep.lineTree().rootNode() == successor && successorChild->parent == deep.find(6),
          "edge: same node objects after the relink");
    checkText(lineOrder(deep), "L1 L2 L4 L5 L6 L7 L8", "edge: order after removing L3");
    checkText(treeProblem(deep.lineTree()), "", "edge: valid after removing L3");

    //Two children and a rotation: L6 replaces L5, then the root is left-heavy
    DocText rotating;
    rotating.insertLine(5, 0, "e", "alice");
    rotating.insertLine(3, 0, "c", "alice");
    LineNode* r6 = rotating.insertLine(6, 5, "f", "alice");
    rotating.insertLine(2, 0, "b", "alice");
    LineNode* r4 = rotating.insertLine(4, 3, "d", "alice");
    rotating.insertLine(7, 6, "g", "alice");
    rotating.insertLine(1, 0, "a", "alice");
    checkText(shapeOf(rotating.lineTree().rootNode()),
              "L5(7,4){L3(4,3){L2(2,2){L1(1,1),_},L4(1,1)},L6(2,2){_,L7(1,1)}}", "edge: L5 root before erase");
    rotating.eraseLine(5);
    checkText(shapeOf(rotating.lineTree().rootNode()),
              "L3(6,3){L2(2,2){L1(1,1),_},L6(3,2){L4(1,1),L7(1,1)}}",
              "edge: two-children erase followed by a right rotation");
    check(r4->parent == r6 && r6->parent == rotating.find(3), "edge: parents after erase and rotation");
    checkText(lineOrder(rotating), "L1 L2 L3 L4 L6 L7", "edge: order after erase and rotation");

    //Edits of a missing line change nothing
    DocText missing;
    fillAbc(missing);
    missing.editLine(99, "X", "zoe");
    missing.applyOp(makeEdit(99, "old", "new", "alice", "zoe"));
    checkText(fullText(missing), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "edge: edit of a missing line does nothing");

    //Copy and swap with itself, and an empty copy
    DocText self;
    fillAbc(self);
    self.copyFrom(self);
    self.swapWith(self);
    checkText(fullText(self), "L1:A.[alice] L2:B.[alice] L3:C.[alice]",
              "edge: copy and swap with itself change nothing");
    checkEqual(self.lineMap().size(), 3, "edge: map intact after self copy");
    DocText nothing;
    self.copyFrom(nothing);
    check(self.lineCount() == 0 && self.lineMap().size() == 0 && self.first() == nullptr,
          "edge: copying an empty text");
    LineTree one;
    LineTree two;
    LineNode* lone = one.insertAfter(nullptr, 1, "A", "alice");
    one.swapWith(two);
    check(one.size() == 0 && two.size() == 1 && two.rootNode() == lone, "edge: tree swap moves the root");
}

static void testLineTreeRandom() {
    DocText text;
    DynamicArray<unsigned long long> expected;
    DynamicArray<LineNode*> nodes;
    Lcg random(2026);
    unsigned long long nextId = 1;
    std::string problem;
    int largest = 0;
    int inserts = 0;
    int erases = 0;
    for (int step = 0; step < 3000 && problem.empty(); step++)
    {
        //First half grows the text, second half shrinks it
        unsigned long long insertChance = step < 1500 ? 7 : 3;
        if (expected.size() == 0 || random.below(10) < insertChance)
        {
            int position = (int)random.below(expected.size() + 1);
            unsigned long long anchor = position == 0 ? 0 : expected.get(position - 1);
            LineNode* node = text.insertLine(nextId, anchor, "line " + std::to_string(nextId), "alice");
            expected.insertAt(position, nextId);
            nodes.insertAt(position, node);
            nextId++;
            inserts++;
        }
        else
        {
            int position = (int)random.below(expected.size());
            text.eraseLine(expected.get(position));
            expected.removeAt(position);
            nodes.removeAt(position);
            erases++;
        }
        if (expected.size() > largest)
            largest = expected.size();

        //Full check after every operation
        std::string where = "step " + std::to_string(step) + ": ";
        std::string shape = treeProblem(text.lineTree());
        if (!shape.empty())
            problem = where + shape;
        else if (text.lineCount() != expected.size() || text.lineMap().size() != expected.size())
            problem = where + "line count or map size wrong";
        int index = 0;
        for (LineNode* node = text.first(); node != nullptr && problem.empty(); node = LineTree::next(node))
        {
            if (index >= expected.size() || node->lineId != expected.get(index) || node != nodes.get(index))
                problem = where + "in-order sequence differs at line " + std::to_string(index + 1);
            else if (text.find(node->lineId) != node || text.lineTree().rank(node) != index + 1)
                problem = where + "map or rank wrong at line " + std::to_string(index + 1);
            else if (text.nodeAt(index + 1) != node)
                problem = where + "select wrong at line " + std::to_string(index + 1);
            index++;
        }
        if (problem.empty() && index != expected.size())
            problem = where + "walk ended early";
        index = expected.size() - 1;
        for (LineNode* node = text.last(); node != nullptr && problem.empty(); node = LineTree::previous(node))
        {
            if (index < 0 || node != nodes.get(index))
                problem = where + "backward walk differs";
            index--;
        }
    }
    checkText(problem, "", "random: 3000 inserts and erases match the plain array");
    checkEqual(inserts + erases, 3000, "random: 3000 operations ran");
    check(largest >= 300, "random: text grew past 300 lines (" + std::to_string(largest) + ")");
    check(erases >= 1000, "random: at least 1000 erases (" + std::to_string(erases) + ")");
}

static void testOperations() {
    //PRD 5.3.3 table, each row from a fresh A. B. C. with next free L4
    DocText added;
    fillAbc(added);
    Op add = insertOpAt(added, 4, 4, "D.", "bob");
    checkText(opFields(add), "InsertLine(L4, L3, \"\", \"D.\", , bob)", "op: as bob add \"D.\"");
    added.applyOp(add);
    checkText(fullText(added), "L1:A.[alice] L2:B.[alice] L3:C.[alice] L4:D.[bob]", "op: add applied");
    checkText(opFields(inverseOf(add)), "DeleteLine(L4, L3, \"D.\", \"\", bob, bob)", "op: inverse of the add");
    added.applyInverse(add);
    checkText(fullText(added), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "op: add undone");

    DocText topped;
    fillAbc(topped);
    Op top = insertOpAt(topped, 1, 4, "Z.", "bob");
    checkText(opFields(top), "InsertLine(L4, L0, \"\", \"Z.\", , bob)", "op: as bob insert 1 \"Z.\"");
    topped.applyOp(top);
    checkText(fullText(topped), "L4:Z.[bob] L1:A.[alice] L2:B.[alice] L3:C.[alice]", "op: insert 1 applied");
    topped.applyInverse(top);
    checkText(fullText(topped), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "op: insert 1 undone");

    DocText middle;
    fillAbc(middle);
    Op insert3 = insertOpAt(middle, 3, 4, "Y.", "bob");
    checkText(opFields(insert3), "InsertLine(L4, L2, \"\", \"Y.\", , bob)", "op: as bob insert 3 \"Y.\"");
    middle.applyOp(insert3);
    checkText(fullText(middle), "L1:A.[alice] L2:B.[alice] L4:Y.[bob] L3:C.[alice]", "op: insert 3 applied");
    middle.applyInverse(insert3);
    checkText(fullText(middle), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "op: insert 3 undone");

    DocText edited;
    fillAbc(edited);
    Op edit = editOpAt(edited, 2, "B2.", "bob");
    checkText(opFields(edit), "EditLine(L2, L0, \"B.\", \"B2.\", alice, bob)", "op: as bob edit 2 \"B2.\"");
    edited.applyOp(edit);
    checkText(fullText(edited), "L1:A.[alice] L2:B2.[bob] L3:C.[alice]", "op: edit applied, author bob");
    checkText(opFields(inverseOf(edit)), "EditLine(L2, L0, \"B2.\", \"B.\", bob, alice)", "op: inverse of the edit");
    edited.applyInverse(edit);
    checkText(fullText(edited), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "op: edit undone, author alice again");

    DocText deleted;
    fillAbc(deleted);
    LineNode* lineC = deleted.find(3);
    Op remove = deleteOpAt(deleted, 2, "bob");
    checkText(opFields(remove), "DeleteLine(L2, L1, \"B.\", \"\", alice, bob)", "op: as bob delete 2");
    deleted.applyOp(remove);
    checkText(fullText(deleted), "L1:A.[alice] L3:C.[alice]", "op: delete applied");
    checkText(opFields(inverseOf(remove)), "InsertLine(L2, L1, \"\", \"B.\", , alice)", "op: inverse of the delete");
    deleted.applyInverse(remove);
    checkText(fullText(deleted), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "op: delete undone, same LineID back");
    check(deleted.find(3) == lineC, "op: other lines keep their nodes");

    DocText first;
    fillAbc(first);
    Op removeFirst = deleteOpAt(first, 1, "bob");
    checkText(opFields(removeFirst), "DeleteLine(L1, L0, \"A.\", \"\", alice, bob)", "op: delete 1 has prev 0");
    first.applyOp(removeFirst);
    first.applyInverse(removeFirst);
    checkText(fullText(first), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "op: delete 1 undone back on top");

    checkText(describeOp(add), "InsertLine(L4)", "op: describe insert");
    checkText(describeOp(edit), "EditLine(L2)", "op: describe edit");
    checkText(describeOp(remove), "DeleteLine(L2)", "op: describe delete");

    //Discard: inverses applied newest first bring back the exact text
    DocText staged;
    fillAbc(staged);
    Op ops[6];
    ops[0] = insertOpAt(staged, 4, 4, "D.", "bob");
    staged.applyOp(ops[0]);
    ops[1] = editOpAt(staged, 1, "A2.", "carol");
    staged.applyOp(ops[1]);
    ops[2] = deleteOpAt(staged, 2, "bob");
    staged.applyOp(ops[2]);
    ops[3] = insertOpAt(staged, 1, 5, "Z.", "dave");
    staged.applyOp(ops[3]);
    ops[4] = deleteOpAt(staged, 4, "bob");
    staged.applyOp(ops[4]);
    ops[5] = editOpAt(staged, 1, "Z2.", "bob");
    staged.applyOp(ops[5]);
    checkText(fullText(staged), "L5:Z2.[bob] L1:A2.[carol] L3:C.[alice]", "op: six staged ops applied");
    for (int i = 5; i >= 0; i--)
        staged.applyInverse(ops[i]);
    checkText(fullText(staged), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "op: inverses newest first restore the text");
    checkText(treeProblem(staged.lineTree()), "", "op: tree valid after the round trip");
}

static void testDocTextCopy() {
    //PRD 5.3.2: a fork keeps the LineIDs
    DocText notes;
    fillAbc(notes);
    DocText zed;
    zed.copyFrom(notes);
    zed.insertLine(5, 0, "Z.", "bob");
    checkText(fullText(zed), "L5:Z.[bob] L1:A.[alice] L2:B.[alice] L3:C.[alice]", "copy: zed after insert 1");
    checkEqual(zed.lineNumberOf(2), 3, "copy: L2 is line 3 in zed");
    checkEqual(notes.lineNumberOf(2), 2, "copy: L2 is still line 2 in notes");
    checkText(fullText(notes), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "copy: notes unchanged");

    DocText original;
    Lcg random(7);
    DynamicArray<unsigned long long> ids;
    for (unsigned long long id = 1; id <= 60; id++)
    {
        int position = (int)random.below(ids.size() + 1);
        unsigned long long anchor = position == 0 ? 0 : ids.get(position - 1);
        original.insertLine(id, anchor, "text " + std::to_string(id), id % 2 == 0 ? "bob" : "alice");
        ids.insertAt(position, id);
    }
    DocText copy;
    copy.insertLine(99, 0, "old", "x");
    copy.copyFrom(original);
    checkText(shapeOf(copy.lineTree().rootNode()), shapeOf(original.lineTree().rootNode()), "copy: same shape");
    checkText(fullText(copy), fullText(original), "copy: same IDs, text and authors in order");
    checkText(treeProblem(copy.lineTree()), "", "copy: parents, sizes and heights valid");
    checkEqual(copy.lineMap().size(), 60, "copy: map rebuilt with 60 lines");
    check(copy.find(99) == nullptr, "copy: old contents gone");
    bool ownNodes = true;
    for (int i = 0; i < ids.size(); i++)
    {
        LineNode* mine = copy.find(ids.get(i));
        if (mine == nullptr || mine == original.find(ids.get(i)) || copy.lineNumberOf(ids.get(i)) != i + 1)
            ownNodes = false;
    }
    check(ownNodes, "copy: map points at the copy's own nodes");
    copy.eraseLine(ids.get(0));
    copy.editLine(ids.get(1), "changed", "zoe");
    checkEqual(original.lineCount(), 60, "copy: erasing in the copy leaves the original");
    checkText(original.find(ids.get(1))->text, "text " + std::to_string(ids.get(1)), "copy: edits stay in the copy");

    //Swap moves the tree and the map together
    DocText other;
    other.insertLine(9, 0, "X.", "zoe");
    other.swapWith(notes);
    checkText(fullText(other), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "swap: other has the three lines");
    checkText(fullText(notes), "L9:X.[zoe]", "swap: notes has the one line");
    check(notes.find(1) == nullptr && notes.find(9) != nullptr, "swap: notes map swapped too");
    checkEqual(other.lineNumberOf(3), 3, "swap: other finds L3 as line 3");
    other.clear();
    check(other.lineCount() == 0 && other.find(1) == nullptr, "swap: clear empties tree and map");

    HashMap<unsigned long long, int> small;
    HashMap<unsigned long long, int> large;
    small.put(1, 10);
    for (unsigned long long key = 1; key <= 20; key++)
        large.put(key, (int)key);
    small.swapWith(large);
    check(small.size() == 20 && large.size() == 1 && small.bucketCount() == 32 && large.bucketCount() == 8,
          "map swap: sizes and buckets exchanged");
    check(*small.find(20) == 20 && *large.find(1) == 10 && large.find(20) == nullptr, "map swap: entries follow");
}

static void testBloomFilter() {
    BloomFilter empty(16, 2);
    check(!empty.mightContain("maple") && empty.setBitCount() == 0, "bloom: an empty filter rejects everything");

    //Positions worked out with the PRD 3.3 formula, not with the class
    unsigned long long h1 = fnv1a("maple");
    unsigned long long h2 = djb2("maple") | 1;
    int first = (int)(h1 % 16);
    int second = (int)((h1 + h2) % 16);
    int mapleBits = first == second ? 1 : 2;
    BloomFilter parent(16, 2);
    parent.add("maple");
    check(parent.bitAt(first) && parent.bitAt(second), "bloom: maple sets its two positions");
    checkEqual(parent.setBitCount(), mapleBits, "bloom: no other bit is set");
    check(parent.mightContain("maple"), "bloom: an added item is always found");

    BloomFilter other(16, 2);
    other.add("honey");
    BloomFilter merged(parent);
    merged.orWith(other);
    check(merged.mightContain("maple") && merged.mightContain("honey"), "bloom: OR keeps both parents' items");
    bool exactUnion = true;
    for (int i = 0; i < 16; i++)
    {
        if (merged.bitAt(i) != (parent.bitAt(i) || other.bitAt(i)))
            exactUnion = false;
    }
    check(exactUnion, "bloom: OR sets exactly the bits of either filter");

    //Copies are deep: changing one leaves the other alone
    BloomFilter copy(parent);
    copy.add("syrup");
    copy.add("pancakes");
    checkEqual(parent.setBitCount(), mapleBits, "bloom: adding to a copy does not change the original");
    BloomFilter assigned(8, 1);
    assigned = copy;
    check(assigned.bitCount() == 16 && assigned.hashCount() == 2 && assigned.mightContain("syrup"),
          "bloom: assignment copies size, hashes and bits");
    BloomFilter& same = assigned;
    assigned = same;
    check(assigned.mightContain("syrup"), "bloom: self assignment keeps the bits");

    //A size that is not a multiple of 8 still has its last bit
    BloomFilter odd(17, 1);
    check(!odd.bitAt(16), "bloom: bit 16 of a 17-bit filter starts clear");
    checkEqual(commitBloomBits, 32768, "bloom: commit filters are 4 KB");
    checkEqual(commitBloomHashes, 3, "bloom: commit filters use k = 3");

    //Many items: still no false negatives
    BloomFilter large(commitBloomBits, commitBloomHashes);
    for (int i = 0; i < 500; i++)
        large.add("w" + std::to_string(i));
    bool allFound = true;
    for (int i = 0; i < 500; i++)
    {
        if (!large.mightContain("w" + std::to_string(i)))
            allFound = false;
    }
    check(allFound, "bloom: 500 added words are all found");
}

static void testCommitDag() {
    CommitDag dag;
    Commit* root = dag.createRoot(1);
    check(root->id == 1 && root->depth == 0 && root->tick == 1 && root->parent1 == nullptr &&
          root->parent2 == nullptr && root->ops.size() == 0 && root->refCount == 0, "dag: root commit c1, depth 0");
    dag.addRef(root);

    RingQueue<Op> ops;
    ops.push(makeInsert(1, 0, "Pancakes need eggs.", "alice"));
    ops.push(makeEdit(1, "Pancakes need eggs.", "Serve with honey.", "alice", "bob"));
    ops.push(makeDelete(1, 0, "Zebra crossing.", "bob", "carol"));
    Commit* second = dag.createCommit(root, ops, 4);
    check(second->id == 2 && second->depth == 1 && second->tick == 4 && second->parent1 == root &&
          second->parent2 == nullptr, "dag: c2 has parent c1, depth 1, tick 4");
    checkEqual(root->refCount, 2, "dag: c1 counts its head and its child");
    checkEqual(second->refCount, 0, "dag: a new commit starts at 0");
    checkEqual(second->ops.size(), 3, "dag: c2 keeps all three ops");
    checkText(opFields(second->ops.get(1)), opFields(ops.get(1)), "dag: ops are copied in order");
    ops.clear();
    ops.push(makeInsert(9, 0, "Later.", "dave"));
    check(second->ops.size() == 3 && second->ops.get(0).lineId == 1, "dag: the commit's ops are its own copy");
    check(second->filter.mightContain("pancakes") && second->filter.mightContain("eggs") &&
          second->filter.mightContain("serve") && second->filter.mightContain("honey"),
          "dag: inserted and edited text goes into the filter");
    check(!second->filter.mightContain("zebra") && !second->filter.mightContain("crossing"),
          "dag: deleted text is not added");
    check(!root->filter.mightContain("pancakes"), "dag: the parent's filter is unchanged");

    //Head moves to c2 the way setHead does it: add the new one, then release the old one
    dag.addRef(second);
    dag.release(root);
    checkEqual(root->refCount, 1, "dag: c1 is kept alive by its child");

    Commit* third = dag.createCommit(second, ops, 7);
    check(third->filter.mightContain("pancakes") && third->filter.mightContain("later"),
          "dag: c3 starts from c2's filter and adds its own tokens");
    checkEqual(third->depth, 2, "dag: c3 depth 2");
    Commit* sibling = dag.createCommit(second, ops, 8);
    dag.addRef(third);
    dag.addRef(sibling);
    dag.release(second);
    checkEqual(second->refCount, 2, "dag: c2 counts two children");
    checkEqual(dag.commitCount(), 4, "dag: four commits live");
    check(dag.find(3) == third && dag.find(9) == nullptr, "dag: find by id");

    dag.release(sibling);
    checkEqual(dag.commitCount(), 3, "dag: releasing one branch frees only its commit");
    checkEqual(second->refCount, 1, "dag: c2 lost one child");
    dag.release(third);
    checkEqual(dag.commitCount(), 0, "dag: the last head released frees the whole chain");
    checkEqual((long long)dag.nextCommitId, 5, "dag: ids are never reused");
    dag.release(nullptr);

    //A long chain is freed without recursion
    CommitDag chain;
    Commit* head = chain.createRoot(0);
    chain.addRef(head);
    RingQueue<Op> none;
    for (int i = 0; i < 2000; i++)
    {
        Commit* next = chain.createCommit(head, none, i);
        chain.addRef(next);
        chain.release(head);
        head = next;
    }
    checkEqual(chain.commitCount(), 2001, "dag: a 2001-commit chain");
    chain.release(head);
    checkEqual(chain.commitCount(), 0, "dag: the whole chain is freed by one release");

    //Commits still referenced when the dag dies are freed by its destructor
    CommitDag leftover;
    leftover.addRef(leftover.createRoot(0));
}

//A fresh engine with A. B. C. by alice saved as c2, so the next LineID is L4
static Document* abcDocument(Console& console, Engine& engine) {
    console.executeLine("new notes.txt");
    console.executeLine("open notes.txt");
    console.executeLine("as alice add \"A.\"");
    console.executeLine("as alice add \"B.\"");
    console.executeLine("as alice add \"C.\"");
    console.executeLine("save");
    return engine.current;
}

static std::string stagedOp(const std::string& command) {
    std::ostream nullOut(nullptr);
    Engine engine(defaultBplusOrder, nullOut);
    Console console(engine, nullOut, nullOut, false);
    Document* doc = abcDocument(console, engine);
    console.executeLine(command);
    if (doc->staged.size() != 1)
        return "staged " + std::to_string(doc->staged.size());
    return opFields(doc->staged.get(0));
}

static void testEditCommands() {
    //PRD 5.3.3 table, each row from a fresh engine
    checkText(stagedOp("as bob add \"D.\""), "InsertLine(L4, L3, \"\", \"D.\", , bob)", "edit: add after L3");
    checkText(stagedOp("as bob insert 1 \"Z.\""), "InsertLine(L4, L0, \"\", \"Z.\", , bob)",
              "edit: insert 1 at the top");
    checkText(stagedOp("as bob insert 3 \"Y.\""), "InsertLine(L4, L2, \"\", \"Y.\", , bob)",
              "edit: insert 3 after L2");
    checkText(stagedOp("as bob insert 4 \"E.\""), "InsertLine(L4, L3, \"\", \"E.\", , bob)",
              "edit: insert lines + 1 is add");
    checkText(stagedOp("as bob edit 2 \"B2.\""), "EditLine(L2, L0, \"B.\", \"B2.\", alice, bob)", "edit: edit 2");
    checkText(stagedOp("as bob delete 2"), "DeleteLine(L2, L1, \"B.\", \"\", alice, bob)", "edit: delete 2");
    checkText(stagedOp("as bob delete 1"), "DeleteLine(L1, L0, \"A.\", \"\", alice, bob)",
              "edit: delete 1 has no line above");
    checkText(stagedOp("as bob insert 5 \"F.\""), "staged 0", "edit: insert past lines + 1 stages nothing");
    checkText(stagedOp("as bob-1 add \"F.\""), "staged 0", "edit: a bad author stages nothing");

    std::ostream nullOut(nullptr);
    Engine engine(defaultBplusOrder, nullOut);
    Console console(engine, nullOut, nullOut, false);
    checkEqual(engine.dag.commitCount(), 0, "save: no commits before the first document");
    Document* doc = abcDocument(console, engine);
    checkEqual(engine.dag.commitCount(), 2, "save: root c1 and c2");
    Commit* head = doc->head;
    check(head->id == 2 && head->depth == 1 && head->tick == 6 && head->parent1->id == 1 && head->ops.size() == 3,
          "save: c2 has parent c1, depth 1, the save tick and three ops");
    check(doc->lastModified == 6 && doc->staged.size() == 0, "save: last modified is the save tick, staging empty");
    checkEqual(head->refCount, 1, "save: c2 is referenced by its head");
    checkEqual(head->parent1->refCount, 1, "save: c1 is referenced by c2 only");
    check(head->filter.mightContain("a") && head->filter.mightContain("c"), "save: the commit filter has the tokens");

    //Failed commands use no LineID or CommitID (D56)
    console.executeLine("as bob insert 9 \"x\"");
    console.executeLine("as bob edit 1 x");
    console.executeLine("save");
    console.executeLine("as bob add \"D.\"");
    checkEqual((long long)doc->staged.get(0).lineId, 4, "ids: failed edits used no LineID");
    console.executeLine("save");
    checkEqual((long long)doc->head->id, 3, "ids: nothing to save used no CommitID");
    checkEqual(engine.dag.commitCount(), 3, "save: c1 c2 c3 live");

    //Discard brings the saved text back and leaves the head alone
    console.executeLine("as bob edit 1 \"A2.\"");
    console.executeLine("as bob delete 2");
    console.executeLine("as bob insert 1 \"Top.\"");
    console.executeLine("discard");
    checkText(fullText(doc->text), "L1:A.[alice] L2:B.[alice] L3:C.[alice] L4:D.[bob]", "discard: text equals c3");
    check(doc->head->id == 3 && doc->staged.size() == 0, "discard: head and staging after discard");

    //Emptying the bin releases the heads of deleted documents and the whole chain goes
    console.executeLine("new other.txt");
    checkEqual(engine.dag.commitCount(), 4, "emptybin: other.txt adds its root c4");
    console.executeLine("rm notes.txt");
    check(engine.documentCount == 2 && engine.dag.commitCount() == 4, "emptybin: rm alone frees nothing");
    console.executeLine("emptybin");
    check(engine.documentCount == 1 && engine.dag.commitCount() == 1, "emptybin: c1 c2 c3 freed, c4 stays");

    //After a big save, a one-op commit does not inherit the staging queue's room
    console.executeLine("open other.txt");
    for (int i = 0; i < 100; i++)
        console.executeLine("as a add \"x\"");
    console.executeLine("save");
    Document* other = engine.current;
    checkEqual(other->head->ops.size(), 100, "commit ops: 100 staged ops saved");
    checkEqual(other->staged.capacity(), 4, "commit ops: staging is back to 4 slots after save");
    console.executeLine("as a edit 1 \"y\"");
    console.executeLine("save");
    check(other->head->ops.size() == 1 && other->head->ops.capacity() == 4, "commit ops: a one-op commit has 4 slots");
}

static std::string commitIds(const DynamicArray<Commit*>& commits) {
    //Sorted so the test does not depend on the visit order
    DynamicArray<long long> ids;
    for (int i = 0; i < commits.size(); i++)
        ids.push((long long)commits.get(i)->id);
    for (int i = 1; i < ids.size(); i++)
    {
        for (int j = i; j > 0 && ids.get(j - 1) > ids.get(j); j--)
        {
            long long held = ids.get(j);
            ids.set(j, ids.get(j - 1));
            ids.set(j - 1, held);
        }
    }
    std::string result;
    for (int i = 0; i < ids.size(); i++)
        result += (i > 0 ? " c" : "c") + std::to_string(ids.get(i));
    return result;
}

//Common ancestor of two heads as "cN | ahead A | ahead B", or "none | ..."
static std::string ancestorOf(CommitDag& dag, Commit* a, Commit* b) {
    DynamicArray<Commit*> aheadA;
    DynamicArray<Commit*> aheadB;
    Commit* ancestor = dag.lowestCommonAncestor(a, b, aheadA, aheadB);
    std::string name = ancestor == nullptr ? "none" : "c" + std::to_string(ancestor->id);
    return name + " | " + commitIds(aheadA) + " | " + commitIds(aheadB);
}

//A merge-shaped commit made by hand (merges arrive in step 4a)
static Commit* mergeLike(CommitDag& dag, Commit* first, Commit* second) {
    RingQueue<Op> none;
    Commit* commit = dag.createCommit(first, none, 0);
    commit->parent2 = second;
    dag.addRef(second);
    if (second->depth + 1 > commit->depth)
        commit->depth = second->depth + 1;
    return commit;
}

static void testCommonAncestor() {
    CommitDag dag;
    RingQueue<Op> none;
    Commit* root = dag.createRoot(0);
    Commit* a = dag.createCommit(root, none, 0);
    Commit* b = dag.createCommit(root, none, 0);
    dag.addRef(a);
    dag.addRef(b);
    checkText(ancestorOf(dag, a, b), "c1 | c2 | c3", "lca: two children of the root meet at c1");
    checkText(ancestorOf(dag, a, a), "c2 |  | ", "lca: a head with itself");
    checkText(ancestorOf(dag, root, a), "c1 |  | c2", "lca: an ancestor is its own lca");
    checkText(ancestorOf(dag, a, root), "c1 | c2 | ", "lca: either order");

    Commit* other = dag.createRoot(0);
    dag.addRef(other);
    checkText(ancestorOf(dag, a, other), "none | c1 c2 | c4", "lca: unrelated roots have none");
    //Earlier stamps must not count in a later traversal
    checkText(ancestorOf(dag, b, other), "none | c1 c3 | c4", "lca: old stamps are ignored");

    //Criss-cross: c5 and c6 both reach c2 and c3 at depth 1, the lower id wins
    Commit* x = mergeLike(dag, a, b);
    Commit* y = mergeLike(dag, b, a);
    dag.addRef(x);
    dag.addRef(y);
    check(x->depth == 2 && y->depth == 2, "lca: merge-shaped commits have depth 2");
    checkText(ancestorOf(dag, x, y), "c2 | c5 | c6", "lca: equal depth, lowest id");
    checkText(ancestorOf(dag, y, x), "c2 | c6 | c5", "lca: equal depth, lowest id either way");

    //A deeper common commit beats a lower id
    Commit* deep = dag.createCommit(b, none, 0);
    Commit* p = mergeLike(dag, deep, a);
    Commit* q = mergeLike(dag, deep, a);
    dag.addRef(p);
    dag.addRef(q);
    checkText(ancestorOf(dag, p, q), "c7 | c8 | c9", "lca: the deepest common commit wins");
    checkText(ancestorOf(dag, p, x), "c2 | c7 c8 | c5", "lca: second parents are followed");

    check(dag.isAncestor(root, a) && dag.isAncestor(a, a), "isAncestor: root and itself");
    check(!dag.isAncestor(a, b) && !dag.isAncestor(x, root), "isAncestor: siblings and descendants are not");
    check(dag.isAncestor(b, x) && dag.isAncestor(a, p), "isAncestor: through the second parent");
    check(!dag.isAncestor(other, p), "isAncestor: another root is not");

    //Releasing every head frees everything, second parents included
    dag.release(p);
    dag.release(q);
    dag.release(x);
    dag.release(y);
    dag.release(a);
    dag.release(b);
    checkEqual(dag.commitCount(), 1, "lca dag: only the unrelated root is left");
    dag.release(other);
    checkEqual(dag.commitCount(), 0, "lca dag: all freed");

    //Long histories need no recursion
    CommitDag chain;
    Commit* top = chain.createRoot(0);
    chain.addRef(top);
    Commit* forkPoint = nullptr;
    for (int i = 0; i < 3000; i++)
    {
        Commit* next = chain.createCommit(top, none, i);
        chain.addRef(next);
        chain.release(top);
        top = next;
        if (i == 9)
            forkPoint = top;
    }
    Commit* branch = chain.createCommit(forkPoint, none, 0);
    chain.addRef(branch);
    DynamicArray<Commit*> aheadTop;
    DynamicArray<Commit*> aheadBranch;
    Commit* ancestor = chain.lowestCommonAncestor(top, branch, aheadTop, aheadBranch);
    check(ancestor == forkPoint && aheadTop.size() == 2990 && aheadBranch.size() == 1,
          "lca: a 3001-commit chain, fork after 10 commits");
    check(chain.isAncestor(chain.find(1), top), "isAncestor: the root of a long chain");
    chain.release(top);
    chain.release(branch);
    checkEqual(chain.commitCount(), 0, "lca: the long chain is freed");
}

static void testHistory() {
    std::ostream nullOut(nullptr);
    Engine engine(defaultBplusOrder, nullOut);
    Console console(engine, nullOut, nullOut, false);
    Document* notes = abcDocument(console, engine);

    //The replay gives the text at any commit of the chain
    DocText replayed;
    engine.replaySavedText(notes->head, replayed);
    checkText(fullText(replayed), fullText(notes->text), "replay: c2 equals the saved text");
    console.executeLine("as bob edit 2 \"B2.\"");
    console.executeLine("as bob delete 1");
    console.executeLine("as bob insert 1 \"Top.\"");
    console.executeLine("save");
    engine.replaySavedText(notes->head, replayed);
    checkText(fullText(replayed), "L4:Top.[bob] L2:B2.[bob] L3:C.[alice]", "replay: edit, delete and insert at c3");
    check(treeProblem(replayed.lineTree()).empty() && replayed.find(1) == nullptr,
          "replay: a valid tree without the deleted line");
    engine.replaySavedText(engine.dag.find(1), replayed);
    checkEqual(replayed.lineCount(), 0, "replay: the root is empty, the old text is cleared");
    engine.replaySavedText(engine.dag.find(2), replayed);
    checkText(fullText(replayed), "L1:A.[alice] L2:B.[alice] L3:C.[alice]", "replay: back to c2");

    //Fork: same head, same LineIDs, its own nodes, no new commit
    int commitsBefore = engine.dag.commitCount();
    console.executeLine("fork notes.txt zed.txt");
    Document* zed = *engine.documents.find(2);
    check(zed->head == notes->head && notes->head->refCount == 2, "fork: shares the head, which has two refs");
    checkEqual(engine.dag.commitCount(), commitsBefore, "fork: makes no commit");
    checkEqual((long long)engine.dag.nextCommitId, 4, "fork: takes no CommitID");
    checkText(fullText(zed->text), fullText(notes->text), "fork: same lines and LineIDs");
    check(zed->text.find(4) != notes->text.find(4), "fork: the text is a deep copy");
    check(treeProblem(zed->text.lineTree()).empty(), "fork: the copied tree is valid");
    check(zed->lastModified == engine.now() && !zed->starred && zed->staged.size() == 0 && !zed->inBin,
          "fork: modified at the fork tick, not starred, nothing staged");
    check(engine.current == notes && zed->node->parent == notes->node->parent, "fork: same folder, still on notes");
    console.executeLine("open zed.txt");
    console.executeLine("as bob edit 1 \"Z.\"");
    checkText(notes->text.first()->text, "Top.", "fork: editing the fork leaves the source alone");
    console.executeLine("discard");

    //A failed fork takes no FileID
    console.executeLine("fork zed.txt notes.txt");
    console.executeLine("fork zed.txt bad/x");
    console.executeLine("new last.txt");
    check(engine.documents.find(3) != nullptr && (*engine.documents.find(3))->name() == "last.txt",
          "fork: failed forks take no FileID");

    //PRD 5.5 reference counts from a fresh engine
    Engine world(defaultBplusOrder, nullOut);
    Console prompt(world, nullOut, nullOut, false);
    prompt.executeLine("new recipes.txt");
    prompt.executeLine("open recipes.txt");
    prompt.executeLine("as alice add \"Pancakes need eggs and flour.\"");
    prompt.executeLine("as bob add \"Serve with honey.\"");
    prompt.executeLine("as alice add \"Cook five minutes per side.\"");
    prompt.executeLine("save");
    prompt.executeLine("fork recipes.txt vegan.txt");
    prompt.executeLine("open vegan.txt");
    prompt.executeLine("as carol edit 2 \"Serve with maple syrup.\"");
    prompt.executeLine("as carol insert 4 \"Top with berries.\"");
    prompt.executeLine("save");
    prompt.executeLine("open recipes.txt");
    prompt.executeLine("as alice add \"Best served warm.\"");
    prompt.executeLine("save");
    Commit* c1 = world.dag.find(1);
    Commit* c2 = world.dag.find(2);
    Commit* c3 = world.dag.find(3);
    Commit* c4 = world.dag.find(4);
    check(c1->refCount == 1 && c2->refCount == 2 && c3->refCount == 1 && c4->refCount == 1,
          "refcount: c1 = 1, c2 = 2, c3 = 1, c4 = 1");
    check(c3->depth == 2 && c4->depth == 2 && c3->parent1 == c2 && c4->parent1 == c2, "refcount: the PRD 5.5 DAG");
    check(c3->filter.mightContain("maple") && c3->filter.mightContain("berries") &&
          !c4->filter.mightContain("maple"), "refcount: each branch has its own filter");
    prompt.executeLine("rm recipes.txt");
    checkEqual(world.dag.commitCount(), 4, "refcount: rm alone frees nothing");
    prompt.executeLine("emptybin");
    check(world.dag.commitCount() == 3 && world.dag.find(4) == nullptr && c2->refCount == 1,
          "refcount: c4 freed, c2 down to 1");
    prompt.executeLine("rm vegan.txt");
    prompt.executeLine("emptybin");
    checkEqual(world.dag.commitCount(), 0, "refcount: c3, c2 and c1 freed");
    check(world.documentCount == 0 && world.current == nullptr, "refcount: no documents left");

    //Binning the middle of fork-of-fork keeps the others' history
    Engine chainWorld(defaultBplusOrder, nullOut);
    Console chainPrompt(chainWorld, nullOut, nullOut, false);
    abcDocument(chainPrompt, chainWorld);
    chainPrompt.executeLine("fork notes.txt mid.txt");
    chainPrompt.executeLine("fork mid.txt end.txt");
    chainPrompt.executeLine("rm mid.txt");
    chainPrompt.executeLine("emptybin");
    Document* end = *chainWorld.documents.find(3);
    check(chainWorld.dag.commitCount() == 2 && end->head->id == 2 && end->head->refCount == 2,
          "refcount: the forks still share c2");
}

static void testMerge() {
    //A merge commit has both parents, depth from the deeper one, and both filters ORed plus the applied ops
    CommitDag dag;
    RingQueue<Op> none;
    RingQueue<Op> ops;
    ops.push(makeInsert(9, 0, "Maple syrup.", "carol"));
    Commit* root = dag.createRoot(0);
    dag.addRef(root);
    RingQueue<Op> left;
    left.push(makeInsert(1, 0, "Honey.", "alice"));
    RingQueue<Op> right;
    right.push(makeInsert(2, 0, "Berries.", "bob"));
    Commit* a = dag.createCommit(root, left, 0);
    Commit* b = dag.createCommit(root, right, 0);
    Commit* deep = dag.createCommit(b, none, 0);
    dag.addRef(a);
    dag.addRef(deep);
    Commit* merged = dag.createMerge(a, deep, ops, 7);
    dag.addRef(merged);
    check(merged->parent1 == a && merged->parent2 == deep && merged->tick == 7, "createMerge: parents and tick");
    checkEqual(merged->depth, 3, "createMerge: depth 1 + the deeper second parent");
    Commit* shallow = dag.createMerge(deep, a, none, 0);
    dag.addRef(shallow);
    checkEqual(shallow->depth, 3, "createMerge: depth 1 + the deeper first parent");
    check(merged->filter.mightContain("honey") && merged->filter.mightContain("berries") &&
          merged->filter.mightContain("maple"), "createMerge: both filters and the applied ops");
    check(merged->ops.size() == 1 && a->refCount == 3 && deep->refCount == 3, "createMerge: each parent +1");
    dag.release(merged);
    dag.release(shallow);
    check(dag.commitCount() == 4 && a->refCount == 1 && deep->refCount == 1, "createMerge: release drops both");
    dag.release(a);
    dag.release(deep);
    dag.release(root);
    checkEqual(dag.commitCount(), 0, "createMerge: everything freed");

    //The ops a merge records take the old text, author and line above from the working copy
    std::ostream nullOut(nullptr);
    Engine engine(defaultBplusOrder, nullOut);
    Console console(engine, nullOut, nullOut, false);
    Document* notes = abcDocument(console, engine);
    console.executeLine("fork notes.txt vegan.txt");
    console.executeLine("open vegan.txt");
    console.executeLine("as carol edit 2 \"B2.\"");
    console.executeLine("as carol delete 1");
    console.executeLine("save");
    console.executeLine("open notes.txt");
    console.executeLine("as bob insert 1 \"Top.\"");
    console.executeLine("as alice add \"D.\"");
    console.executeLine("save");
    console.executeLine("merge vegan.txt into notes.txt");
    Commit* head = notes->head;
    check(head->id == 5 && head->parent1->id == 4 && head->parent2->id == 3, "merge: c5 merges c3 into c4");
    check(head->ops.size() == 2 && head->parent1->refCount == 1 && head->parent2->refCount == 2,
          "merge: two ops, c3 kept by vegan.txt and c5");
    checkText(opFields(head->ops.get(0)), "EditLine(L2, L0, \"B.\", \"B2.\", alice, carol)",
              "merge: the edit records the old text and author");
    //In vegan.txt L1 was the first line; in the working copy Top. is above it
    checkText(opFields(head->ops.get(1)), "DeleteLine(L1, L4, \"A.\", \"\", alice, carol)",
              "merge: the delete records the line above in the working copy");
    checkText(fullText(notes->text), "L4:Top.[bob] L2:B2.[carol] L3:C.[alice] L5:D.[alice]",
              "merge: the target's text");
    DocText replayed;
    engine.replaySavedText(head, replayed);
    checkText(fullText(replayed), fullText(notes->text), "merge: the merge commit replays to the same text");
    check(notes->lastModified == engine.now() && head->tick == engine.now(), "merge: tick of the merge command");

    //An append into a text the target emptied records anchor 0 (D32)
    Engine emptyWorld(defaultBplusOrder, nullOut);
    Console emptyPrompt(emptyWorld, nullOut, nullOut, false);
    Document* emptied = abcDocument(emptyPrompt, emptyWorld);
    emptyPrompt.executeLine("fork notes.txt other.txt");
    emptyPrompt.executeLine("open other.txt");
    emptyPrompt.executeLine("as bob insert 2 \"X.\"");
    emptyPrompt.executeLine("save");
    emptyPrompt.executeLine("open notes.txt");
    emptyPrompt.executeLine("as alice delete 1");
    emptyPrompt.executeLine("as alice delete 1");
    emptyPrompt.executeLine("as alice delete 1");
    emptyPrompt.executeLine("save");
    emptyPrompt.executeLine("merge other.txt into notes.txt");
    check(emptied->head->ops.size() == 1 && emptied->text.lineCount() == 1, "merge: one line appended");
    checkText(opFields(emptied->head->ops.get(0)), "InsertLine(L4, L0, \"\", \"X.\", , bob)",
              "merge: appended into an empty text, anchor 0");

    //A conflict stops for now and changes nothing
    Engine conflictWorld(defaultBplusOrder, nullOut);
    Console conflictPrompt(conflictWorld, nullOut, nullOut, false);
    Document* target = abcDocument(conflictPrompt, conflictWorld);
    conflictPrompt.executeLine("fork notes.txt other.txt");
    conflictPrompt.executeLine("open other.txt");
    conflictPrompt.executeLine("as bob add \"New.\"");
    conflictPrompt.executeLine("as bob edit 1 \"A2.\"");
    conflictPrompt.executeLine("save");
    conflictPrompt.executeLine("open notes.txt");
    conflictPrompt.executeLine("as alice edit 1 \"A3.\"");
    conflictPrompt.executeLine("save");
    std::string before = fullText(target->text);
    Commit* oldHead = target->head;
    long long oldModified = target->lastModified;
    conflictPrompt.executeLine("merge other.txt into notes.txt");
    check(target->head == oldHead && fullText(target->text) == before && target->lastModified == oldModified &&
          conflictWorld.dag.commitCount() == 4, "merge: a conflict leaves the target as it was");

    //Delete vs edit and edit vs delete stop the same way
    Engine sidesWorld(defaultBplusOrder, nullOut);
    Console sidesPrompt(sidesWorld, nullOut, nullOut, false);
    Document* sides = abcDocument(sidesPrompt, sidesWorld);
    sidesPrompt.executeLine("fork notes.txt other.txt");
    sidesPrompt.executeLine("open other.txt");
    sidesPrompt.executeLine("as bob delete 1");
    sidesPrompt.executeLine("as bob edit 2 \"C2.\"");
    sidesPrompt.executeLine("save");
    sidesPrompt.executeLine("open notes.txt");
    sidesPrompt.executeLine("as alice edit 1 \"A2.\"");
    sidesPrompt.executeLine("as alice delete 3");
    sidesPrompt.executeLine("save");
    before = fullText(sides->text);
    oldHead = sides->head;
    sidesPrompt.executeLine("merge other.txt into notes.txt");
    check(sides->head == oldHead && fullText(sides->text) == before, "merge: delete vs edit changes nothing");
    Document* other = *sidesWorld.documents.find(2);
    before = fullText(other->text);
    oldHead = other->head;
    sidesPrompt.executeLine("merge notes.txt into other.txt");
    check(other->head == oldHead && fullText(other->text) == before, "merge: edit vs delete changes nothing");
    checkEqual(sidesWorld.dag.commitCount(), 4, "merge: no commit made by a stopped merge");

    //Merge commits are freed through both parents once their documents are gone
    console.executeLine("rm notes.txt");
    console.executeLine("rm vegan.txt");
    console.executeLine("emptybin");
    checkEqual(engine.dag.commitCount(), 0, "merge: emptybin frees the merge commit and both branches");
}

//Hands out fixed answers, then reports the end of input
class ScriptedAnswers : public AnswerSource {
public:
    ScriptedAnswers(const char* const* list, int count) : answers(list), total(count), reads(0) {}

    bool readAnswer(std::string& answer) override {
        if (reads >= total)
            return false;
        answer = answers[reads++];
        return true;
    }

    int readCount() const {
        return reads;
    }

private:
    const char* const* answers;
    int total;
    int reads;
};

//Saves A. B. C. (L1 L2 L3) in notes.txt, then forks it as other.txt
static Document* forkedAbc(Console& console, Engine& engine) {
    Document* notes = abcDocument(console, engine);
    console.executeLine("fork notes.txt other.txt");
    return notes;
}

static void testMergeConflicts() {
    std::ostream nullOut(nullptr);

    //Example B shape: take records the edit with the working copy's old text, keep counts the line
    Engine bWorld(defaultBplusOrder, nullOut);
    Console bPrompt(bWorld, nullOut, nullOut, false);
    Document* bTarget = forkedAbc(bPrompt, bWorld);
    Document* bIncoming = *bWorld.documents.find(2);
    bPrompt.executeLine("open other.txt");
    bPrompt.executeLine("as carol edit 1 \"A2.\"");
    bPrompt.executeLine("as carol delete 3");
    bPrompt.executeLine("save");
    bPrompt.executeLine("open notes.txt");
    bPrompt.executeLine("as alice edit 1 \"A3.\"");
    bPrompt.executeLine("as alice edit 3 \"C3.\"");
    bPrompt.executeLine("save");
    const char* takeKeep[] = {"take", "keep"};
    ScriptedAnswers bAnswers(takeKeep, 2);
    Merger bMerge(bWorld, bAnswers);
    bMerge.run(bIncoming, bTarget);
    checkEqual(bAnswers.readCount(), 2, "conflicts: one answer per conflict");
    check(bTarget->head->id == 5 && bTarget->head->ops.size() == 1, "conflicts: c5 holds only the taken edit");
    checkText(opFields(bTarget->head->ops.get(0)), "EditLine(L1, L0, \"A3.\", \"A2.\", alice, carol)",
              "conflicts: take records the old text from the working copy");
    checkText(fullText(bTarget->text), "L1:A2.[carol] L2:B.[alice] L3:C3.[alice]", "conflicts: take and keep");

    //Other answers ask again; abort leaves everything as it was
    Engine aWorld(defaultBplusOrder, nullOut);
    Console aPrompt(aWorld, nullOut, nullOut, false);
    Document* aTarget = forkedAbc(aPrompt, aWorld);
    Document* aIncoming = *aWorld.documents.find(2);
    aPrompt.executeLine("open other.txt");
    aPrompt.executeLine("as carol edit 1 \"A2.\"");
    aPrompt.executeLine("as carol edit 2 \"B2.\"");
    aPrompt.executeLine("save");
    aPrompt.executeLine("open notes.txt");
    aPrompt.executeLine("as alice edit 1 \"A3.\"");
    aPrompt.executeLine("as alice edit 2 \"B3.\"");
    aPrompt.executeLine("save");
    std::string before = fullText(aTarget->text);
    Commit* oldHead = aTarget->head;
    const char* wrongThenAbort[] = {"yes", "Keep", "", "take", "abort"};
    ScriptedAnswers aAnswers(wrongThenAbort, 5);
    Merger aMerge(aWorld, aAnswers);
    aMerge.run(aIncoming, aTarget);
    checkEqual(aAnswers.readCount(), 5, "conflicts: wrong answers are asked again");
    check(aTarget->head == oldHead && fullText(aTarget->text) == before && aWorld.dag.commitCount() == 4 &&
          oldHead->refCount == 1 && aIncoming->head->refCount == 1, "conflicts: abort after a take changes nothing");
    ScriptedAnswers noAnswers(nullptr, 0);
    Merger endMerge(aWorld, noAnswers);
    endMerge.run(aIncoming, aTarget);
    check(aTarget->head == oldHead && fullText(aTarget->text) == before, "conflicts: end of input aborts");

    //Edit vs delete, take: back under the line the target deleted it under
    const char* takeOnly[] = {"take"};
    Engine cWorld(defaultBplusOrder, nullOut);
    Console cPrompt(cWorld, nullOut, nullOut, false);
    Document* cTarget = forkedAbc(cPrompt, cWorld);
    Document* cIncoming = *cWorld.documents.find(2);
    cPrompt.executeLine("open other.txt");
    cPrompt.executeLine("as carol edit 2 \"B2.\"");
    cPrompt.executeLine("save");
    cPrompt.executeLine("open notes.txt");
    cPrompt.executeLine("as alice delete 2");
    cPrompt.executeLine("save");
    ScriptedAnswers cAnswers(takeOnly, 1);
    Merger cMerge(cWorld, cAnswers);
    cMerge.run(cIncoming, cTarget);
    checkText(opFields(cTarget->head->ops.get(0)), "InsertLine(L2, L1, \"\", \"B2.\", , carol)",
              "conflicts: take on edit vs delete is an InsertLine after prevLineID");
    checkText(fullText(cTarget->text), "L1:A.[alice] L2:B2.[carol] L3:C.[alice]", "conflicts: the line is back");

    //The line above was deleted too, so the line goes to the end (D32)
    Engine endWorld(defaultBplusOrder, nullOut);
    Console endPrompt(endWorld, nullOut, nullOut, false);
    Document* endTarget = forkedAbc(endPrompt, endWorld);
    Document* endIncoming = *endWorld.documents.find(2);
    endPrompt.executeLine("open other.txt");
    endPrompt.executeLine("as carol edit 2 \"B2.\"");
    endPrompt.executeLine("save");
    endPrompt.executeLine("open notes.txt");
    endPrompt.executeLine("as alice delete 2");
    endPrompt.executeLine("as alice delete 1");
    endPrompt.executeLine("save");
    ScriptedAnswers endAnswers(takeOnly, 1);
    Merger endTake(endWorld, endAnswers);
    endTake.run(endIncoming, endTarget);
    checkText(opFields(endTarget->head->ops.get(0)), "InsertLine(L2, L3, \"\", \"B2.\", , carol)",
              "conflicts: take with the line above gone records the last line as anchor");
    checkText(fullText(endTarget->text), "L3:C.[alice] L2:B2.[carol]", "conflicts: appended at the end");

    //The first line was deleted, so prevLineID is 0 and the line goes back to the top
    Engine topWorld(defaultBplusOrder, nullOut);
    Console topPrompt(topWorld, nullOut, nullOut, false);
    Document* topTarget = forkedAbc(topPrompt, topWorld);
    Document* topIncoming = *topWorld.documents.find(2);
    topPrompt.executeLine("open other.txt");
    topPrompt.executeLine("as carol edit 1 \"A2.\"");
    topPrompt.executeLine("save");
    topPrompt.executeLine("open notes.txt");
    topPrompt.executeLine("as alice delete 1");
    topPrompt.executeLine("save");
    ScriptedAnswers topAnswers(takeOnly, 1);
    Merger topTake(topWorld, topAnswers);
    topTake.run(topIncoming, topTarget);
    checkText(opFields(topTarget->head->ops.get(0)), "InsertLine(L1, L0, \"\", \"A2.\", , carol)",
              "conflicts: take of a deleted first line inserts at the top");
    checkText(fullText(topTarget->text), "L1:A2.[carol] L2:B.[alice] L3:C.[alice]", "conflicts: back at the top");

    //Delete vs edit, take: the DeleteLine records the working copy's text and the line above (0 for the first line)
    Engine delWorld(defaultBplusOrder, nullOut);
    Console delPrompt(delWorld, nullOut, nullOut, false);
    Document* delTarget = forkedAbc(delPrompt, delWorld);
    Document* delIncoming = *delWorld.documents.find(2);
    delPrompt.executeLine("open other.txt");
    delPrompt.executeLine("as carol delete 1");
    delPrompt.executeLine("save");
    delPrompt.executeLine("open notes.txt");
    delPrompt.executeLine("as alice edit 1 \"A3.\"");
    delPrompt.executeLine("save");
    ScriptedAnswers delAnswers(takeOnly, 1);
    Merger delTake(delWorld, delAnswers);
    delTake.run(delIncoming, delTarget);
    checkText(opFields(delTarget->head->ops.get(0)), "DeleteLine(L1, L0, \"A3.\", \"\", alice, carol)",
              "conflicts: take on delete vs edit records the edited text and prevLineID 0");
    checkText(fullText(delTarget->text), "L2:B.[alice] L3:C.[alice]", "conflicts: the edited line is deleted");

    //A line deleted twice on the target goes back under the newer delete's prevLineID
    Engine twiceWorld(defaultBplusOrder, nullOut);
    Console twicePrompt(twiceWorld, nullOut, nullOut, false);
    Document* twiceTarget = forkedAbc(twicePrompt, twiceWorld);
    Document* twiceIncoming = *twiceWorld.documents.find(2);
    twicePrompt.executeLine("as alice delete 2");
    twicePrompt.executeLine("save");
    twicePrompt.executeLine("open other.txt");
    twicePrompt.executeLine("as carol edit 2 \"B2.\"");
    twicePrompt.executeLine("save");
    ScriptedAnswers firstAnswers(takeOnly, 1);
    Merger firstTake(twiceWorld, firstAnswers);
    firstTake.run(twiceIncoming, twiceTarget);
    twicePrompt.executeLine("open notes.txt");
    twicePrompt.executeLine("as alice insert 2 \"X.\"");
    twicePrompt.executeLine("as alice delete 3");
    twicePrompt.executeLine("save");
    twicePrompt.executeLine("open other.txt");
    twicePrompt.executeLine("as carol edit 2 \"B3.\"");
    twicePrompt.executeLine("save");
    checkText(fullText(twiceTarget->text), "L1:A.[alice] L4:X.[alice] L3:C.[alice]", "conflicts: deleted again");
    ScriptedAnswers secondAnswers(takeOnly, 1);
    Merger secondTake(twiceWorld, secondAnswers);
    secondTake.run(twiceIncoming, twiceTarget);
    checkEqual(secondAnswers.readCount(), 1, "conflicts: the second merge asks again");
    checkText(fullText(twiceTarget->text), "L1:A.[alice] L4:X.[alice] L2:B3.[carol] L3:C.[alice]",
              "conflicts: the newest DeleteLine gives the anchor");
}

static std::string postingsText(const DynamicArray<Posting>* list) {
    if (list == nullptr)
        return "none";
    std::string joined;
    for (int i = 0; i < list->size(); i++)
    {
        if (i > 0)
            joined += " ";
        joined += "F" + std::to_string(list->get(i).fileId) + "L" + std::to_string(list->get(i).lineId);
    }
    return joined;
}

static std::string treeCheck(const BPlusTree& tree) {
    std::string name;
    std::string detail;
    if (tree.check(name, detail))
        return "";
    return name + ": " + detail;
}

//Every key gets one posting, F1 and a made-up line
static void addKeys(BPlusTree& tree, const char* const* keys, int count) {
    for (int i = 0; i < count; i++)
        tree.addPosting(keys[i], 1, i + 1);
}

static void testBPlusTreeShapes() {
    //PRD 5.7.1, m = 3, the dump after every insert
    BPlusTree tree(3);
    checkText(tree.dump(), "[]\n", "bplus: a new tree is one empty leaf");
    checkText(treeCheck(tree), "", "bplus: the empty tree passes the check");
    tree.addPosting("eggs", 1, 1);
    tree.addPosting("flour", 1, 1);
    checkText(tree.dump(), "[eggs flour]\n", "bplus: eggs, flour fit in one leaf");
    tree.addPosting("honey", 1, 2);
    checkText(tree.dump(), "[flour]\n[eggs] [flour honey]\n", "bplus: honey splits the leaf and copies flour up");
    tree.addPosting("milk", 1, 3);
    checkText(tree.dump(), "[flour honey]\n[eggs] [flour] [honey milk]\n", "bplus: milk copies honey up");
    checkText(treeCheck(tree), "", "bplus: the check passes after milk");
    tree.addPosting("nuts", 1, 3);
    checkText(tree.dump(), "[honey]\n[flour] [milk]\n[eggs] [flour] [honey] [milk nuts]\n",
              "bplus: nuts splits the root and moves honey up");
    checkText(treeCheck(tree), "", "bplus: the check passes after nuts");

    //PRD merge example: the left side merges twice and the root goes away
    tree.removePosting("eggs", 1, 1);
    checkText(tree.dump(), "[honey milk]\n[flour] [honey] [milk nuts]\n", "bplus: deleting eggs shrinks the height");
    checkText(treeCheck(tree), "", "bplus: the check passes after the merge");
    checkText(postingsText(tree.find("eggs")), "none", "bplus: eggs is gone");
    checkText(postingsText(tree.find("flour")), "F1L1", "bplus: flour keeps its posting after the merge");

    //PRD borrow example: root [honey], leaves [eggs flour] [honey]
    BPlusTree borrowLeft(3);
    const char* const borrowKeys[] = {"eggs", "honey", "milk", "flour"};
    addKeys(borrowLeft, borrowKeys, 4);
    borrowLeft.removePosting("milk", 1, 3);
    checkText(borrowLeft.dump(), "[honey]\n[eggs flour] [honey]\n", "bplus: the borrow example's starting tree");
    borrowLeft.removePosting("honey", 1, 2);
    checkText(borrowLeft.dump(), "[flour]\n[eggs] [flour]\n", "bplus: flour moves across from the left sibling");
    checkText(treeCheck(borrowLeft), "", "bplus: the check passes after borrowing from the left");

    //Borrow from the right; the removed key was also the root's separator
    BPlusTree borrowRight(3);
    const char* const fiveKeys[] = {"eggs", "flour", "honey", "milk", "nuts"};
    addKeys(borrowRight, fiveKeys, 5);
    borrowRight.removePosting("honey", 1, 3);
    checkText(borrowRight.dump(), "[milk]\n[flour] [nuts]\n[eggs] [flour] [milk] [nuts]\n",
              "bplus: borrowing from the right fixes the root separator too");
    checkText(treeCheck(borrowRight), "", "bplus: no stale separator after borrowing from the right");

    //Merge with the left leaf, then the internal node borrows from its left sibling
    BPlusTree mergeLeft(3);
    const char* const sevenKeys[] = {"b", "c", "d", "e", "f", "a", "bb"};
    addKeys(mergeLeft, sevenKeys, 7);
    checkText(mergeLeft.dump(), "[d]\n[b c] [e]\n[a] [b bb] [c] [d] [e f]\n", "bplus: the seven-key tree");
    mergeLeft.removePosting("e", 1, 4);
    checkText(mergeLeft.dump(), "[d]\n[b c] [f]\n[a] [b bb] [c] [d] [f]\n", "bplus: removing e makes f the separator");
    mergeLeft.removePosting("f", 1, 5);
    checkText(mergeLeft.dump(), "[c]\n[b] [d]\n[a] [b bb] [c] [d]\n", "bplus: the right side borrows through the root");
    checkText(treeCheck(mergeLeft), "", "bplus: the check passes after rotating through the root");
    mergeLeft.removePosting("d", 1, 3);
    checkText(mergeLeft.dump(), "[b c]\n[a] [b bb] [c]\n", "bplus: merging with the left leaf shrinks the root");
    checkText(treeCheck(mergeLeft), "", "bplus: the check passes after merging left");

    //Removing a leaf's first key without underflow (m = 4) still fixes the separator
    BPlusTree wide(4);
    const char* const wideKeys[] = {"a", "b", "c", "d", "e"};
    addKeys(wide, wideKeys, 5);
    checkText(wide.dump(), "[c]\n[a b] [c d e]\n", "bplus: m = 4 splits the leaf after four keys");
    wide.removePosting("c", 1, 3);
    checkText(wide.dump(), "[d]\n[a b] [d e]\n", "bplus: the separator becomes the leaf's new first key");
    checkText(treeCheck(wide), "", "bplus: m = 4 check after removing a first key");

    //Merge with the right leaf, then the internal node borrows from its right sibling
    BPlusTree borrowInternal(3);
    const char* const rightKeys[] = {"b", "c", "d", "e", "f", "g"};
    addKeys(borrowInternal, rightKeys, 6);
    checkText(borrowInternal.dump(), "[d]\n[c] [e f]\n[b] [c] [d] [e] [f g]\n", "bplus: the b to g tree");
    borrowInternal.removePosting("b", 1, 1);
    checkText(borrowInternal.dump(), "[e]\n[d] [f]\n[c] [d] [e] [f g]\n",
              "bplus: the left side borrows from its right sibling through the root");
    checkText(treeCheck(borrowInternal), "", "bplus: the check passes after rotating left");

    //Emptying the tree leaves an empty root leaf
    for (int i = 0; i < 5; i++)
        borrowRight.removePosting(fiveKeys[i], 1, i + 1);
    checkText(borrowRight.dump(), "[]\n", "bplus: removing every key leaves one empty leaf");
    checkText(treeCheck(borrowRight), "", "bplus: the empty tree passes the check again");
}

static void testBPlusTreePostings() {
    BPlusTree tree(3);
    tree.addPosting("honey", 3, 1);
    tree.addPosting("honey", 1, 5);
    tree.addPosting("honey", 1, 2);
    tree.addPosting("honey", 1, 5);
    checkText(postingsText(tree.find("honey")), "F1L2 F1L5 F3L1", "bplus: postings sorted, no duplicates");
    tree.removePosting("honey", 2, 2);
    tree.removePosting("syrup", 1, 2);
    checkText(postingsText(tree.find("honey")), "F1L2 F1L5 F3L1", "bplus: removing a missing posting does nothing");
    tree.removePosting("honey", 1, 5);
    checkText(postingsText(tree.find("honey")), "F1L2 F3L1", "bplus: one posting removed");

    //PRD 5.7.2 keys in leaf order: eggs flour honey maple milk pancakes serve syrup with
    BPlusTree index(3);
    index.addPosting("pancakes", 1, 1);
    index.addPosting("pancakes", 2, 1);
    index.addPosting("eggs", 1, 1);
    index.addPosting("eggs", 2, 1);
    index.addPosting("flour", 1, 1);
    index.addPosting("flour", 2, 1);
    index.addPosting("serve", 2, 2);
    index.addPosting("serve", 1, 2);
    index.addPosting("with", 1, 2);
    index.addPosting("with", 2, 2);
    index.addPosting("honey", 1, 2);
    index.addPosting("maple", 2, 2);
    index.addPosting("syrup", 2, 2);
    index.addPosting("syrup", 2, 5);
    index.addPosting("milk", 1, 3);
    checkText(treeCheck(index), "", "bplus: the nine-key index passes the check");
    DynamicArray<Posting> found;
    index.prefixScan("s", found);
    checkText(postingsText(&found), "F1L2 F2L2 F2L5", "bplus: s* merges serve and syrup and drops the copy");
    index.prefixScan("ma", found);
    checkText(postingsText(&found), "F2L2", "bplus: ma* takes maple and stops at milk");
    index.prefixScan("m", found);
    checkText(postingsText(&found), "F1L3 F2L2", "bplus: m* takes maple and milk");
    index.prefixScan("pan", found);
    checkText(postingsText(&found), "F1L1 F2L1", "bplus: pan* finds pancakes");
    index.prefixScan("a", found);
    checkText(postingsText(&found), "", "bplus: a prefix before every key finds nothing");
    index.prefixScan("z", found);
    checkText(postingsText(&found), "", "bplus: a prefix after every key finds nothing");
    index.prefixScan("withe", found);
    checkText(postingsText(&found), "", "bplus: a prefix longer than the key finds nothing");
    index.prefixScan("with", found);
    checkText(postingsText(&found), "F1L2 F2L2", "bplus: a whole word is its own prefix");

    //PRD 5.7.1 edit example: honey goes from F2, maple and syrup gain it
    BPlusTree edit(4);
    edit.addPosting("honey", 1, 2);
    edit.addPosting("honey", 2, 2);
    edit.removePosting("honey", 2, 2);
    edit.addPosting("maple", 2, 2);
    edit.addPosting("syrup", 2, 2);
    checkText(postingsText(edit.find("honey")) + " | " + postingsText(edit.find("maple")) + " | " +
              postingsText(edit.find("syrup")), "F1L2 | F2L2 | F2L2", "bplus: the edit example's postings");

    //Purging F2 takes one scan; keys only F2 had disappear
    HashSet<unsigned long long> gone;
    gone.add(2);
    index.purgeFiles(gone);
    checkText(treeCheck(index), "", "bplus: the check passes after the purge");
    checkText(postingsText(index.find("maple")) + " | " + postingsText(index.find("syrup")), "none | none",
              "bplus: keys only in F2 are removed");
    checkText(postingsText(index.find("pancakes")) + " | " + postingsText(index.find("serve")), "F1L1 | F1L2",
              "bplus: other files keep their postings");
    index.prefixScan("", found);
    checkText(postingsText(&found), "F1L1 F1L2 F1L3", "bplus: only F1 is left");
    HashSet<unsigned long long> none;
    index.purgeFiles(none);
    checkText(postingsText(index.find("milk")), "F1L3", "bplus: purging no files changes nothing");

    //Purging two files at once empties almost every key and the tree shrinks to one leaf
    BPlusTree many(3);
    for (int i = 0; i < 20; i++)
        many.addPosting("t" + std::to_string(10 + i), 2, i + 1);
    many.addPosting("t15", 1, 7);
    many.addPosting("t20", 3, 4);
    HashSet<unsigned long long> twoFiles;
    twoFiles.add(2);
    twoFiles.add(3);
    many.purgeFiles(twoFiles);
    checkText(many.dump(), "[t15]\n", "bplus: purging F2 and F3 leaves one key in one leaf");
    checkText(postingsText(many.find("t15")), "F1L7", "bplus: the F1 posting survives the purge");
    checkText(treeCheck(many), "", "bplus: the check passes after the big purge");
}

//Random adds, removes and purges against a table of which postings each token has
static void testBPlusTreeRandom() {
    const int tokenCount = 125;
    const int files = 3;
    const int linesPerFile = 4;
    const int slots = files * linesPerFile;
    const char* const letters = "abcde";
    std::string tokens[tokenCount];
    for (int i = 0; i < tokenCount; i++)
        tokens[i] = std::string(1, letters[i / 25]) + letters[i / 5 % 5] + letters[i % 5];
    for (int order = 3; order <= 7; order++)
    {
        BPlusTree tree(order);
        bool present[tokenCount][slots] = {};
        Lcg random(2026 + order);
        std::string problem;
        int largest = 0;
        int keys = 0;
        int removes = 0;
        for (int step = 0; step < 5000 && problem.empty(); step++)
        {
            int token = (int)random.below(tokenCount);
            int slot = (int)random.below(slots);
            unsigned long long fileId = slot / linesPerFile + 1;
            unsigned long long lineId = slot % linesPerFile + 1;
            //First half mostly adds, second half mostly removes; every 1000th step purges a file
            unsigned long long addChance = step < 2500 ? 7 : 3;
            if (step % 1000 == 999)
            {
                HashSet<unsigned long long> gone;
                gone.add(fileId);
                tree.purgeFiles(gone);
                for (int t = 0; t < tokenCount; t++)
                {
                    for (int s = 0; s < slots; s++)
                    {
                        if (s / linesPerFile + 1 == (int)fileId)
                            present[t][s] = false;
                    }
                }
            }
            else if (random.below(10) < addChance)
            {
                tree.addPosting(tokens[token], fileId, lineId);
                present[token][slot] = true;
            }
            else
            {
                tree.removePosting(tokens[token], fileId, lineId);
                present[token][slot] = false;
                removes++;
            }

            std::string where = "m = " + std::to_string(order) + ", step " + std::to_string(step) + ": ";
            std::string shape = treeCheck(tree);
            if (!shape.empty())
                problem = where + shape;
            keys = 0;
            for (int t = 0; t < tokenCount && problem.empty(); t++)
            {
                std::string expected;
                for (int s = 0; s < slots; s++)
                {
                    if (present[t][s])
                        expected += (expected.empty() ? "F" : " F") + std::to_string(s / linesPerFile + 1) + "L" +
                                    std::to_string(s % linesPerFile + 1);
                }
                if (expected.empty())
                    expected = "none";
                else
                    keys++;
                if (postingsText(tree.find(tokens[t])) != expected)
                    problem = where + "postings of " + tokens[t] + " differ";
            }
            if (keys > largest)
                largest = keys;

            //A prefix of one or two letters against the table
            if (step % 25 == 0 && problem.empty())
            {
                std::string prefix = tokens[token].substr(0, 1 + step / 25 % 2);
                DynamicArray<Posting> found;
                tree.prefixScan(prefix, found);
                std::string expected;
                for (int s = 0; s < slots; s++)
                {
                    bool any = false;
                    for (int t = 0; t < tokenCount; t++)
                        any = any || (present[t][s] && tokens[t].compare(0, prefix.size(), prefix) == 0);
                    if (any)
                        expected += (expected.empty() ? "F" : " F") + std::to_string(s / linesPerFile + 1) + "L" +
                                    std::to_string(s % linesPerFile + 1);
                }
                if (postingsText(&found) != expected)
                    problem = where + "prefix " + prefix + "* differs";
            }
        }
        std::string label = "bplus random m = " + std::to_string(order) + ": ";
        checkText(problem, "", label + "5000 operations match the table and pass the check");
        check(largest >= 100, label + "tree grew past 100 keys (" + std::to_string(largest) + ")");
        check(removes >= 1500, label + "at least 1500 removes (" + std::to_string(removes) + ")");

        //Remove what is left, smallest key first for odd m and largest first for even m, checking every removal
        std::string cleanup;
        for (int i = 0; i < tokenCount; i++)
        {
            int t = order % 2 == 1 ? i : tokenCount - 1 - i;
            for (int s = 0; s < slots; s++)
                tree.removePosting(tokens[t], s / linesPerFile + 1, s % linesPerFile + 1);
            if (cleanup.empty())
                cleanup = treeCheck(tree);
        }
        checkText(cleanup, "", label + "the check passes while emptying the tree");
        checkText(tree.dump(), "[]\n", label + "removing everything leaves one empty leaf");
        checkText(treeCheck(tree), "", label + "the empty tree passes the check");
    }
}

static std::string indexed(const Engine& engine, const char* token) {
    return postingsText(engine.index.find(token));
}

static void testSearchIndex() {
    //PRD 5.7.1: vegan.txt's edit of L2 moves only honey, maple and syrup
    std::ostream nullOut(nullptr);
    Engine engine(fuzzBplusOrder, nullOut);
    Console console(engine, nullOut, nullOut, false);
    console.executeLine("new recipes.txt");
    console.executeLine("open recipes.txt");
    console.executeLine("as alice add \"Pancakes need eggs and flour.\"");
    console.executeLine("as bob add \"Serve with honey.\"");
    console.executeLine("as alice add \"Cook five minutes per side.\"");
    checkText(indexed(engine, "honey"), "none", "index: staged lines are not indexed");
    console.executeLine("save");
    console.executeLine("fork recipes.txt vegan.txt");
    checkText(indexed(engine, "honey"), "F1L2 F2L2", "index: fork copies the postings (before c3)");
    checkText(indexed(engine, "pancakes"), "F1L1 F2L1", "index: fork copies every line");
    console.executeLine("open vegan.txt");
    console.executeLine("as carol edit 2 \"Serve with maple syrup.\"");
    checkText(indexed(engine, "maple"), "none", "index: a staged edit is not indexed");
    console.executeLine("save");
    checkText(indexed(engine, "honey"), "F1L2", "index: only-old token loses the posting");
    checkText(indexed(engine, "maple"), "F2L2", "index: only-new token maple gains it");
    checkText(indexed(engine, "syrup"), "F2L2", "index: only-new token syrup gains it");
    checkText(indexed(engine, "serve") + " | " + indexed(engine, "with"), "F1L2 F2L2 | F1L2 F2L2",
              "index: tokens in both texts keep their postings");
    checkText(treeCheck(engine.index), "", "index: the m = 3 tree passes its check after save");

    //One posting per distinct token, and an edit keeps the tokens it shares
    console.executeLine("as dave add \"to be or not to be\"");
    console.executeLine("save");
    checkText(indexed(engine, "to") + " | " + indexed(engine, "be"), "F2L4 | F2L4",
              "index: repeated tokens give one posting");
    console.executeLine("as dave edit 4 \"to go\"");
    console.executeLine("save");
    checkText(indexed(engine, "to") + " | " + indexed(engine, "be") + " | " + indexed(engine, "go"),
              "F2L4 | none | F2L4", "index: edit removes be, keeps to, adds go");
    console.executeLine("as dave delete 4");
    console.executeLine("save");
    checkText(indexed(engine, "to") + " | " + indexed(engine, "go"), "none | none",
              "index: delete removes every token of the old text");
    console.executeLine("as dave add \"Discard me.\"");
    console.executeLine("discard");
    checkText(indexed(engine, "discard"), "none", "index: discarded lines never reach the index");

    //A merge indexes its applied ops on the target
    console.executeLine("merge vegan.txt into recipes.txt");
    checkText(indexed(engine, "honey"), "none", "index: merged edit removes the target's honey");
    checkText(indexed(engine, "maple"), "F1L2 F2L2", "index: merged edit adds maple to the target");
    checkText(treeCheck(engine.index), "", "index: tree fine after the merge");

    //Emptying the bin purges binned documents; a later fork gets its own postings
    console.executeLine("rm vegan.txt");
    checkText(indexed(engine, "maple"), "F1L2 F2L2", "index: rm keeps the postings (filtered at query time)");
    console.executeLine("restore 1");
    console.executeLine("rm vegan.txt");
    console.executeLine("emptybin");
    checkText(indexed(engine, "maple") + " | " + indexed(engine, "pancakes"), "F1L2 | F1L1",
              "index: emptybin purges the freed document");
    console.executeLine("fork recipes.txt copy.txt");
    checkText(indexed(engine, "maple"), "F1L2 F3L2", "index: fork after the purge");
    checkText(treeCheck(engine.index), "", "index: tree fine after purge and fork");
}

static std::string graphEdges(const DocGraph& graph, unsigned long long id, bool outgoing) {
    const Vertex* vertex = graph.vertex(id);
    if (vertex == nullptr)
        return "missing";
    const DynamicArray<Edge>& list = outgoing ? vertex->out : vertex->in;
    std::string joined;
    for (int i = 0; i < list.size(); i++)
    {
        if (i > 0)
            joined += " ";
        joined += "F" + std::to_string(list.get(i).other) + "x" + std::to_string(list.get(i).count);
    }
    return joined;
}

static std::string graphPending(const DocGraph& graph, unsigned long long id) {
    const Vertex* vertex = graph.vertex(id);
    if (vertex == nullptr)
        return "missing";
    std::string joined;
    for (int i = 0; i < vertex->unresolved.size(); i++)
    {
        if (i > 0)
            joined += " ";
        joined += vertex->unresolved.get(i).path + "x" + std::to_string(vertex->unresolved.get(i).count);
    }
    return joined;
}

static std::string scanned(const std::string& text, bool embeds) {
    DynamicArray<std::string> targets;
    if (embeds)
        scanEmbeds(text, targets);
    else
        scanLinks(text, targets);
    return joinWords(targets);
}

static std::string idList(const DynamicArray<unsigned long long>& ids) {
    std::string joined;
    for (int i = 0; i < ids.size(); i++)
    {
        if (i > 0)
            joined += " ";
        joined += std::to_string(ids.get(i));
    }
    return joined;
}

static std::string bfsText(const DocGraph& graph, unsigned long long start, int depth) {
    DynamicArray<unsigned long long> order;
    DynamicArray<int> distance;
    graph.bfs(start, depth, order, distance);
    std::string joined;
    for (int i = 0; i < order.size(); i++)
    {
        if (i > 0)
            joined += " ";
        joined += std::to_string(order.get(i)) + ":" + std::to_string(distance.get(i));
    }
    return joined;
}

static void testDocGraph() {
    check(isLinkTarget("notes.txt") && isLinkTarget("/university/notes.txt") && isLinkTarget("/a"),
          "graph: names and absolute paths are targets");
    check(!isLinkTarget("") && !isLinkTarget("/") && !isLinkTarget("/a/") && !isLinkTarget("a/b.txt") &&
          !isLinkTarget("//A") && !isLinkTarget("/a//B") && !isLinkTarget("my notes") && !isLinkTarget("..") &&
          !isLinkTarget("/../x") && !isLinkTarget("../x.txt"),
          "graph: empty, slashes in the wrong place, spaces and .. are not targets");
    checkText(scanned("See [[a.txt]] and [[a.txt]].", false), "a.txt a.txt", "graph: repeats are kept");
    checkText(scanned("[[[b.txt]]", false), "b.txt", "graph: an invalid [[ resumes at the next character");
    checkText(scanned("[[bad name]] [[c.txt]] [[x.txt", false), "c.txt", "graph: bad content and no closing");
    checkText(scanned("{{embed:a.txt}} [[b]]", true) + " | " + scanned("{{embed:a.txt}} [[b]]", false),
              "a.txt | b", "graph: embeds and links are told apart");
    checkText(scanned("{{embed:}} {{embed:{{embed:/f/g}}", true), "/f/g", "graph: nested embed opening");

    DocGraph graph;
    graph.addVertex(1);
    graph.addVertex(2);
    graph.addVertex(3);
    graph.addReference(1, 2, "/b", 2);
    graph.addReference(1, 3, "/c", 1);
    checkText(graphEdges(graph, 1, true) + " | " + graphEdges(graph, 2, false), "F2x2 F3x1 | F1x2",
              "graph: counted edges, in mirrors out");
    graph.removeReference(1, 2, "/b", 1);
    checkText(graphEdges(graph, 1, true), "F2x1 F3x1", "graph: count goes down");
    graph.removeReference(1, 2, "/b", 1);
    checkText(graphEdges(graph, 1, true) + " | " + graphEdges(graph, 2, false), "F3x1 | ",
              "graph: at 0 the edge leaves both lists");
    graph.addReference(1, 2, "/b", 1);
    checkText(graphEdges(graph, 1, true), "F3x1 F2x1", "graph: a new edge goes to the end");
    graph.addReference(1, 0, "/ghost", 1);
    graph.addReference(1, 0, "/ghost", 1);
    checkText(graphPending(graph, 1), "/ghostx2", "graph: one pending entry per path, counted");
    graph.removeReference(1, 0, "/ghost", 1);
    checkText(graphPending(graph, 1), "/ghostx1", "graph: pending count goes down");
    graph.addReference(3, 1, "/a", 1);
    graph.removeVertex(2, "/b");
    checkText(graphEdges(graph, 1, true) + " | " + graphPending(graph, 1) + " | " + graphEdges(graph, 2, true),
              "F3x1 | /ghostx1 /bx1 | missing", "graph: removing a vertex makes links into it pending");
    graph.removeVertex(1, "/a");
    checkText(graphEdges(graph, 3, false) + " | " + graphEdges(graph, 3, true) + " | " + graphPending(graph, 3),
              " |  | /ax1", "graph: its out edges leave the neighbours, its in edges become pending");
    graph.addVertex(4);
    graph.resolvePending("/a", 4, false);
    checkText(graphEdges(graph, 3, true) + " | " + graphPending(graph, 3) + " | " + graphEdges(graph, 4, false),
              "F4x1 |  | F3x1", "graph: resolvePending turns the entry into an edge");
    graph.addVertex(5);
    graph.addReference(5, 5, "/e", 1);
    checkText(graphEdges(graph, 5, true) + " | " + graphEdges(graph, 5, false), "F5x1 | F5x1", "graph: self edge");
    graph.removeVertex(5, "/e");
    check(graph.vertex(5) == nullptr, "graph: a vertex with a self edge can be removed");

    //Cycle checks: 1 -> 2 -> 3 and 1 -> 3, then 3 -> 4
    DocGraph embeds;
    for (unsigned long long id = 1; id <= 4; id++)
        embeds.addVertex(id);
    embeds.addReference(1, 2, "/2", 1);
    embeds.addReference(2, 3, "/3", 1);
    embeds.addReference(1, 3, "/3", 1);
    embeds.addReference(3, 4, "/4", 1);
    DynamicArray<unsigned long long> path;
    check(embeds.wouldCreateCycle(3, 1, path), "graph: 3 embedding 1 closes a cycle");
    checkText(idList(path), "1 2 3", "graph: the cycle path follows the first out edge first");
    DynamicArray<unsigned long long> none;
    check(!embeds.wouldCreateCycle(1, 4, none) && none.size() == 0, "graph: 1 embedding 4 is fine");
    DynamicArray<unsigned long long> self;
    check(embeds.wouldCreateCycle(2, 2, self) && idList(self) == "2", "graph: self-embed is a cycle");
    embeds.addReference(4, 0, "/1", 1);
    embeds.resolvePending("/1", 1, true);
    checkText(graphPending(embeds, 4) + " | " + graphEdges(embeds, 4, true), "/1x1 | ",
              "graph: a pending embed that would close a cycle stays pending");
    embeds.joinPending(4, 1, "/1");
    checkText(graphPending(embeds, 4), "/1x1", "graph: joinPending needs an edge to join");
    embeds.addVertex(6);
    embeds.addReference(6, 0, "/1", 2);
    embeds.addReference(6, 1, "/1", 1);
    embeds.joinPending(6, 1, "/1");
    checkText(graphPending(embeds, 6) + " | " + graphEdges(embeds, 6, true), " | F1x3",
              "graph: joinPending moves the pending count into the edge");

    checkText(bfsText(embeds, 1, 1), "2:1 3:1", "graph: bfs one level");
    checkText(bfsText(embeds, 1, 5), "2:1 3:1 4:2", "graph: bfs visits each vertex once, in out order");
    checkText(bfsText(embeds, 1, 0), "", "graph: bfs of 0 levels is empty");
    checkText(bfsText(embeds, 4, 3), "", "graph: no out edges, nothing related");
}

static void testEngineGraphs() {
    std::ostream nullOut(nullptr);
    Engine engine(defaultBplusOrder, nullOut);
    Console console(engine, nullOut, nullOut, false);
    console.executeLine("new a.txt");
    console.executeLine("new b.txt");
    console.executeLine("new c.txt");
    console.executeLine("open a.txt");
    console.executeLine("as alice embed b.txt");
    console.executeLine("save");
    checkText(graphEdges(engine.embeds, 1, true), "F2x1", "engine: saved embed is an edge");

    //The rejected save takes back the tentative b -> c edge it tried first
    console.executeLine("open b.txt");
    console.executeLine("as bob add \"{{embed:c.txt}}\"");
    console.executeLine("as bob add \"{{embed:a.txt}}\"");
    console.executeLine("save");
    checkEqual(engine.current->staged.size(), 2, "engine: rejected save leaves the ops staged");
    checkText(graphEdges(engine.embeds, 2, true) + " | " + graphEdges(engine.embeds, 3, false), " | ",
              "engine: every tentative edge is rolled back");
    console.executeLine("discard");
    checkText(graphEdges(engine.links, 1, true), "", "engine: embeds are not links");

    //A fork whose text embeds its own new name: that embed stays pending, the source's resolves
    console.executeLine("open c.txt");
    console.executeLine("as carol add \"{{embed:d.txt}} [[d.txt]]\"");
    console.executeLine("save");
    console.executeLine("fork c.txt d.txt");
    checkText(graphEdges(engine.embeds, 3, true) + " | " + graphPending(engine.embeds, 4), "F4x1 | /d.txtx1",
              "engine: fork keeps a self-embed pending (D38)");
    checkText(graphEdges(engine.links, 4, true) + " | " + graphEdges(engine.links, 4, false), "F4x1 | F4x1 F3x1",
              "engine: fork links to itself, then the source's pending link resolves");

    //Links between documents in a binned folder come back with the folder
    console.executeLine("mkdir box");
    console.executeLine("cd box");
    console.executeLine("new m.txt");
    console.executeLine("new n.txt");
    console.executeLine("open m.txt");
    console.executeLine("as alice add \"[[n.txt]] [[/a.txt]]\"");
    console.executeLine("save");
    console.executeLine("cd /");
    console.executeLine("rm box");
    checkText(graphEdges(engine.links, 1, false) + " | " + graphEdges(engine.links, 5, true), " | missing",
              "engine: rm takes the folder's documents out of the graph");
    console.executeLine("restore 1");
    checkText(graphEdges(engine.links, 5, true) + " | " + graphPending(engine.links, 5) + " | " +
              graphEdges(engine.links, 1, false), "F6x1 F1x1 |  | F5x1", "engine: restore rescans and resolves");

    //A merge updates the graph from its applied ops
    console.executeLine("fork a.txt e.txt");
    console.executeLine("open e.txt");
    console.executeLine("as erin add \"[[c.txt]]\"");
    console.executeLine("save");
    console.executeLine("merge e.txt into a.txt");
    checkText(graphEdges(engine.links, 3, false), "F7x1 F1x1", "engine: merged link adds the target's backlink");
}

//Words whose k positions in an m-counter filter include the given counter (PRD 3.3 formula, not the class)
static void wordsOnCounter(int counter, int m, int k, int wanted, DynamicArray<std::string>& out) {
    for (int i = 0; out.size() < wanted; i++)
    {
        std::string word = "w" + std::to_string(i);
        unsigned long long h1 = fnv1a(word);
        unsigned long long h2 = djb2(word) | 1;
        for (int j = 0; j < k; j++)
        {
            if ((int)((h1 + j * h2) % m) == counter)
            {
                out.push(word);
                break;
            }
        }
    }
}

static void testCountingBloom() {
    CountingBloomFilter empty(16, 2);
    check(!empty.mightContain("spam") && empty.saturatedCount() == 0, "counting: an empty filter rejects everything");
    empty.remove("spam");
    checkEqual(empty.counterAt((int)(fnv1a("spam") % 16)), 0, "counting: removing from 0 stays at 0");

    //PRD 5.11 walk-through with m = 16, k = 2 and our real positions
    CountingBloomFilter filter(16, 2);
    int spamA = (int)(fnv1a("spam") % 16);
    int spamB = (int)((fnv1a("spam") + (djb2("spam") | 1)) % 16);
    filter.add("spam");
    check(filter.counterAt(spamA) >= 1 && filter.counterAt(spamB) >= 1, "counting: add raises both counters");
    check(filter.mightContain("spam"), "counting: an added word is found");
    filter.add("scam");
    filter.remove("spam");
    check(filter.mightContain("scam"), "counting: removing spam keeps scam");
    int total = 0;
    for (int i = 0; i < 16; i++)
        total += filter.counterAt(i);
    checkEqual(total, 2, "counting: only scam's two increments are left");

    //Saturation: 16 words on counter 5 stop at 15, and taking one out leaves 15
    DynamicArray<std::string> sharing;
    wordsOnCounter(5, 16, 2, 16, sharing);
    CountingBloomFilter crowded(16, 2);
    for (int i = 0; i < sharing.size(); i++)
        crowded.add(sharing.get(i));
    checkEqual(crowded.counterAt(5), 15, "counting: 16 words on one counter stop at 15");
    check(crowded.saturatedCount() >= 1, "counting: the full counter is saturated");
    crowded.remove(sharing.get(0));
    checkEqual(crowded.counterAt(5), 15, "counting: unblocking one of them leaves 15");
    bool allFound = true;
    for (int i = 1; i < sharing.size(); i++)
        allFound = allFound && crowded.mightContain(sharing.get(i));
    check(allFound, "counting: the other 15 words are still found");

    //No false negatives: 300 words in, every one found; half taken out, the rest still found
    CountingBloomFilter big(blocklistCounters, blocklistHashes);
    for (int i = 0; i < 300; i++)
        big.add("word" + std::to_string(i));
    bool noMiss = true;
    for (int i = 0; i < 300; i++)
        noMiss = noMiss && big.mightContain("word" + std::to_string(i));
    check(noMiss, "counting: no false negatives after adds");
    for (int i = 0; i < 300; i += 2)
        big.remove("word" + std::to_string(i));
    noMiss = true;
    for (int i = 1; i < 300; i += 2)
        noMiss = noMiss && big.mightContain("word" + std::to_string(i));
    check(noMiss, "counting: no false negatives after removes");
    checkEqual(big.size(), 1024, "counting: default size");
    checkEqual(big.hashCount(), 3, "counting: default hashes");
}

static bool throwsCommandError(Blocklist& list, bool blocking, const std::string& word, const std::string& message) {
    try {
        if (blocking)
            list.block(word);
        else
            list.unblock(word);
    } catch (const CommandError& error) {
        return error.message == message;
    }
    return false;
}

static void testBlocklist() {
    Blocklist list;
    checkText(list.block("SPAM"), "spam", "blocklist: words are lowercased");
    check(throwsCommandError(list, true, "Spam", "spam is already blocked"), "blocklist: already blocked");
    check(throwsCommandError(list, true, "Spam!", "a blocked word may contain only letters and digits"),
          "blocklist: block needs letters and digits");
    check(throwsCommandError(list, false, "a-b", "a blocked word may contain only letters and digits"),
          "blocklist: unblock needs letters and digits");
    check(throwsCommandError(list, false, "hello", "hello is not blocked"), "blocklist: not blocked");
    check(list.isBlocked("spam", true), "blocklist: spam is blocked");
    check(!list.isBlocked("spammer", false), "blocklist: whole words only");
    checkEqual(list.avoidedLookups(), 0, "blocklist: a blocked word is no avoided lookup");
    list.block("scam");
    list.block("42");
    DynamicArray<std::string> words;
    list.sortedWords(words);
    checkText(joinWords(words), "42 scam spam", "blocklist: words in order");

    //A word with a zero counter is an avoided lookup only when asked to count it
    Blocklist counting;
    counting.block("spam");
    bool zeroSeen = !counting.isBlocked("eggs", false);
    checkEqual(counting.avoidedLookups(), 0, "blocklist: show-style checks count nothing");
    counting.isBlocked("eggs", true);
    check(zeroSeen && counting.avoidedLookups() == 1, "blocklist: edit checks count avoided lookups");

    //16 words on one counter saturate it; after unblocking one the exact set still says no
    DynamicArray<std::string> sharing;
    int counter = (int)(fnv1a("spam") % blocklistCounters);
    wordsOnCounter(counter, blocklistCounters, blocklistHashes, 16, sharing);
    Blocklist full;
    for (int i = 0; i < sharing.size(); i++)
        full.block(sharing.get(i));
    checkEqual(full.counters().counterAt(counter), 15, "blocklist: shared counter saturates");
    full.unblock(sharing.get(0));
    checkEqual(full.counters().counterAt(counter), 15, "blocklist: unblock leaves the saturated counter");
    check(!full.isBlocked(sharing.get(0), false), "blocklist: the exact set decides after unblock");
    check(full.isBlocked(sharing.get(1), false), "blocklist: the others stay blocked");
}

static void testEngineBlocklist() {
    std::ostream nullOut(nullptr);
    Engine engine(defaultBplusOrder, nullOut);
    Console console(engine, nullOut, nullOut, false);
    console.executeLine("new a.txt");
    console.executeLine("open a.txt");
    console.executeLine("block spam");
    console.executeLine("as alice add \"Buy SPAM, eggs and milk.\"");
    checkEqual(engine.blocklist.avoidedLookups(), 4, "engine: PRD 5.11 avoided lookups");
    checkEqual(engine.blockedLineCount(engine.current), 1, "engine: one blocked line");
    console.executeLine("show");
    checkEqual(engine.blocklist.avoidedLookups(), 4, "engine: show counts no avoided lookups");
    console.executeLine("as alice delete 1");
    checkEqual(engine.blocklist.avoidedLookups(), 4, "engine: deletes are not checked");
    checkEqual(engine.blockedLineCount(engine.current), 0, "engine: deleted line is not counted");
    console.executeLine("as alice add \"one two\"");
    console.executeLine("as alice edit 1 \"spam two\"");
    checkEqual(engine.blocklist.avoidedLookups(), 7, "engine: add and edit both check");
    console.executeLine("save");

    //A merge that inserts a line and then edits it checks that line once, at the end
    console.executeLine("fork a.txt b.txt");
    console.executeLine("open b.txt");
    console.executeLine("as bob add \"three four\"");
    console.executeLine("as bob edit 2 \"spam five\"");
    console.executeLine("save");
    long long before = engine.blocklist.avoidedLookups();
    console.executeLine("merge b.txt into a.txt");
    checkEqual(engine.blocklist.avoidedLookups() - before, 1, "engine: merged line checked once");
    Document** merged = engine.documents.find(1);
    checkEqual(engine.blockedLineCount(*merged), 2, "engine: both lines of the merge are blocked");
    console.executeLine("unblock spam");
    checkEqual(engine.blockedLineCount(*merged), 0, "engine: unblock clears the status count");
}

//Collects what is written to a stream, so a test can read the output without <sstream>
class TextCollector : public std::streambuf {
public:
    std::string text;

protected:
    int_type overflow(int_type c) override {
        if (!traits_type::eq_int_type(c, traits_type::eof()))
            text += traits_type::to_char_type(c);
        return traits_type::not_eof(c);
    }
};

static std::string invariantResult(const Engine& engine, std::string& detail) {
    InvariantChecker checker;
    std::string name;
    detail.clear();
    if (checker.checkAll(engine, name, detail))
        return "all ok";
    return name;
}

//Two saved documents: a.txt has three lines (root L2), a link and an embed of b.txt; spam is blocked
struct CheckedWorld {
    Engine engine;
    Console console;

    CheckedWorld(std::ostream& out, std::ostream& toolOut) : engine(defaultBplusOrder, out),
                                                              console(engine, out, toolOut, false) {
        console.executeLine("new a.txt");
        console.executeLine("new b.txt");
        console.executeLine("open a.txt");
        console.executeLine("as alice add \"apple banana cherry date\"");
        console.executeLine("as alice add \"see [[b.txt]]\"");
        console.executeLine("as alice add \"{{embed:b.txt}}\"");
        console.executeLine("save");
        console.executeLine("block spam");
    }

    Document* a() {
        return *engine.documents.find(1);
    }
};

static void testCheckerCorruption() {
    std::ostream nullOut(nullptr);
    std::string detail;

    CheckedWorld clean(nullOut, nullOut);
    long long avoided = clean.engine.blocklist.avoidedLookups();
    long long tick = clean.engine.now();
    checkText(invariantResult(clean.engine, detail), "all ok", "checker: a clean world passes");
    checkEqual(clean.engine.blocklist.avoidedLookups(), avoided, "checker: counts no avoided lookups");
    checkEqual(clean.engine.now(), tick, "checker: does not tick");
    checkEqual(clean.a()->text.lineTree().rootNode()->lineId, 2, "checker: L2 is the root of a.txt");

    CheckedWorld size(nullOut, nullOut);
    size.a()->text.find(1)->size = 5;
    checkText(invariantResult(size.engine, detail), "avl-size", "checker: AVL size");
    checkText(detail, "a.txt, node L1, size 5, expected 1", "checker: AVL size detail");

    CheckedWorld height(nullOut, nullOut);
    height.a()->text.find(3)->height = 4;
    checkText(invariantResult(height.engine, detail), "avl-height", "checker: AVL height");

    //L3 hangs under L1, so the root has a left subtree of height 2 and no right one
    CheckedWorld balance(nullOut, nullOut);
    LineNode* first = balance.a()->text.find(1);
    LineNode* third = balance.a()->text.find(3);
    third->parent->right = nullptr;
    first->left = third;
    third->parent = first;
    first->height = 2;
    first->size = 2;
    checkText(invariantResult(balance.engine, detail), "avl-balance", "checker: AVL balance");
    checkText(detail, "a.txt, node L2, balance factor 2", "checker: AVL balance detail");

    CheckedWorld parent(nullOut, nullOut);
    parent.a()->text.find(3)->parent = nullptr;
    checkText(invariantResult(parent.engine, detail), "avl-parent", "checker: AVL parent link");

    CheckedWorld lineMap(nullOut, nullOut);
    const_cast<HashMap<unsigned long long, LineNode*>&>(lineMap.a()->text.lineMap()).remove(3);
    checkText(invariantResult(lineMap.engine, detail), "avl-linemap", "checker: LineID map size");
    checkText(detail, "a.txt, the map holds 2 lines, the tree 3", "checker: LineID map size detail");

    CheckedWorld wrongNode(nullOut, nullOut);
    LineNode* firstLine = wrongNode.a()->text.find(1);
    const_cast<HashMap<unsigned long long, LineNode*>&>(wrongNode.a()->text.lineMap()).put(3, firstLine);
    checkText(invariantResult(wrongNode.engine, detail), "avl-linemap", "checker: LineID mapped to another node");
    checkText(detail, "a.txt, L3 is not mapped to its node", "checker: wrong node detail");

    CheckedWorld depth(nullOut, nullOut);
    depth.a()->head->depth = 9;
    checkText(invariantResult(depth.engine, detail), "dag-depth", "checker: DAG depth");
    checkText(detail, "c3, depth 9, expected 1", "checker: DAG depth detail");

    CheckedWorld refs(nullOut, nullOut);
    refs.a()->head->refCount++;
    checkText(invariantResult(refs.engine, detail), "dag-refcount", "checker: DAG ref count");
    checkText(detail, "c3, refCount 2, expected 1", "checker: DAG ref count detail");
    refs.a()->head->refCount--;

    CheckedWorld loop(nullOut, nullOut);
    Commit* rootCommit = loop.engine.dag.find(1);
    rootCommit->parent1 = loop.a()->head;
    checkText(invariantResult(loop.engine, detail), "dag-acyclic", "checker: DAG parent made later");
    checkText(detail, "c1 has parent c3", "checker: DAG acyclic detail");
    rootCommit->parent1 = nullptr;

    CheckedWorld lostHead(nullOut, nullOut);
    Commit stranger(99, 0);
    Commit* realHead = lostHead.a()->head;
    lostHead.a()->head = &stranger;
    checkText(invariantResult(lostHead.engine, detail), "dag-head", "checker: head outside the DAG");
    lostHead.a()->head = realHead;

    //The new separator still sorts between the two children, so only the separator rule breaks
    CheckedWorld separator(nullOut, nullOut);
    BPlusNode* indexRoot = separator.engine.index.rootNode();
    check(!indexRoot->isLeaf, "checker: the index has an internal root");
    BPlusNode* leftLeaf = indexRoot->children[0];
    while (!leftLeaf->isLeaf)
        leftLeaf = leftLeaf->children[leftLeaf->keyCount];
    indexRoot->keys[0] = leftLeaf->keys[leftLeaf->keyCount - 1] + "0";
    checkText(invariantResult(separator.engine, detail), "bplus-separator", "checker: B+ separator");

    CheckedWorld posting(nullOut, nullOut);
    posting.engine.index.addPosting("ghost", 1, 1);
    checkText(invariantResult(posting.engine, detail), "bplus-posting", "checker: posting for a missing token");
    checkText(detail, "token ghost, F1 L1, the line does not have the token", "checker: posting detail");

    CheckedWorld missing(nullOut, nullOut);
    missing.engine.index.removePosting("apple", 1, 1);
    checkText(invariantResult(missing.engine, detail), "bplus-posting", "checker: missing posting");
    checkText(detail, "token apple, F1 L1, missing from the index", "checker: missing posting detail");

    CheckedWorld outside(nullOut, nullOut);
    Commit foreign(0, 0);
    outside.a()->head->parent2 = &foreign;
    checkText(invariantResult(outside.engine, detail), "dag-acyclic", "checker: parent outside the DAG");
    checkText(detail, "c3 has a parent outside the DAG", "checker: outside parent detail");
    outside.a()->head->parent2 = nullptr;

    //A link may only stay pending while nothing lives at its path
    CheckedWorld pendingLink(nullOut, nullOut);
    pendingLink.engine.links.removeReference(1, 2, "/b.txt", 1);
    pendingLink.engine.links.addReference(1, 0, "/b.txt", 1);
    checkText(invariantResult(pendingLink.engine, detail), "link-graph", "checker: pending link to a live document");

    CheckedWorld binnedVertex(nullOut, nullOut);
    binnedVertex.console.executeLine("rm b.txt");
    checkText(invariantResult(binnedVertex.engine, detail), "all ok", "checker: rm leaves a valid world");
    binnedVertex.engine.links.addVertex(2);
    checkText(invariantResult(binnedVertex.engine, detail), "link-graph", "checker: vertex for a binned document");
    checkText(detail, "F2 has a vertex but is not live", "checker: binned vertex detail");

    CheckedWorld filter(nullOut, nullOut);
    filter.a()->head->filter = BloomFilter(commitBloomBits, commitBloomHashes);
    checkText(invariantResult(filter.engine, detail), "bloom-false-negative", "checker: empty head filter");

    CheckedWorld links(nullOut, nullOut);
    links.engine.links.addReference(1, 2, "/b.txt", 1);
    checkText(invariantResult(links.engine, detail), "link-graph", "checker: link count");
    checkText(detail, "a.txt -> /b.txt, edge 2 and pending 0, expected 1 in all", "checker: link count detail");

    CheckedWorld embeds(nullOut, nullOut);
    embeds.engine.embeds.removeReference(1, 2, "/b.txt", 1);
    checkText(invariantResult(embeds.engine, detail), "embed-graph", "checker: embed count");

    CheckedWorld blocked(nullOut, nullOut);
    const_cast<CountingBloomFilter&>(blocked.engine.blocklist.counters()).remove("spam");
    checkText(invariantResult(blocked.engine, detail), "blocklist", "checker: blocklist counter");
}

//The failure branches the first corruption tests do not reach
static void testCheckerMoreFailures() {
    std::ostream nullOut(nullptr);
    std::string detail;

    //The index of a.txt has three leaves under one root
    CheckedWorld shape(nullOut, nullOut);
    BPlusNode* root = shape.engine.index.rootNode();
    checkEqual(root->keyCount, 2, "checker: the index root has three children");
    BPlusNode* left = root->children[0];
    BPlusNode* middle = root->children[1];
    BPlusNode* right = root->children[2];
    check(left->isLeaf && middle->isLeaf && right->isLeaf && left->keyCount >= 2 && middle->keyCount >= 2 &&
          right->keyCount >= 2, "checker: three leaves with at least two keys");

    left->keys[0].swap(left->keys[1]);
    checkText(invariantResult(shape.engine, detail), "bplus-order", "checker: B+ keys out of order");
    left->keys[0].swap(left->keys[1]);
    checkText(invariantResult(shape.engine, detail), "all ok", "checker: B+ order put back");

    int leftKeys = left->keyCount;
    left->keyCount = 1;
    checkText(invariantResult(shape.engine, detail), "bplus-fill", "checker: B+ leaf too empty");
    left->keyCount = leftKeys;

    left->next = right;
    checkText(invariantResult(shape.engine, detail), "bplus-links", "checker: B+ leaf chain skips a leaf");
    left->next = middle;

    //The two right leaves go one level down, under a new node, so the leaves sit at two depths
    BPlusNode* lower = new BPlusNode();
    lower->isLeaf = false;
    lower->keyCount = 1;
    lower->keys = new std::string[defaultBplusOrder];
    lower->keys[0] = root->keys[1];
    lower->children = new BPlusNode*[defaultBplusOrder + 1]();
    lower->children[0] = middle;
    lower->children[1] = right;
    root->children[1] = lower;
    root->keyCount = 1;
    checkText(invariantResult(shape.engine, detail), "bplus-depth", "checker: B+ leaves at two depths");
    root->children[1] = middle;
    root->keyCount = 2;
    delete[] lower->keys;
    delete[] lower->children;
    delete lower;
    checkText(invariantResult(shape.engine, detail), "all ok", "checker: B+ shape put back");

    CheckedWorld ghostFile(nullOut, nullOut);
    ghostFile.engine.index.addPosting("apple", 99, 1);
    checkText(invariantResult(ghostFile.engine, detail), "bplus-posting", "checker: posting of a missing document");
    checkText(detail, "token apple, F99 L1, no such document", "checker: missing document detail");

    CheckedWorld ghostLine(nullOut, nullOut);
    ghostLine.engine.index.addPosting("apple", 1, 50);
    checkText(invariantResult(ghostLine.engine, detail), "bplus-posting", "checker: posting of a missing line");
    checkText(detail, "token apple, F1 L50, the line is not in the saved text", "checker: missing line detail");

    //Without its embed vertex b.txt is live but missing; a.txt's embed of it turns pending, which is allowed
    CheckedWorld noVertex(nullOut, nullOut);
    noVertex.engine.embeds.removeVertex(2, "/b.txt");
    checkText(invariantResult(noVertex.engine, detail), "embed-graph", "checker: live document without a vertex");
    checkText(detail, "F2 is live but has no vertex", "checker: no vertex detail");

    CheckedWorld mirror(nullOut, nullOut);
    const_cast<Vertex*>(mirror.engine.links.vertex(2))->in.get(0).count = 5;
    checkText(invariantResult(mirror.engine, detail), "link-graph", "checker: in-list does not mirror");
    checkText(detail, "a.txt -> F2, no matching in-list entry", "checker: mirror detail");

    CheckedWorld unknownEdge(nullOut, nullOut);
    unknownEdge.engine.links.addReference(1, 1, "/a.txt", 1);
    checkText(invariantResult(unknownEdge.engine, detail), "link-graph", "checker: edge no text mentions");
    checkText(detail, "a.txt, out list 2 and pending list 0, expected 1 and 0", "checker: unknown edge detail");

    CheckedWorld unknownPending(nullOut, nullOut);
    unknownPending.engine.links.addReference(1, 0, "/ghost.txt", 1);
    checkText(invariantResult(unknownPending.engine, detail), "link-graph", "checker: pending entry no text mentions");

    CheckedWorld totals(nullOut, nullOut);
    Edge extra;
    extra.other = 2;
    extra.count = 1;
    const_cast<Vertex*>(totals.engine.links.vertex(1))->in.push(extra);
    checkText(invariantResult(totals.engine, detail), "link-graph", "checker: extra in-list entry");
    checkText(detail, "out lists hold 1 in all, in lists 2", "checker: totals detail");

    CheckedWorld saturated(nullOut, nullOut);
    const_cast<CountingBloomFilter&>(saturated.engine.blocklist.counters()).setCounter(7, 16);
    checkText(invariantResult(saturated.engine, detail), "blocklist", "checker: counter above 15");
    checkText(detail, "counter 7 is 16", "checker: counter detail");
}

static void testCheckerEmbedsAndStop() {
    std::ostream nullOut(nullptr);
    std::string detail;

    //When b.txt comes back from the bin embedding a.txt, the embed of b.txt in a.txt stays pending (D38)
    Engine cycle(defaultBplusOrder, nullOut);
    Console cycleConsole(cycle, nullOut, nullOut, false);
    cycleConsole.executeLine("new a.txt");
    cycleConsole.executeLine("new b.txt");
    cycleConsole.executeLine("open b.txt");
    cycleConsole.executeLine("as bob add \"{{embed:a.txt}}\"");
    cycleConsole.executeLine("save");
    cycleConsole.executeLine("rm b.txt");
    cycleConsole.executeLine("open a.txt");
    cycleConsole.executeLine("as alice add \"{{embed:b.txt}}\"");
    cycleConsole.executeLine("save");
    cycleConsole.executeLine("restore 1");
    checkEqual(cycle.embeds.pendingCount(1, "/b.txt"), 1, "checker: D38 left the embed pending");
    checkText(invariantResult(cycle, detail), "all ok", "checker: a D38 pending embed is allowed");

    //One checker across a save: its cached snapshot of a.txt must be rebuilt when the head moves
    InvariantChecker reused;
    std::string reusedName;
    check(reused.checkAll(cycle, reusedName, detail), "checker: first run fills the cache");
    cycleConsole.executeLine("as alice add \"Second line.\"");
    cycleConsole.executeLine("save");
    check(reused.checkAll(cycle, reusedName, detail), "checker: cache rebuilt after a save");
    cycle.index.removePosting("second", 1, cycle.nextLineId - 1);
    check(!reused.checkAll(cycle, reusedName, detail) && reusedName == "bplus-posting",
          "checker: cached snapshot still sees the new line");
    cycle.index.addPosting("second", 1, cycle.nextLineId - 1);

    //An embed edge with a pending entry for the same path beside it: joinPending should have merged them
    Engine sideBySide(defaultBplusOrder, nullOut);
    Console sideConsole(sideBySide, nullOut, nullOut, false);
    sideConsole.executeLine("new a.txt");
    sideConsole.executeLine("new b.txt");
    sideConsole.executeLine("open a.txt");
    sideConsole.executeLine("as alice add \"{{embed:b.txt}}\"");
    sideConsole.executeLine("as alice add \"{{embed:b.txt}}\"");
    sideConsole.executeLine("save");
    sideBySide.embeds.removeReference(1, 2, "/b.txt", 1);
    sideBySide.embeds.addReference(1, 0, "/b.txt", 1);
    checkText(invariantResult(sideBySide, detail), "embed-graph", "checker: embed edge and pending side by side");
    checkText(detail, "a.txt -> /b.txt, edge 1 and pending 1, expected 2 in all", "checker: side by side detail");

    //Back to the D38 world: turn its pending embed into an edge, which closes the cycle
    cycle.embeds.removeReference(1, 0, "/b.txt", 1);
    cycle.embeds.addReference(1, 2, "/b.txt", 1);
    checkText(invariantResult(cycle, detail), "embed-cycle", "checker: embed cycle");
    checkText(detail, "a.txt -> b.txt -> a.txt", "checker: embed cycle detail");

    //D47: the failure goes to the tool stream, the console stops, and no summary follows
    TextCollector collected;
    std::ostream toolOut(&collected);
    CheckedWorld stop(nullOut, toolOut);
    stop.console.executeLine("check on");
    stop.console.executeLine("pwd");
    checkEqual(stop.console.checker.commandsChecked, 1, "checker: check on itself is not counted");
    stop.a()->text.find(1)->size = 5;
    stop.console.executeLine("pwd");
    checkText(collected.text, "INVARIANT FAILED: avl-size: a.txt, node L1, size 5, expected 1\n",
              "checker: failure line");
    check(stop.console.stopRequested && stop.console.exitRequested, "checker: a failure stops the program");
    stop.console.executeLine("pwd");
    checkEqual(stop.console.checker.commandsChecked, 2, "checker: nothing is checked after a failure");
    stop.console.finish();
    checkText(collected.text, "INVARIANT FAILED: avl-size: a.txt, node L1, size 5, expected 1\n",
              "checker: no summary after a failure");
    stop.a()->text.find(1)->size = 1;

    TextCollector summary;
    std::ostream summaryOut(&summary);
    CheckedWorld finish(nullOut, summaryOut);
    finish.console.executeLine("check on");
    finish.console.executeLine("show");
    finish.console.finish();
    checkText(summary.text, "invariants: all ok (checked after 1 command)\n", "checker: summary at the end");
}

//Replays a fuzz file on a fresh program with the checker on and returns everything it printed
static std::string replayFuzzFile(const char* path) {
    TextCollector collected;
    std::ostream out(&collected);
    {
        Engine engine(defaultBplusOrder, out);
        Console console(engine, out, out, true);
        console.executeLine("check on");
        console.executeLine(std::string("run ") + path);
        console.finish();
    }
    return collected.text;
}

static int countOf(const std::string& text, const std::string& part) {
    int count = 0;
    for (std::string::size_type at = text.find(part); at != std::string::npos; at = text.find(part, at + 1))
        count++;
    return count;
}

static void testFuzzer() {
    std::ostream nullOut(nullptr);

    //Seed 40 meets three merge conflicts in its first 400 commands
    TextCollector summary;
    std::ostream summaryOut(&summary);
    Fuzzer fuzzer(40);
    check(fuzzer.run(400, summaryOut, summaryOut), "fuzzer: 400 commands pass the checker");
    checkText(summary.text, "fuzz 40: 400 commands run, written to fuzz_40.txt\n"
              "invariants: all ok (checked after 400 commands)\n", "fuzzer: summary lines");

    //The file replays the same run: same output twice, the answers are read as answers, all ok with order 4
    std::string first = replayFuzzFile("fuzz_40.txt");
    std::string second = replayFuzzFile("fuzz_40.txt");
    check(first == second, "fuzzer: two replays print the same");
    checkEqual(countOf(first, "choose keep or take (or abort): "), 3, "fuzzer: the replay meets the three conflicts");
    checkEqual(countOf(first, "unknown command"), 0, "fuzzer: no answer is read as a command");
    checkEqual(countOf(first, "invariants: all ok (checked after 401 commands)"), 1,
               "fuzzer: the replay passes the checker (400 commands and the run line)");

    //Same seed, same file
    TextCollector again;
    std::ostream againOut(&again);
    Fuzzer repeat(40);
    repeat.run(400, againOut, againOut);
    check(replayFuzzFile("fuzz_40.txt") == first, "fuzzer: the same seed writes the same file");

    //Seed 106's 39th command embedded the open d1.txt in itself by name; it must never pick its own name
    TextCollector selfSummary;
    std::ostream selfOut(&selfSummary);
    Fuzzer selfEmbed(106);
    selfEmbed.run(39, selfOut, selfOut);
    std::string selfReplay = replayFuzzFile("fuzz_106.txt");
    checkEqual(countOf(selfReplay, "embed d0.txt"), 1, "fuzzer: the own name is replaced by d0.txt");
    checkEqual(countOf(selfReplay, "embed rejected"), 0, "fuzzer: no self-embed");

    //The console asks the override for merge answers instead of its input
    Engine world(defaultBplusOrder, nullOut);
    Console console(world, nullOut, nullOut, false);
    Document* notes = forkedAbc(console, world);
    console.executeLine("open other.txt");
    console.executeLine("as carol edit 1 \"A2.\"");
    console.executeLine("save");
    console.executeLine("open notes.txt");
    console.executeLine("as alice edit 1 \"A3.\"");
    console.executeLine("save");
    const char* take[] = {"take"};
    ScriptedAnswers answers(take, 1);
    console.answerOverride = &answers;
    console.executeLine("merge other.txt into notes.txt");
    checkEqual(answers.readCount(), 1, "fuzzer: the override answered the conflict");
    checkText(notes->text.find(1)->text, "A2.", "fuzzer: the override's take was applied");

    //The cached snapshot keeps the links of its head; a save must give the graph check the new link
    InvariantChecker reused;
    std::string name;
    std::string detail;
    check(reused.checkAll(world, name, detail), "fuzzer: checker passes after the merge");
    console.executeLine("as alice add \"See [[other.txt]].\"");
    console.executeLine("save");
    check(reused.checkAll(world, name, detail), "fuzzer: cached checker sees the new link after save");
    world.links.removeReference(1, 2, "/other.txt", 1);
    check(!reused.checkAll(world, name, detail) && name == "link-graph", "fuzzer: cached links still checked");
    world.links.addReference(1, 2, "/other.txt", 1);
}

//Collects output in a fixed array, so printing the allocation report allocates nothing itself
class FixedCollector : public std::streambuf {
public:
    char text[256];
    int length;

    FixedCollector() : length(0) {}

    std::string ending(int size) const {
        if (size > length)
            size = length;
        return std::string(text + length - size, size);
    }

protected:
    int_type overflow(int_type c) override {
        if (!traits_type::eq_int_type(c, traits_type::eof()) && length < 256)
            text[length++] = traits_type::to_char_type(c);
        return traits_type::not_eof(c);
    }
};

//Volatile, or -O2 leaves out a new and delete pair it can see whole and the tracker never counts it
static int* volatile leakedInts[2];

//Runs first, while nothing else is allocated: one and then two leaked ints must be reported
static void testTracker() {
    FixedCollector clean;
    FixedCollector one;
    FixedCollector two;
    std::ostream cleanOut(&clean);
    std::ostream oneOut(&one);
    std::ostream twoOut(&two);
    bool cleanResult = printAllocationReport(cleanOut);
    leakedInts[0] = new int(1);
    bool oneResult = printAllocationReport(oneOut);
    leakedInts[1] = new int(2);
    bool twoResult = printAllocationReport(twoOut);
    delete leakedInts[0];
    delete leakedInts[1];
    check(cleanResult && clean.ending(8) == " 0 live\n", "tracker: nothing live before the tests");
    check(!oneResult, "tracker: one live allocation is a leak");
    checkText(one.ending(32), " 1 live\nLEAK: 1 live allocation\n", "tracker: singular leak line");
    check(!twoResult, "tracker: two live allocations are a leak");
    checkText(two.ending(33), " 2 live\nLEAK: 2 live allocations\n", "tracker: plural leak line");
}

int main() {
    testTracker();
    testDynamicArray();
    testRingQueue();
    testStack();
    testHashing();
    testHashMap();
    testMinHeap();
    testSort();
    testTextUtils();
    testCommandLine();
    testLineTreeRotations();
    testLineTreeErase();
    testLineTreeEdgeCases();
    testLineTreeRandom();
    testOperations();
    testDocTextCopy();
    testBloomFilter();
    testCommitDag();
    testEditCommands();
    testCommonAncestor();
    testHistory();
    testMerge();
    testMergeConflicts();
    testBPlusTreeShapes();
    testBPlusTreePostings();
    testBPlusTreeRandom();
    testSearchIndex();
    testDocGraph();
    testEngineGraphs();
    testCountingBloom();
    testBlocklist();
    testEngineBlocklist();
    testCheckerCorruption();
    testCheckerMoreFailures();
    testCheckerEmbedsAndStop();
    testFuzzer();
    std::cout << "unit tests: " << passed << " passed, " << failed << " failed\n";
    bool clean = printAllocationReport(std::cout);
    return failed == 0 && clean ? 0 : 1;
}
