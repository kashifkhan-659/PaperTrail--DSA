# Architecture.md — PaperTrail

How the program is built: every file, every class, how data moves, and who owns what memory.
**PRD.md** says *what* the program must do. **Plan.md** says *when* each file is written. **Memory.md** holds the rules.
If this file and the code disagree, fix one of them in the same commit.

---

## 1. Big picture

One process, one thread, everything in memory. A `Console` reads command lines (keyboard or script), advances the
tick, and hands each command to a *command class*. Command classes check arguments, call into the `Engine` (the
world state), and print results. Every failure is a thrown `CommandError` that is caught once, in `Console`, and
printed as `error: <message>`.

```
 layer 7   main.cpp
 layer 6   Console  ── Fuzzer
 layer 5   FileCommands  EditCommands  HistoryCommands  QueryCommands  Merger  Similarity  Checker
 layer 4   Engine  (owns every structure below + counters + tick)
 layer 3   Explorer   Document   CommitDag
 layer 2   LineTree(+DocText)  Operation  Bloom  BPlusTree  DocGraph  Blocklist  CommandLine
 layer 1   DynamicArray  RingQueue  Stack  HashMap(+HashSet)  MinHeap  Sort        (templates, header-only)
 layer 0   Tracker  CommandError  Hashing  TextUtils
```

A file may include files from its own layer or lower layers only. The single exception is `Console` ↔ `Fuzzer`
(forward declarations in the headers, real includes in the .cpp files).

---

## 2. Directory layout and full file list

```
PaperTrail/
  CLAUDE.md  Memory.md  Plan.md  Architecture.md  PRD.md  HANDOFF.md
  Makefile  .gitignore  .gitattributes
  .claude/settings.json          no AI attribution on commits
  tools/commit-msg               git hook that strips AI trailers (copy into .git/hooks)
  src/                           all program code (below)
  tests/
    UnitTests.cpp                unit tests for foundations, LineTree, BPlusTree, Bloom
    run_tests.sh                 builds, runs every script, diffs against expected output
    scripts/<step>_<name>.txt    script files fed to ./papertrail
    expected/<step>_<name>.out   exact expected output for each script
  report/
    Report.md                    complexity justifications + false-positive experiment
```

The original spec PDF is **not** kept in the repo. PRD.md is the spec.

### 2.1 src/ files

Templates must be visible where they are used, so the seven template/struct-only modules are header-only. Every
other module is exactly one `.h` and one `.cpp`.

| # | File(s) | What lives there | Step |
|---|---------|------------------|------|
| 1 | `Tracker.h/.cpp` | global `operator new`/`delete` overrides (all forms), counters, `printAllocationReport` | 1 |
| 2 | `CommandError.h` | `struct CommandError { std::string message; }` (header-only) | 1 |
| 3 | `DynamicArray.h` | `DynamicArray<T>`, doubling growable array (header-only) | 1 |
| 4 | `RingQueue.h` | `RingQueue<T>`, growable indexable circular buffer (header-only) | 1 |
| 5 | `Stack.h` | `Stack<T>` built on `DynamicArray<T>` (header-only) | 1 |
| 6 | `HashMap.h` | `HashMap<K,V>` separate chaining + `HashSet<K>` (header-only) | 1 |
| 7 | `MinHeap.h` | `MinHeap<T>` bounded min-heap on `DynamicArray<T>` (header-only) | 1 |
| 8 | `Sort.h` | `stableSort<T>` merge sort with comparator + descending flag (header-only) | 1 |
| 9 | `Hashing.h/.cpp` | `intHash`, `fnv1a`, `djb2`, `bloomPosition`, `Lcg` random generator | 1 |
| 10 | `TextUtils.h/.cpp` | char classes, lowercase, tokenizer, name/author/number checks, padding, percent, plural, `expApprox` | 1 |
| 11 | `Explorer.h/.cpp` | `FsNode`, `BinItem`, `Explorer` (N-ary tree, path table, cwd, bin, breadcrumb) | 2 |
| 12 | `Document.h/.cpp` | `Document` (stub in step 2; text, staging and head commit in 3b) | 2 |
| 13 | `Engine.h/.cpp` | world state, counters, tick, shared model operations | 2 (grows) |
| 14 | `Console.h/.cpp` | dispatch, scripts, prompt, ticks, answers, checker hook | 2 |
| 14b | `CommandLine.h/.cpp` | `CommandLine`, `parseCommandLine`, skipped-line test, `\r` strip, shared usage checks (`requireWords`, `numberArgument`) | 2 |
| 15 | `FileCommands.h/.cpp` | `pwd cd ls mkdir new open star unstar props rm bin restore emptybin` | 2 |
| 16 | `main.cpp` | entry point, allocation report, exit status | 2 |
| 17 | `Operation.h/.cpp` | `OpType`, `Op`, op builders, `inverseOf`, `describeOp` | 3a |
| 18 | `LineTree.h/.cpp` | `LineNode`, `LineTree` (order-statistic AVL), `DocText` (tree + LineID map) | 3a |
| 19 | `EditCommands.h/.cpp` | `as … add/insert/edit/delete/embed`, `show`, `authors`, `save`, `discard` | 3b (embed 5c) |
| 20 | `Bloom.h/.cpp` | `BloomFilter` (3b), `CountingBloomFilter` (6a) | 3b / 6a |
| 21 | `CommitDag.h/.cpp` | `Commit`, `CommitDag` (create, ref counts, cascade free, stamping, LCA) | 3b (LCA 3c) |
| 22 | `HistoryCommands.h/.cpp` | `log view fork common merge` | 3c (merge 4a) |
| 23 | `Merger.h/.cpp` | `AnswerSource` interface, `Merger` (replay table, conflicts, merge commit) | 4a / 4b |
| 24 | `BPlusTree.h/.cpp` | `Posting`, `BPlusNode`, `BPlusTree` (insert, delete, prefix scan, purge, check) | 5a |
| 25 | `QueryCommands.h/.cpp` | `search` (5b), `backlinks related broken orphans` (5c), `similar block unblock blocked fptest` (6a) | 5b–6a |
| 26 | `DocGraph.h/.cpp` | `Edge`, `PendingRef`, `Vertex`, `DocGraph`, `scanLinks`, `scanEmbeds` | 5c |
| 27 | `Blocklist.h/.cpp` | `Blocklist` (counting filter + exact set + avoided counter) | 6a |
| 28 | `Similarity.h/.cpp` | `Similarity` (shingles, filters, containment, top-k report) | 6a |
| 29 | `Checker.h/.cpp` | `InvariantChecker` (+ saved-text snapshot cache) | 6b |
| 30 | `Fuzzer.h/.cpp` | `Fuzzer` (seeded generator, command generation, fuzz file) | 6c |

Totals: 23 `.h/.cpp` pairs, 7 header-only files, `main.cpp`.

### 2.2 Other files

| File | Purpose | Step |
|------|---------|------|
| `Makefile` | targets `papertrail`, `unit`, `strict` (adds `-Werror`), `test`, `clean`, `submission` (6d: source, tests and report into `submission/`) (variable names lowercase) | 1 |
| `.gitignore` | `papertrail`, `unit_tests`, `*.o`, `*.exe`, `fuzz_*.txt`, `tests/out/`, `build/`, `submission/` | 1 |
| `.gitattributes` | `* text=auto eol=lf`, so Windows clones keep LF (a CRLF `run_tests.sh` breaks `sh`) | 1 |
| `tests/UnitTests.cpp` | grows each step; its own `main`; prints `unit tests: N passed, 0 failed` | 1+ |
| `tests/run_tests.sh` | build, unit tests, every script, diff, PASS/FAIL summary | 1 |
| `report/Report.md` | final report | 6d |

---

## 3. Build and test

```
g++ -std=c++17 -Wall -Wextra -pedantic -O2 -o papertrail src/*.cpp
g++ -std=c++17 -Wall -Wextra -pedantic -O2 -o unit_tests tests/UnitTests.cpp <every src/*.cpp except main.cpp>
```

- During development add `-Werror` (Makefile target `strict`) so a warning breaks the build. The submission must have
  zero warnings with the plain flags too.
- The Makefile compiles each file into `build/` (with `-MMD` dependency files) and links from there. On Windows
  (`OS=Windows_NT`) it also links with `-static`: with MSYS2's dynamic `libstdc++-6.dll`, allocations made inside the DLL
  skip our `operator new` (the tracker would report wrong counts) and the exe does not start outside MSYS2.
- `tests/run_tests.sh`:
  1. `make papertrail unit`, stop on failure.
  2. run `./unit_tests`.
  3. for each `tests/scripts/*.txt`: `./papertrail <script> > tests/out/<name>.out`, normalise the allocation line
     (`allocations: <a> made, <b> freed, 0 live` → `allocations: N made, N freed, 0 live`; anything other than
     `0 live` is left alone so leaks still fail), `diff` against `tests/expected/<name>.out`.
  4. print one line per script and `scripts: P passed, F failed`. Exit status non-zero if anything failed.
- Expected files are written by hand from PRD.md (they include the `staged …` lines the spec transcripts leave out).

---

## 4. Module specifications

Signatures below are the intended public API. Private helpers are up to the implementer. All names follow Memory.md
(camelCase, no ALL CAPS, lowercase header guards). Every class that owns heap memory implements or deletes its copy
constructor and copy assignment (rule of three).

### 4.1 Tracker (layer 0)

- Overrides: `operator new(std::size_t)`, `operator new[](std::size_t)`, the `std::nothrow_t` versions of both,
  `operator delete(void*)`, `operator delete[](void*)`, sized versions `(void*, std::size_t)` of both, and the
  `std::nothrow_t` delete versions. Allocation uses `std::malloc` (throws `std::bad_alloc` on failure), deallocation
  `std::free`. `<new>` and `<cstdlib>` are included **only here**.
- Counters: `unsigned long long made, freed` (zero-initialised globals). `delete nullptr` does not count.
- `bool printAllocationReport(std::ostream& out)` prints `allocations: X made, Y freed, Z live` and, if `Z > 0`,
  `LEAK: Z live allocations` (singular for 1, D62); returns false on a leak.
- Report happens in `main` after every program object has been destroyed (see 4.14).

### 4.2 CommandError (layer 0, header-only)

```cpp
struct CommandError {
    std::string message;
    CommandError(const std::string& text) : message(text) {}
};
```
Thrown anywhere a command fails. Caught only in `Console::executeLine`, printed as `error: ` + message (a message may
contain `\n  a.txt -> b.txt` for the cycle line). Throw **before** the first change to state.

### 4.3 Hashing (layer 0)

| Function | Definition |
|----------|------------|
| `unsigned long long intHash(unsigned long long id)` | `(id * 2654435761) mod 2^32` (unsigned wrap is fine; mask with `0xFFFFFFFF`) |
| `unsigned long long fnv1a(const std::string& s)` | start `2166136261`; per byte (as `unsigned char`): `h ^= byte; h = (h * 16777619) & 0xFFFFFFFF` |
| `unsigned long long djb2(const std::string& s)` | start `5381`; per byte: `h = (h * 33 + byte) & 0xFFFFFFFF` (team decision: 32-bit, so every platform agrees) |
| `unsigned long long bloomPosition(h1, h2, int i, unsigned long long m)` | `(h1 + i * h2) % m` in 64-bit; callers pass `h1 = fnv1a(x)`, `h2 = djb2(x) \| 1` |
| `class Lcg` | `state = (state * 1103515245 + 12345) % 2147483648`; `next()` advances and returns state; `below(n)` = `next() % n` |

### 4.4 TextUtils (layer 0)

- `bool isLetterOrDigit(char c)` — only `A–Z`, `a–z`, `0–9` (no `<cctype>`; anything else, including bytes ≥ 128, is a separator).
- `char toLowerAscii(char c)`, `std::string toLowerString(const std::string&)`.
- `void tokenize(const std::string& line, DynamicArray<std::string>& out)` — PRD §2.2 rules, repeats kept; appends to
  `out` (so a whole document's tokens can be collected line by line).
- `void distinctTokens(const std::string& line, DynamicArray<std::string>& out)` — first-appearance order, no repeats
  within this line; appends to `out`.
- `int compareIgnoreCase(const std::string& a, const std::string& b)` — returns <0, 0, >0.
- `bool isValidName(const std::string&)` — 1–32 chars of letters, digits, `.`, `_`, `-`; `.` and `..` are invalid.
- `bool isValidAuthor(const std::string&)` — 1–16 letters or digits.
- `bool isWordToken(const std::string&)` — 1+ letters/digits only (search word, blocked word).
- `bool parseCount(const std::string&, long long& value)` — digits only, no sign, fits in 9 digits; false otherwise.
- `std::string extensionOf(const std::string& name)` — text after the last dot, `""` if none.
- `std::string padRight(const std::string&, int width)` — pads with spaces; if already ≥ width, appends one space.
- `std::string padLeft(const std::string&, int width)`.
- `std::string plural(long long count, const std::string& word)` — `"1 line"`, `"2 lines"`, `"0 documents"`.
- `int roundPercent(long long num, long long den)` — whole percent, halves up: `(200 * num + den) / (2 * den)`.
- `std::string formatHundredths(long long hundredths)` — `91` → `"0.91"`, `1234` → `"12.34"`.
- `double expApprox(double x)` — own `e^x` (range-halve until |x| < 0.5, Taylor series ~20 terms, square back). No `<cmath>`.
- `double powInt(double base, int exponent)`.

### 4.5 DynamicArray<T> (layer 1)

Members: `T* items; int count; int allocated` (start 4; `capacity()` returns it). API: `push`, `pop`, `get(i)` (returns `T&`, plus a
const overload), `set(i, v)`, `size`, `capacity`, `back`, `insertAt(i, v)`, `removeAt(i)` (shifts, keeps order),
`clear` (size 0, keeps buffer), deep copy constructor and assignment. Growth: allocate `2 × capacity`, copy, free old.
`push` is O(1) amortised.

### 4.6 RingQueue<T> (layer 1)

Members: `T* slots; int head; int count; int allocated` (start 4). API: `push` (back), `pop` (front, returns item),
`front`, `get(i)` (i-th from the front = `slots[(head + i) % allocated]`), `size`, `clear` (frees the buffer, back to capacity 4), deep copy (capacity 4, doubled until the items fit). When full, allocate
`2 × allocated`, copy in front-to-back order, `head = 0`. Never overwrites. Commits and staging use `push`/`get`; BFS
uses `push`/`pop`. Test-only accessors: `capacity`, `headIndex`, `slotAt(i)` (raw slot).

### 4.7 Stack<T> (layer 1)

Wraps a `DynamicArray<T>`: `push`, `pop` (returns item), `top`, `isEmpty`, `size`, `clear`.

### 4.8 HashMap<K,V> and HashSet<K> (layer 1)

- Chaining: `struct Entry { K key; V value; Entry* next; }`; `Entry** buckets; int bucketTotal` (start 8); `int count`.
  Copying is deleted (nothing needs it yet); `swapWith(other)` swaps the contents in O(1) (used by `DocText::swapWith`).
  Test-only accessors: `bucketCount()`, `chainKeys(bucket, out)`.
- `hashKey` overloads: `unsigned long long` → `intHash`, `std::string` → `fnv1a`. Bucket = `hash % bucketCount`.
- `put(key, value)` inserts at the **end** of its chain (or overwrites). After an insert, if `count / bucketCount > 0.75`
  — computed as `4 * count > 3 * bucketCount` (no floats) — double the buckets and reinsert every entry, walking old
  buckets 0..n−1 and each chain front to back, appending at chain ends.
- `V* find(const K& key)` (nullptr if absent), `bool contains`, `bool remove`, `int size`, `clear`,
  `void collectKeys(DynamicArray<K>& out)` (bucket order — never print in this order, sort first or iterate by ID).
- `HashSet<K>`: wraps `HashMap<K, char>`; `add` (returns false if present), `contains`, `remove`, `size`, `collect`.
- Users: FileID→Document*, CommitID→Commit*, path→FsNode*, LineID→LineNode*, FileID→Vertex*, shingle sets, blocked
  words, merge touched set and remembered answers, checker cache.

### 4.9 MinHeap<T> (layer 1)

Bounded by `limit` (k). Storage `DynamicArray<T>`. Needs `bool lessThan(const T& a, const T& b)` supplied as a function
pointer. `offer(item)`: if size < limit, push and sift up; else if `lessThan(root, item)` strictly, replace the root and
sift down; else drop. `pop()` removes the minimum. `size`, `top`; test-only `at(i)` (the array behind the heap).

### 4.10 Sort (layer 1)

`template <typename T> void stableSort(DynamicArray<T>& items, int (*compare)(const T&, const T&), bool descending)` —
top-down merge sort with a temporary buffer. Descending uses `-compare(a, b)` (reverses the comparison, not the list).
Merge takes from the left run when `cmp(left, right) <= 0`, so equal items keep their order.

### 4.11 Operation (layer 2)

```cpp
enum class OpType { insertLine, deleteLine, editLine };

struct Op {
    OpType type;
    unsigned long long lineId;
    unsigned long long anchorId;   //InsertLine: anchor, DeleteLine: prevLineID, 0 means none or top
    std::string oldText;           //DeleteLine, EditLine
    std::string newText;           //InsertLine, EditLine
    std::string oldAuthor;         //DeleteLine, EditLine
    std::string author;            //Who made it (also kept on DeleteLine, only used by log)
};
```
Functions: `makeInsert`, `makeDelete`, `makeEdit`, `Op inverseOf(const Op&)` (insert↔delete using anchor/prev, edit
swaps old/new and authors), `std::string opTypeName(OpType)` → `InsertLine` …, `std::string describeOp(const Op&)` →
`InsertLine(L4)`.

### 4.12 LineTree and DocText (layer 2)

```cpp
struct LineNode {
    unsigned long long lineId;
    std::string text;
    std::string author;
    LineNode* left;
    LineNode* right;
    LineNode* parent;
    int height;   //Leaf = 1
    int size;     //Nodes in this subtree
};
```
`LineTree` (order-statistic AVL, in-order = line order):
- `LineNode* insertAfter(LineNode* anchor, id, text, author)` — anchor `nullptr` = new first line. No right child →
  becomes anchor's right child; otherwise left child of the leftmost node of anchor's right subtree. For the top: left
  child of the current first node (or root if empty). Then walk to the root: update height and size at every ancestor,
  rotate where |balance| > 1.
- `void erase(LineNode* node)` — **relinks nodes, never copies data between nodes** (DocText's map holds node
  pointers). Two children: the in-order successor is unlinked from its spot and put in `node`'s place. Rebalance from
  the lowest changed node up to the root; sizes drop on every ancestor.
- `rotateLeft/rotateRight` update height, size and parent pointers of the three nodes involved and the parent's child
  link. Double rotations are two single rotations.
- `select(k)` (1-based, `nullptr` out of range) and `rank(node)` exactly as PRD §5.3.1. `first`, `last`,
  `static next(node)` / `static previous(node)` (successor / predecessor via parent pointers), `size`, `rootNode`
  (for checks), `copyFrom` (same shape, recursion is fine — height ≤ ~1.44 log N), `clear`, `swapWith`. `erase`
  frees the node; the tree owns all its nodes.

`DocText` = `LineTree tree` + `HashMap<unsigned long long, LineNode*> lines`:
`find(id)`, `insertLine(id, anchorId, text, author)` (anchor 0 = top), `eraseLine(id)`, `editLine(id, text, author)`,
`applyOp(op)`, `applyInverse(op)`, `lineCount`, `lineNumberOf(id)` (0 if absent), `nodeAt(n)`, `first`, `last`,
`copyFrom`, `swapWith`, `clear`, read-only `lineTree()` and `lineMap()` (checker). A non-zero anchor must be in the
text and the new LineID must not be there yet (callers validate); erase/edit of a missing LineID does nothing.
Used by documents, `view` snapshots, the merge working copy and checker snapshots.

### 4.13 Bloom (layer 2)

- `BloomFilter(bits m, hashes k)`: `unsigned char* bytes` (m/8 rounded up); `add`, `mightContain`, `orWith(other)`,
  deep copy. Positions via `bloomPosition(fnv1a(x), djb2(x) | 1, i, m)` for i = 0..k−1. Read-only `bitAt`, `bitCount`,
  `hashCount`, `setBitCount` (tests and checker).
- Constants: `commitBloomBits = 32768` (4 KB), `commitBloomHashes = 3`.
- `CountingBloomFilter(counters m, hashes k)`: `unsigned char* counters`; `add` (saturate at 15), `remove` (skip
  counters at 15 and at 0), `mightContain` (all k > 0), `saturatedCount`, `counterAt(i)`, `size`, `hashCount`.
  Defaults `blocklistCounters = 1024`, `blocklistHashes = 3`.

### 4.14 main.cpp (layer 7)

```cpp
int main(int argc, char* argv[]) {
    int status = runPaperTrail(argc, argv);
    if (!printAllocationReport(std::cout))
        status = 1;
    return status;
}
```
`runPaperTrail` builds `Engine` and `Console` as locals, runs the script (`argv[1]`) or the interactive loop, prints the
invariant summary if the checker is on, and returns 0 (1 after an invariant failure). Its locals die before the
report. More than one argument prints `usage: papertrail [script]`.

### 4.15 Explorer (layer 3)

```cpp
struct FsNode {
    std::string name;
    bool isFolder;
    FsNode* parent;
    DynamicArray<FsNode*> children;   //Creation order, restored items go to the end
    unsigned long long fileId;        //0 for folders
};

struct BinItem {
    int number;                        //Never reused
    FsNode* node;
    std::string originalParentPath;    //Path, not pointer: the parent may be freed by emptybin
    std::string originalName;
};
```
`Explorer` members: `FsNode* root` (name `root`, path `/`), `FsNode* binNode` (hidden Recycle Bin, not in the path
table), `FsNode* cwd`, `HashMap<std::string, FsNode*> pathTable` (live nodes only, key = absolute path, `/` = root),
`DynamicArray<BinItem> binItems`, `int nextBinNumber`.

API: `resolve(path)` (absolute or relative, `..` = parent, empty segments ignored, `..` above root throws
`already at the root`, missing → nullptr), `childNamed(folder, name)`, `absolutePath(node)`, `addFolder`, `addFile`,
`moveToBin(node)` (detach, attach under binNode, remove every subtree path from the table, record BinItem),
`restoreFromBin(index, …)` (choose parent, unique name with `_restored` before the extension, attach at end, re-add
paths), `collectFiles(node, out)` (DFS in creation order), `isAncestorOrSelf(a, b)`, `freeSubtree(node)`,
`breadcrumb(docName)` (W = 40 rule, §8.1).

### 4.16 Document (layer 3)

```cpp
class Document {
public:
    unsigned long long fileId;
    FsNode* node;            //Name and folder come from here
    DocText text;            //Working text (step 3b)
    RingQueue<Op> staged;    //Staging queue (step 3b)
    Commit* head;            //Step 3b
    bool starred;
    long long lastModified;  //Tick of last save or merge, or of creation
    bool inBin;
    std::string name() const;
    int lineCount() const;
    long long sizeBytes() const;   //Sum of line lengths + one per line
};
```

### 4.17 CommitDag (layer 3)

```cpp
struct Commit {
    unsigned long long id;
    Commit* parent1;
    Commit* parent2;          //Only merge commits
    long long tick;
    int depth;                //Root 0, else 1 + larger parent depth
    RingQueue<Op> ops;        //Immutable after creation, read with get(i)
    BloomFilter filter;
    int refCount;             //Child commits + document heads
    unsigned int stampA;      //Per-traversal stamps for LCA
    unsigned int stampB;
};
```
`CommitDag`: `HashMap<unsigned long long, Commit*> commits`, `nextCommitId` (1), `unsigned int traversal`.
- `createRoot(tick)`, `createCommit(parent, ops, tick)` (filter = copy of parent's + tokens of every InsertLine text and
  EditLine new text), `createMerge(p1, p2, ops, tick)` (filter = p1 OR p2 + tokens of applied ops). New commits start at
  `refCount 0`; each parent gets `+1`.
- `addRef(c)`, `release(c)` — at 0: remove from map, delete, release both parents; done with an explicit `Stack`, not
  recursion.
- `stampAncestors(head, side, visited)` — iterative DFS through both parents; marks `stampA`/`stampB` with a fresh
  traversal number (no clearing needed) and collects visited commits.
- `lowestCommonAncestor(a, b, aheadA, aheadB)` — stamp both, deepest commit stamped by both, ties → lowest id; fills
  the "ahead" lists (stamped by one side only). Returns nullptr if none.
- `isAncestor(x, head)` (x reachable from head, or equal).
- `find(id)`, `commitCount()` (tests and checker). `~CommitDag` frees whatever is left.
- Engine helper `setHead(doc, commit)`: `addRef(new)`, then `release(old)` — the only way a head changes.

### 4.18 BPlusTree (layer 2)

```cpp
struct Posting { unsigned long long fileId; unsigned long long lineId; };

struct BPlusNode {
    bool isLeaf;
    int keyCount;
    std::string* keys;                  //Capacity order (one spare slot for overflow before a split)
    BPlusNode** children;               //Internal: capacity order + 1
    DynamicArray<Posting>** postings;   //Leaf: one sorted list per key
    BPlusNode* next;                    //Leaf link, left to right
};
```
- Order m from the constructor; constants `defaultBplusOrder = 4`, `fuzzBplusOrder = 3` (both compile-time, m ≥ 3).
- Limits: internal ≤ m children, ≥ ⌈m/2⌉ (root ≥ 2); leaf ≤ m−1 keys, ≥ ⌈(m−1)/2⌉ (root leaf may be empty).
- `addPosting(token, fileId, lineId)`: descend, insert key (new list) or insert the posting in order (no duplicates).
  Leaf overflow: left keeps ⌊count/2⌋, right gets the rest, first key of the right leaf is **copied** up, leaf links
  fixed. Internal overflow: the middle key (index count/2) **moves** up. Root split grows the height.
- `removePosting(token, fileId, lineId)`: remove from the list; empty list → remove the key. Leaf underflow, in this
  order: borrow from left sibling, borrow from right sibling, merge with left, merge with right; parent separator
  updated/removed; internal underflow repaired the same way (rotate through the parent / merge pulling the separator
  down); a root with one child is replaced by it. After removing a leaf's first key, the separator in the nearest
  ancestor where the path is not the leftmost child is set to the leaf's new first key (no stale keys).
  Recursion over the height is fine (height is tiny).
- Invariant kept at all times: every separator `keys[i]` of an internal node equals the smallest key in `children[i+1]`.
- `find(token)` → list or nullptr. `prefixScan(prefix, out)`: descend to the first key ≥ prefix, walk leaf links while
  keys start with prefix, merge the lists, sort by (FileID, LineID) with `stableSort`, drop duplicates.
- `purgeFiles(const HashSet<unsigned long long>& ids)`: one scan along leaf links removing those postings, collect
  emptied keys, then remove those keys.
- `bool check(name, detail)` (structure: order, fill, depth, links, separator, and each list sorted, non-empty and
  duplicate-free as `bplus-posting`) and `rootNode()` (6b: the checker walks the leaf chain from it, tests corrupt a
  separator through it). `dump()` for tests.
- Stale separators (5a): borrow and merge never read a separator's old value, so after a key is removed and the tree
  repaired, one pass down that key's search path replaces the (at most one) separator still equal to it by the
  smallest key on its right.

### 4.19 DocGraph (layer 2)

One class, two instances in Engine: `links` and `embeds`.
```cpp
struct Edge { unsigned long long other; int count; };
struct PendingRef { std::string path; int count; };    //Unresolved, absolute path
struct Vertex {
    unsigned long long fileId;
    DynamicArray<Edge> out;          //Order of first creation
    DynamicArray<Edge> in;           //Mirror of out
    DynamicArray<PendingRef> unresolved;
};
```
- `HashMap<unsigned long long, Vertex*> vertices` — live documents only.
- `addVertex(id)`, `removeVertex(id, pathOfRemoved)` (drop its out edges from neighbours' `in`; turn each incoming
  edge into a PendingRef `(pathOfRemoved, count)` at its source; delete the vertex).
- `addReference(src, target, path, count)` — `target` 0 means unresolved → PendingRef by path; else edge count += count
  (new edges at the end of both lists).
- `removeReference(src, target, path, count)` — decrement the edge if `target` resolves and the edge exists, otherwise
  the PendingRef with that path; count 0 → remove the entry, keeping the order of the rest.
- `resolvePending(path, target, checkCycles)` — scan every vertex's unresolved list in FileID order; matching entries
  become edges; in the embed graph each conversion is skipped (left pending) if it would create a cycle.
- `wouldCreateCycle(u, v, cyclePath)` — `u == v`, or iterative DFS from v along `out` with a `Stack`, parent map, looking
  for u; on success `cyclePath` = v … u (printed as `v -> … -> u -> v`).
- `bfs(start, maxDepth, order, distance)` with `RingQueue`, neighbours in `out` order, start excluded.
- Free functions: `scanLinks(text, targets)`, `scanEmbeds(text, targets)` — PRD §5.8 parsing; repeats kept.
  `isLinkTarget(text)` (valid name or absolute path) is shared with `as … embed` (D57).
- `vertex(id)` gives read access for the query commands and the `show` status line; `highestId` (largest id ever
  added) bounds the FileID-order scans, since the graph does not know `nextFileId`.
- Engine helpers (5c): `linkPath(doc, target)` (absolute path from the document's folder), `liveDocumentAt(path)`,
  `addTextReferences(doc)` (fork, restore), `resolveReferencesTo(doc)` (new, fork, restore), `embedCycle(doc, target,
  text)` (the embed command and `findEmbedCycle`).

### 4.20 Blocklist (layer 2)

`CountingBloomFilter filter` (1024, 3), `HashSet<std::string> words`, `long long avoidedLookups`.
`block(word)`, `unblock(word)` (throw the PRD errors, return the lowercased word), `isBlocked(token, countAvoided)` —
if any counter is 0 → false and (if `countAvoided`) `avoidedLookups++`; else the exact set decides. Only edit warnings
pass `countAvoided = true`; `show`'s blocked count and the checker pass false. `sortedWords(out)` uses `stableSort`.
Read-only `avoidedLookups()` and `counters()` (the filter, for tests and the checker).

### 4.21 Engine (layer 4)

The world. Members are public (command classes are its controllers). Each member is added in the step that first
needs it (e.g. `index` in 5b, `links`/`embeds` in 5c, `blocklist` in 6a).
```cpp
class Engine {
public:
    Engine(int bplusOrder, std::ostream& output);
    ~Engine();                        //Frees everything: documents, nodes, commits (via heads), index, graphs

    std::ostream& out;
    Explorer explorer;
    CommitDag dag;
    BPlusTree index;
    DocGraph links;
    DocGraph embeds;
    Blocklist blocklist;
    HashMap<unsigned long long, Document*> documents;   //Live and binned
    int documentCount;                //Live + binned (limit 50)
    unsigned long long nextFileId;    //1
    unsigned long long nextLineId;    //1
    long long tick;                   //now()
    Document* current;                //Open document or nullptr
};
```
Shared operations (grouped by the step that adds them):

| Group | Functions |
|-------|-----------|
| time/lookup (2) | `now()`, `advanceTick()`, `requireOpenDocument()`, `resolveDocument(path)` (throws `does not exist` / `is a folder, not a document`), `documentOf(node)`, `pathOf(doc)`, `displayName(doc)`, `displayPath(path)` (name if its folder is cwd, else absolute path), `forEachDocumentInIdOrder` style loops (`for id = 1 .. nextFileId-1`) |
| lifecycle (2→3b→3c→5) | `createDocument(folder, name)` (FileID, node, root commit, lastModified, graph vertex + `resolvePending`), `forkDocument(src, name)` (deep copy text, same head, postings, graph scan + resolve), `moveToBin(node)` (close if open, detach graphs), `restoreFromBin(n)` (reattach, graph rescan + resolve), `emptyBin()` (purge postings in one scan, release heads, free documents and nodes) |
| editing (3b) | `takeLineId()`, `warnBlocked(doc, node)` (no-op until 6a), `blockedLineCount(doc)` (0 until 6a) |
| saving (3b) | `setHead(doc, commit)`, `replaySavedText(head, DocText& out)` (first-parent chain on a Stack, replay oldest-first), `updateDerived(doc, ops)` → `indexOp` (5b) + `graphOp` (5c) per op |
| embeds (5c) | `findEmbedCycle(doc, ops, cycleText)` — dry run: replay the ops on each target's edge and pending counts (D78), add every edge that would be new tentatively one at a time with `wouldCreateCycle`, then remove all tentative edges; true + cycle text on failure |

### 4.22 Command classes (layer 5)

Each holds `Engine& engine` and has one method per command taking `const CommandLine& cmd` (see 4.24). Each method:
check arguments (throw `usage: …`), validate everything (throw), mutate, print. Usage strings live next to each command.

| Class | Commands |
|-------|----------|
| `FileCommands` | `pwd cd ls mkdir new open star unstar props rm bin restore emptybin` |
| `EditCommands` | `as <author> add/insert/edit/delete/embed`, `show`, `authors`, `save`, `discard` |
| `HistoryCommands` | `log view fork common merge` (merge builds a `Merger`) |
| `QueryCommands` | `search backlinks related broken orphans similar block unblock blocked fptest` |

### 4.23 Merger (layer 5)

```cpp
class AnswerSource {
public:
    virtual ~AnswerSource() {}
    virtual bool readAnswer(std::string& answer) = 0;   //False when input has ended
};
```
`Merger(Engine&, AnswerSource&)`, `void run(Document* incoming, Document* target)`. Internals:
`struct TouchInfo { bool edited; bool deleted; unsigned long long deletePrev; }` in a `HashMap` keyed by LineID;
remembered answers in `HashMap<unsigned long long, bool>` (true = take); working copy `DocText`; applied ops `RingQueue<Op>`;
counters applied/skipped/kept/noted. Algorithm in §5.3.

### 4.24 Console (layer 6) and CommandLine (layer 2)

The command classes (layer 5) take a `CommandLine`, so the struct and the parser live in `CommandLine.h/.cpp` (layer
2), not in Console. `requireWords(cmd, fewest, most, usage)` throws `usage: …` for a wrong word count or any quote;
`numberArgument` throws it for a non-number.

```cpp
struct CommandLine {
    DynamicArray<std::string> words;   //Split on spaces, up to the first double quote
    bool hasText;                      //A quoted string was found and closed
    bool badQuote;                     //A quote was opened and never closed
    bool trailing;                     //Something after the closing quote
    std::string text;                  //Unescaped (\" -> ")
};
```
`Console : public AnswerSource` — `Console(Engine&, std::ostream& out, std::ostream& toolOut, bool echo)`.
- `runInteractive()` (prompt, `getline`, EOF = exit), `runScript(path)` (skip blank and `#` lines, echo
  `prompt + line`, nested `run` limited to depth 16), `executeLine(line)` (strip `\r`, tick, parse, dispatch, catch
  `CommandError`, run the checker if on), `readAnswer` (next non-blank, non-`#` line from the current input; echoed
  after the prompt in script mode; false at EOF), `finish()` (checker summary).
- Members: `InvariantChecker checker`, `AnswerSource* answerOverride` (set by the fuzzer), `bool exitRequested`,
  `bool stopRequested`, `std::istream* input` (the keyboard or the innermost script; `runScript` saves and restores it),
  the four command objects.
- `check`, `fuzz`, `run`, `exit` are handled here.

### 4.25 Similarity, Checker, Fuzzer

- `Similarity::run(engine, k, threshold)` — §5.6.
- `InvariantChecker` — `bool enabled`, `long long commandsChecked`, `bool checkAll(const Engine&, name, detail)`,
  `clearCache()`; cache `HashMap<unsigned long long, Snapshot*>` with `struct Snapshot { unsigned long long headId;
  DocText text; tokenLines, tokens, links, embeds; }` keyed by FileID: each line's distinct tokens and the link and
  embed targets as written are worked out once per head, so a check does not tokenize unchanged text again. §7.
- `Fuzzer : public AnswerSource` — §7.2.

---

## 5. Main flows

### 5.1 One command line

```
Console::executeLine(raw)
  strip '\r' -> engine.advanceTick() -> parse into CommandLine
  try   dispatch on words[0] (unknown word -> CommandError "unknown command \"w\"")
  catch CommandError e -> out << "error: " << e.message << "\n"
  if checker.enabled and command is not "check": checker.commandsChecked++; checkAll; on failure
        toolOut << "INVARIANT FAILED: " << name << ": " << detail; stopRequested = true
```
Script runner: blank or `#` lines are skipped before `executeLine` (no echo, no tick). Echo happens before execution.

### 5.2 Edit → save → discard

- `as … add/insert/edit/delete`: validate, build the Op (line number → LineID via `select`), `doc.text.applyOp`,
  `doc.staged.push(op)`, print `staged <Op>(L#)`, then `warnBlocked`.
- `save`: nothing staged → `nothing to save`. Else: `findEmbedCycle` (5c; failure throws, doc stays staged) →
  `dag.createCommit(head, staged, now)` → `setHead` → `updateDerived(doc, commit->ops)` → `lastModified = now` →
  `staged.clear()` → `saved cN (k ops)`.
- `discard`: nothing staged → `nothing to discard`. Else apply `inverseOf` for i = size−1 … 0, clear, print.

### 5.3 Merge (Merger::run)

1. Refusals in order: same document → staged changes (target, then incoming) → no common ancestor → incoming head is
   an ancestor of target head → `already up to date`.
2. Stamp ancestors of the target head; walk the incoming first-parent chain until a stamped commit, pushing each on a
   `Stack` (pops oldest-first).
3. Stamp ancestors of the incoming head; walk the target first-parent chain until a stamped commit; record
   Edit/Delete LineIDs in the touched map (`deletePrev` from the newest DeleteLine of that line).
4. `working.copyFrom(target->text)`. Replay every op of every popped commit with `ops.get(i)` using the decision
   procedure in PRD §5.6.3. Conflicts: if an answer is remembered for the line, use it; else print the conflict block
   and loop on `answers.readAnswer` (`keep`/`take`/`abort`, else `choose keep, take or abort: ` and ask again;
   end of input = abort). Notes print immediately.
5. Abort → `merge aborted, nothing changed` (working copy freed by its destructor).
6. `working.lineCount() > 5000` → throw `merge would exceed 5000 lines; nothing changed`.
7. `findEmbedCycle` on the applied ops → throw `merge rejected, it would create an embed cycle\n  …`.
8. `createMerge(targetHead, incomingHead, applied, now)` → `target->text.swapWith(working)` → `setHead` →
   `updateDerived(target, applied)` → `lastModified = now` → warnings for applied lines still present → report.

### 5.4 Fork, rm, restore, emptybin, new

| Command | Model steps |
|---------|-------------|
| `new` | `createDocument`: FileID, node, `documentCount++`, root commit + `setHead`, `lastModified = now`, add graph vertices, `resolvePending(path)` in both graphs |
| `fork` | checks; `createDocument`-like but `text.copyFrom(src.text)`, `setHead(new, src.head)`; postings: for each line add (newId, lineId) to each distinct token; graphs: add vertex, scan every line's links/embeds as references, then `resolvePending` |
| `rm` | checks (staged changes anywhere inside, not root, not an ancestor of cwd); for each document inside: close if open, `removeVertex` in both graphs, `inBin = true`; `explorer.moveToBin` |
| `restore n` | pick parent and name; reattach; for each document inside: `inBin = false`, add vertices, scan text as references; then `resolvePending` for each document's path |
| `emptybin` | collect all binned documents; `index.purgeFiles(ids)`; for each: `dag.release(head)`, delete Document, `documents.remove`, `documentCount--`; `freeSubtree` each item; clear `binItems` |

### 5.5 Search

`search word`: test `head->filter.mightContain(word)` for every live document (FileID order) → none pass → `no matches`.
Else `index.find(word)`; keep postings whose document is live and passed; skip lines missing from the working text;
print in FileID, LineID order using `rank`; summary line. `search pre*`: `index.prefixScan` → same filtering minus filters.

### 5.6 Similarity

For each live document (FileID order): tokens of the working text in line order → shingles (w = 3) → `HashSet` of
distinct shingles (n) and `BloomFilter(10n, 7)`. Skip documents with no shingles. Visit pairs A < B; containment
counts via the other's filter (estimate) and set (exact); score = larger direction as a fraction (compare with cross
multiplication, never floats). Threshold test: `num * 100 >= threshold * den`. Heap entry
`{num, den, exactNum, exactDen, visit, a, b}`; `lessThan` = smaller score, or equal score and larger visit number.
Report: pop all, reverse, print; `note` uses `lowestCommonAncestor` only for printed pairs.

---

## 6. Memory ownership

| Owner | Owns | Freed when |
|-------|------|-----------|
| `Engine.documents` | every `Document` (live and binned) | `emptybin` or `~Engine` |
| `Explorer` | every `FsNode` under `root` and `binNode` | `emptybin` (`freeSubtree`) or `~Explorer` |
| `CommitDag` | every `Commit` | ref count hits 0 (`release` cascade); `~Engine` releases every head first, then `~CommitDag` frees anything left |
| `Commit` | its `ops` queue and `filter` | with the commit |
| `Document` | `DocText` nodes and map, `staged` queue | with the document |
| `BPlusTree` | nodes, key arrays, posting lists | key removal / `~BPlusTree` |
| `DocGraph` | vertices and their arrays | `removeVertex` / `~DocGraph` |
| `InvariantChecker` | snapshots | `check off`, `clearCache`, destructor |
| `Fuzzer` | its own `Engine` and `Console` | end of `fuzz` |

Rules: no global or `static` `std::string` objects (they would still be alive at the report → false leak); constant
text is `const char*`. Rule of three on every owning class. Validate before allocating when a throw is possible.

---

## 7. Testing tools

### 7.1 InvariantChecker::checkAll (first failure wins)

| Name | Check |
|------|-------|
| `avl-balance` / `avl-height` / `avl-size` / `avl-parent` | every document's tree: \|bf\| ≤ 1, stored height and size correct, parent links consistent, root parent null |
| `avl-linemap` | map size = tree size and every node is mapped to itself |
| `dag-acyclic` | each parent id < child id (parents are always created first) and each parent is in the commit map |
| `dag-depth` | root 0, else 1 + larger parent depth |
| `dag-refcount` | refCount = children (scan of all commits) + heads (all documents); no commit at 0 |
| `dag-head` | every document's head is in the commit map |
| `bplus-order` / `bplus-fill` / `bplus-depth` / `bplus-links` / `bplus-separator` | keys strictly increasing, fill limits, all leaves at one depth, leaf chain = in-order leaves, separator = min of right subtree |
| `bplus-posting` | lists sorted, non-empty, no duplicates; every distinct token of every saved line (live and binned documents) has its posting (binary search in the list), and total postings = that count; only when the totals differ are the postings walked to name the extra one (its document, line or token is missing) |
| `bloom-false-negative` | every token of every document's saved text passes its head filter (kept out of `bplus-posting`, so a filter fault gets its own name) |
| `link-graph` / `embed-graph` | rebuild references from saved text of all live documents and compare as multisets (order ignored): resolved edges point at live documents with the right counts, in-lists mirror out-lists, pending entries match; an embed pending entry may point at a live document (D38 left it pending; whether it would still cycle is not asked, Memory.md §10) but never beside an edge for the same path (`joinPending`), a link pending entry may not |
| `embed-cycle` | the embed graph has no cycle |
| `blocklist` | every blocked word has all k counters > 0; no counter > 15 |

Saved text comes from `replaySavedText(head)`. Snapshots are cached per FileID with the head id; a snapshot is
rebuilt only when the head changes (otherwise 5,000 fuzz commands would replay every chain every time).
Detail format example: `recipes.txt, node L3, balance factor 2`.

### 7.2 Fuzzer

- Fresh `Engine(fuzzBplusOrder, nullOut)` where `std::ostream nullOut(nullptr)` discards output; a `Console` with
  echo off, the calling console's `toolOut` (`std::cout` in the program), checker on, `answerOverride = this`.
- `Lcg` seeded with `seed`. Each step: choose a command from weighted kinds using the current engine state so it is
  valid (adds, inserts, edits, deletes, saves, discards, forks, merges, new/mkdir/cd/open with absolute paths, star,
  unstar, rm, restore, emptybin, embed, block/unblock, search, show). Text comes from a small word list with
  occasional `[[dN.txt]]` links and blocked words, never containing `"`.
- Write each command to `fuzz_<seed>.txt` and flush **before** running it. A merge conflict calls `readAnswer`: draw
  keep/take, write it as the next line, return it.
- Stop at the first invariant failure (the file ends with the failing command). Otherwise print
  `fuzz <seed>: <count> commands run, written to fuzz_<seed>.txt` and `invariants: all ok (checked after <count> commands)`.
- `run fuzz_<seed>.txt` on a fresh program replays the same run (time is a counter, ties are deterministic).
- How it stays valid and varied: new, fork and mkdir names count up (`d1.txt`, `f2`), so they are always free;
  documents and folders are named by absolute path (link and embed targets are sometimes bare names, so pending and
  folder-relative references happen too); an embed never names its own document (D42; `d0.txt`, which never exists,
  stands in); at 50 documents it empties the bin (or removes something) instead of creating; `rm` skips the root, a
  folder holding the current folder and anything with staged changes; edits pick one of the first five lines half
  the time. It remembers each FileID's fork family (new = own family, fork = the source's): `merge` and `common` pair
  documents of one family, and a merge target must not already hold the incoming head (`CommitDag::isAncestor`),
  otherwise the fuzzer opens a family member instead. `open` stays in the current family half the time, so forks
  drift apart and merges meet conflicts. Answers: keep or take, abort one time in ten. Embed cycles through other
  documents, and saves or merges that would close one, are not avoided: their refusals are part of the test (D85).
- `Lcg::below(limit)` is `(next() >> 16) % limit`: the low bits of the mod-2^31 generator repeat with short periods
  (the lowest one alternates), which made every keep/take choice alternate.
- The replay (`papertrail fuzz_<seed>.txt`) runs with B+ order 4, the fuzz run with order 3: a fault that only
  shows at order 3 is found by the fuzz run, not by checking the replay.

---

## 8. Output formats (column rules)

Derived from the monospace transcripts in the spec.

### 8.1 Breadcrumb
Segments: `root`, folders of cwd, then the open document's name. Full = segments joined by ` > `. If length ≤ 40 use it;
otherwise `root > ... > ` + as many trailing segments as fit in 40 characters total (always at least the last one).
Prompt = breadcrumb + ` $ `.

### 8.2 ls
- File: `(starred ? "* " : "  ") + padRight(name, 17) + lines + padLeft(size, 6) + " B" + "  t=" + tick`, where `lines` is
  `plural(lines, "line")` padded with spaces to 7 **without** `padRight`'s extra space when already full (the transcript
  has `3 lines    36 B`); if the size fills all 6 columns a single space goes before it.
- Folder: `"  " + name + "/"`
- Order: starred files (active sort), folders (A–Z, case-insensitive), other files (active sort).

### 8.3 bin
`padRight(number, 3) + padRight(name + (folder ? "/" : ""), 15) + "from " + originalParentPath` and for a folder
`"   (" + plural(docs, "document") + ")"`.

### 8.4 log
`padRight("c" + id, 4) + padRight("t=" + tick, 6) + "depth " + depth + "  " + rest` where rest is `root` for a root
commit, otherwise the parts `ops N`, `merges cX` (merge commits only), `authors a, b` (if any) joined by two spaces.

### 8.5 similar
Header: `rank  A            B               bloom  exact  note`.
Row: `padRight(rank, 6) + padRight(a, 13) + padRight(b, 16) + padLeft(bloom + "%", 5) + "  " + padLeft(exact + "%", 5)`
plus `"  fork-related (LCA cN)"` when they share an ancestor.

### 8.6 fptest
```
fptest bloom m=640 k=7 n=64
formula  : 0.82%   (1 - e^(-kn/m))^k
measured : 0.91%   (91 of 10000 queries answered "probably present")
```
Value field = `padRight(formatHundredths(x) + "%", 8)`. `fptest counting` prints the same three lines with `counting`
and then `saturated counters: N`.

---

## 9. Determinism rules

- Never print anything in hash-bucket order. Documents are visited by FileID (`1 .. nextFileId-1`), children in
  creation order, edges in list order, bin items by number, words sorted with `stableSort`.
- All randomness is the `Lcg`. Time is the tick. No addresses, no clocks.

---

## 10. Include graph (who includes whom)

```
Tracker.cpp      -> Tracker.h <new> <cstdlib> <iostream>
TextUtils.h      -> DynamicArray.h <string>
HashMap.h        -> Hashing.h DynamicArray.h
MinHeap.h, Stack.h -> DynamicArray.h
Operation.h      -> <string>
LineTree.h       -> HashMap.h Operation.h <string>
Bloom.h          -> Hashing.h
CommitDag.h      -> RingQueue.h Operation.h Bloom.h HashMap.h Stack.h
BPlusTree.h      -> DynamicArray.h HashMap.h
DocGraph.h       -> DynamicArray.h HashMap.h Stack.h RingQueue.h
Blocklist.h      -> Bloom.h HashMap.h DynamicArray.h
Explorer.h       -> DynamicArray.h HashMap.h
Document.h       -> LineTree.h RingQueue.h CommitDag.h Explorer.h
Engine.h         -> Explorer.h Document.h CommitDag.h BPlusTree.h DocGraph.h Blocklist.h <iostream>
CommandLine.h    -> DynamicArray.h <string>; CommandLine.cpp -> CommandError.h TextUtils.h
*Commands.h, Merger.h, Similarity.h -> Engine.h CommandError.h (command classes also CommandLine.h)
Checker.h        -> Engine.h HashMap.h LineTree.h <string>
Console.h        -> Engine.h Merger.h Checker.h *Commands.h <iostream> <fstream>
Fuzzer.h         -> Merger.h (AnswerSource, Engine) Hashing.h (Lcg) DynamicArray.h; Fuzzer.cpp -> Console.h <fstream>
main.cpp         -> Console.h Engine.h Tracker.h
```
