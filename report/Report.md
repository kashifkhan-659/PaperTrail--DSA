# PaperTrail: Project Report

CS2001 Data Structures, Fall 2026, final project

| Member | Roll number |
|--------|-------------|
| Huzaifa Raheem | 25i-0574 |
| M. Kashif Khan | 25i-0812 |
| Taha Ahmed | 25i-0523 |

PaperTrail is a terminal document explorer with version control. We wrote it in C++17 and built every data structure
ourselves, so there are no STL containers or algorithms and no smart pointers anywhere in the code.

The report has four parts. Section 1 goes through the complexity of each operation on the course's target list and
explains it from our code. Section 2 is the Bloom filter false-positive experiment. Section 3 describes how we tested
the program, and the appendix maps each part of the marking rubric to the code and tests that cover it.

To build, run `make` (on Windows with MSYS2 it is `mingw32-make`). Building by hand also works:
`g++ -std=c++17 -Wall -Wextra -pedantic -O2 -o papertrail src/*.cpp`. On Windows you need to add `-static`, which the
Makefile already does. We found out the hard way why: when it is linked dynamically, the C++ runtime DLL allocates
through its own `operator new`, our allocation tracker gets the counts wrong, and the exe will not even start outside
MSYS2. The tests run with `sh tests/run_tests.sh`.


## 1. Complexity

Some letters we use throughout this section:

- N is the number of lines in a document
- L is the length of a path or token in characters
- m is the B+ tree order (fixed at compile time: 4 normally, 3 in fuzz runs)
- T is the number of distinct tokens in the index
- V and E are the documents and edges of the link graph
- C is the number of commits
- k is the number of Bloom filter hashes
- P is the number of documents `similar` compares, and S the number of shingles per document

A lot of what follows relies on our hash map (`HashMap::find`, `put` and `remove` in `HashMap.h`), so here is why it
is O(1) expected. It uses separate chaining and doubles the bucket array as soon as count > 0.75 × buckets (in the code
this is `4 * count > 3 * bucketTotal`, to stay in integers). That keeps the average chain shorter than 0.75. A rehash
does move every entry, but it only happens when the size has doubled, so spread over all the inserts it costs O(1)
each. Numbers are hashed with `intHash` and strings with `fnv1a`, which is O(L).

### 1.1 Path lookup: O(1) expected in the number of files

`Explorer::resolve(path)` in `Explorer.cpp` never searches the folder tree. Instead the explorer keeps a hash map,
`pathTable`, from each live file or folder's absolute path to its `FsNode*`. To resolve a path, `resolve` builds the
absolute path one segment at a time and looks each prefix up in the table. A path with d segments therefore costs d
hash lookups, each O(1) expected.

The string work around those lookups is not constant, to be fair. Building and hashing each prefix is O(L), so O(d · L)
in total. `resolve` also starts from the current folder's absolute path and asks for it again on every `..`;
`absolutePath` gets it by walking up the parents and prepending names, which is O(depth · L). `childNamed` builds the
child's path the same way and then does a single lookup. The point is that none of this grows with the number of files
or folders. It only depends on how long the path is, so in terms of the tree's size a lookup is O(1) expected.

The table only holds live items. `Explorer::moveToBin` takes a subtree's paths out of it and `restoreFromBin` puts them
back, and both are O(size of the subtree).

### 1.2 select(k): O(log N)

`LineTree::select` in `LineTree.cpp` starts at the root. Every node stores the size of its subtree, so at each step we
compare k with the size of the left subtree and either go left, stop at this node, or subtract `leftSize + 1` and go
right. That is O(1) work per level.

The tree is an AVL tree (`rebalanceUp` keeps every balance factor between -1 and 1), and an AVL tree with N nodes is at
most about 1.44 log2(N + 2) high. So select is O(log N). The `insert`, `edit` and `delete` commands all find their line
this way, through `DocText::nodeAt`.

### 1.3 rank(node): O(log N)

`LineTree::rank` goes the other way. It starts with `size(left) + 1` and follows parent pointers up to the root, and
every time it comes up from a right child it adds the parent plus the parent's left subtree. It does O(1) per level,
so O(height) = O(log N).

Before calling it we need the node itself. `DocText::lineNumberOf(lineId)` gets it from the LineID hash map in O(1)
expected, so turning a LineID into a line number is O(log N) overall. `search` uses this, and so do the blocked-word
warnings after edits and merges (`Engine::warnBlocked`).

### 1.4 Line insert: O(log N)

`LineTree::insertAfter(anchor, ...)` places the new node right after the anchor in in-order position. If the anchor has
no right child, the new node becomes that child. Otherwise it goes in as the left child of the leftmost node in the
anchor's right subtree (found by `leftmost`, O(height)).

After that, `rebalanceUp` walks from the new node up to the root. At each ancestor it recomputes height and size in
O(1) with `update`, and rotates if the balance factor has reached ±2. A rotation (`rotateLeft` or `rotateRight`) only
changes a fixed number of pointers and recomputes two nodes. The walk has to go all the way up, since every ancestor's
size just grew by one, so insert is O(height) = O(log N). `DocText::insertLine` also adds the node to the LineID map,
which is O(1) expected.

### 1.5 Line erase: O(log N)

`LineTree::erase(node)` deals with the 0 and 1 child cases by linking the child into the node's place. With two
children it unlinks the in-order successor (`leftmost(node->right)`, O(log N)) and moves that whole node into the
erased one's spot. We were careful never to copy data from one node to another here, because the LineID map holds
pointers to nodes and copying would leave it pointing at the wrong line. Then `rebalanceUp` runs from the lowest node
that changed up to the root, O(log N) as before. `DocText::eraseLine` removes the map entry first, in O(1) expected.

### 1.6 B+ tree search: O(log_m T + postings)

`BPlusTree::find(token)` in `BPlusTree.cpp` calls `leafFor`, which goes from the root down to a leaf, picking a child
at each internal node with `childIndex`. Every leaf is at the same depth and every node apart from the root has at
least ⌈m/2⌉ children, so the height is O(log_m T). Inside a node, `childIndex` and `keyPosition` look at no more than
m - 1 keys. That is O(m) per level, but m is fixed when we compile, so it counts as a constant. `find` hands back a
pointer to the posting list, and reading the result is O(postings).

The `search` command (`QueryCommands::search`) does a bit more for a whole word. First it goes over every FileID below
`nextFileId` and asks the Bloom filter of each live document's head commit whether the word might be there. That costs
O(F + V · k), where F counts every FileID ever handed out, including freed ones. The tree is only read if at least one
document passes. Each matching posting is then printed using a hash lookup for the document and `rank` for the line
number, so O(log N) per printed line.

A prefix query (`prefixScan`) goes down the tree once, walks along the leaf chain over the keys that match, and sorts
the postings it collected with our merge sort. That is O(log_m T + R log R) for R postings.

Adding and removing postings (`addPosting`, `removePosting`) follow one root-to-leaf path as well. Splits, borrows and
merges only touch nodes on that path and their direct siblings, so these are O(m · log_m T) too. Each posting list is
kept sorted, so putting a posting into it costs O(list length) for shifting the rest along.

### 1.7 Bloom filter query: O(k)

`BloomFilter::mightContain` in `Bloom.cpp` computes `h1 = fnv1a(x)` and `h2 = djb2(x) | 1` once, which is O(L). It
then checks k bit positions, `bloomPosition(h1, h2, i, m) = (h1 + i·h2) mod m`, and stops at the first bit that is 0.
Each check is a byte index and a mask, so O(1), and the whole query is O(k) after the hashing. `add` does the same
thing but sets the bits instead of testing them. The counting filter used by the blocklist
(`CountingBloomFilter::mightContain`) works the same way with 4-bit counters, stored one per byte.

### 1.8 backlinks: O(number of backlinks)

`QueryCommands::backlinks` finds the open document's vertex in `DocGraph` (a hash map lookup, O(1) expected) and prints
its `in` list. We keep that list as a mirror of the other vertices' `out` lists, because `DocGraph::addReference` and
`removeReference` always update both sides together. This means no other document's text has to be read, and the cost
is one step per incoming edge. If one document links to the same target several times, that is still a single edge
with a `count` on it, so each linking document is printed once.

### 1.9 related: O(V + E)

`QueryCommands::related` calls `DocGraph::bfs(start, h, ...)`. The BFS uses our `RingQueue` as its queue and a hash map
called `depthOf` as the visited set. A vertex is marked the first time it is seen, so it enters the queue at most once,
and its `out` list is read once when it leaves the queue. Every edge is looked at no more than once, which gives
O(V + E). In practice it is usually a lot less, because vertices at depth h are not expanded.

### 1.10 Embed cycle check: O(V + E) per new edge

`DocGraph::wouldCreateCycle(u, v, path)` answers "if u embeds v, do we get a cycle?". That is the same question as
"can u already be reached from v?". We answer it with an iterative DFS using our `Stack`, a `HashSet` of visited
vertices, and a `HashMap` of parents so the cycle path can be printed. Each vertex is expanded once and each edge is
pushed at most once, so one check is O(V + E), and building the printed path is O(path length).

`as ... embed` does just one check. `save` and `merge` are more involved, and they go through `Engine::findEmbedCycle`.
It first replays what the ops do to each embed target's edge and pending counts. That part is O(ops × embeds per line),
plus a linear search over the targets seen so far in this save. Then it only checks the targets that would end up with
a new edge, so for G such targets it is O(G · (V + E)). Each of those edges is added tentatively so the later checks
see it, and all of them are taken out again at the end.

When a new document shows up (`new`, `fork` or `restore`), `DocGraph::resolvePending` goes through FileIDs 1 to
`highestId`, scans each live vertex's pending list, and runs one cycle check per embed source that matches. The worst
case is O(V · (V + E)), although usually only a few pending entries match. A forked or restored document also adds its
own references through `Engine::addTextReferences`. That walks its N lines, resolves every link and embed target path,
and runs a cycle check for each embed of a live document: O(N + embeds × (V + E)).

### 1.11 LCA: O(C)

`CommitDag::lowestCommonAncestor(a, b, ...)` in `CommitDag.cpp` calls `stampAncestors` once per head.
`stampAncestors` is an iterative DFS over both parent pointers using a `Stack`. It writes the current traversal number
into `stampA` (or `stampB`) and skips any commit already stamped in this traversal, so each commit reachable from that
head is expanded once. A commit has at most two parents, so there are at most 2C edges. Before its two passes,
`lowestCommonAncestor` bumps the traversal number by one, which means old stamps never have to be cleared.

After stamping, one pass over the commits reached from `a` keeps the ones that were also stamped from `b` and picks the
deepest of them (ties go to the lowest id). The others go into `a`'s "ahead" list. A second pass over the commits
reached from `b` fills `b`'s ahead list. Both passes are O(C), with C the number of commits reachable from the two
heads. `merge` and `common` both use the ahead lists.

`common` then sorts both ahead lists newest first using our merge sort (`stableSort`), so that command comes to
O(C + C log C). `CommitDag::isAncestor` is a single stamping pass, O(C).

### 1.12 view: O(commits on the chain × ops × log N)

`HistoryCommands::view` first walks the open document's first-parent chain to find the commit, in O(chain length).
After that, `Engine::replaySavedText(commit, text)` pushes the chain onto a `Stack` and pops it again, so the commits
come out oldest first, and it applies every op of every commit with `DocText::applyOp`. Each op is an insert, erase or
edit, so O(log N) (see 1.4 and 1.5) plus O(1) expected for the LineID map. Altogether that is O(commits on the chain ×
ops per commit × log N). Printing is an in-order walk with `LineTree::next`, which is O(N).

Merge commits are only replayed through their first parent. A merge commit's own ops already contain everything the
merge applied, so following the second parent as well would apply those changes twice.

### 1.13 Similarity report: O(P²S + P² log k)

This is `Similarity::run` in `Similarity.cpp`. In this section only, k means the number of pairs asked for
(`similar <k>`), because that is how the course's target uses it. The number of Bloom hashes here is always 7.

There are four stages:

1. For every live document, `buildShingles` tokenizes the working text and joins every run of 3 tokens into a
   shingle. The distinct shingles go into a `HashSet` and a list, and into a `BloomFilter` sized at 10 bits per
   shingle with 7 hashes. This is linear in the document's tokens (at least S, more if text repeats), so linear in the
   total text.
2. For each of the P(P - 1)/2 pairs, `contained` is called twice. It walks the S shingles on one side and asks the
   other side's filter (7 bit checks, so a constant) and its exact set (O(1) expected). One pair is O(S), and all of
   them are O(P²S).
3. Each pair that qualifies is offered to our `MinHeap`, which never holds more than k entries. `offer` sifts up or
   down in a heap of at most k, so O(log k), and O(P² log k) over all pairs.
4. The k winners are popped (O(k log k)) and printed. For the "fork-related" note we only call
   `lowestCommonAncestor` on the printed pairs, so the LCA work is O(k · C) and not O(P² · C).

Scores are compared as fractions by cross-multiplying (`largerFraction`), so there is no floating point anywhere in
this. The total is O(total text + P²S + P² log k), and once there are more than a few documents the P²S term is the
one that matters.

### 1.14 Other costs

Save. `EditCommands::save` calls `CommitDag::createCommit`, which copies the staged ops and the parent's 4 KB Bloom
filter and adds the tokens of the new texts to it. `Engine::updateDerived` then updates the index and the graphs once
per op (`indexOp`, `graphOp`). For each op we find the line's distinct tokens with a plain scan (`distinctTokens`,
`hasToken`), which is O(t²) for t tokens. Since a line is at most 200 characters, t is at most 100. Each token then
costs one B+ tree path, O(log_m T), plus the shift inside its sorted posting list, O(list length). The index part of a
save is therefore O(ops × (t² + t × (log_m T + list length))). On top of that there is the 4 KB filter copy, 3 hashes
per new token for the commit filter, `findEmbedCycle` before anything is changed (see 1.10), and `graphOp`, which for
every link or embed target builds the absolute path, resolves it (1.1) and scans the source's edge or pending list.

Merge. In `Merger::run`, stamping both sides costs O(C). The working copy starts as a copy of the target's text
(`DocText::copyFrom`, O(N)), and replaying the incoming commits on it is O(ops × log N). Added to that are
`findEmbedCycle` as in 1.10, the same index and graph updates a save does, a walk over the ops of the target-only
commits to mark which lines were touched, and one `warnBlocked` per line applied.

emptybin. `BPlusTree::purgeFiles` removes every posting of the binned documents in one walk along the leaf chain, and
then removes the keys that are now empty. `CommitDag::release` frees the commits whose reference count drops to 0. It
uses an explicit `Stack` rather than recursion, so a long history cannot overflow the call stack.

Invariant checker. `InvariantChecker::checkAll` only runs with `check on`, but when it does it runs after every
command, and each time it walks all saved text of every document (live and binned), every AVL tree, the B+ tree and
both graphs. That is close to linear in the size of everything: each saved token costs one B+ tree lookup and a binary
search in its posting list. The graph check finds a document's target paths with a linear search, so it is quadratic
in the number of targets in one document. Our first version was slow, so the checker now caches a snapshot of each
document's saved text (with its tokens and link/embed targets) by head commit id, and only rebuilds it when the head
changes. This is safe because commits never change once they exist. The catch is that the checker trusts the cache,
so a bug that changed an old commit's ops would only be noticed when the head moved. On our machine, `fuzz 42 5000`
takes about 7 s with the checker on, and replaying the same 5,000 commands with it off takes about 0.5 s.


## 2. False-positive experiment

### 2.1 What fptest does

`fptest bloom <m> <k> <n>` (in `QueryCommands::fptest`) makes a `BloomFilter` with m bits and k hashes and adds the n
strings `w0` to `w<n-1>`. Then it asks about the 10,000 strings `x0` to `x9999`, none of which were added, so every
"probably present" answer is a false positive. It prints the measured rate next to the usual formula,
(1 - e^(-kn/m))^k. Since `<cmath>` is not allowed, e^x comes from our own `expApprox`. Bit positions use double
hashing, `(fnv1a(x) + i·(djb2(x) | 1)) mod m`, the same as in the rest of the program.

We did not want to trust a single implementation for these numbers, so we also wrote a small Python model of the same
hashes and ran every case through both. The counts came out exactly the same every time. The Python model also told us
how many bits actually ended up set, which turned out to be the key to section 2.3.

### 2.2 Results

Table 1 is the main result: four filter sizes, with n = 64 and k = 7 throughout.

| m | m/n | k | n | formula | measured | false positives | bits set (expected) | (bits set / m)^k |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 320 | 5 | 7 | 64 | 13.78% | 17.54% | 1754 of 10000 | 249 (241.1) | 17.27% |
| 640 | 10 | 7 | 64 | 0.82% | 0.83% | 83 of 10000 | 322 (322.2) | 0.82% |
| 1280 | 20 | 7 | 64 | 0.02% | 0.04% | 4 of 10000 | 377 (378.0) | 0.02% |
| 2560 | 40 | 7 | 64 | 0.00% | 0.00% | 0 of 10000 | 409 (411.0) | 0.00% |

The number in brackets under "bits set" is m(1 - e^(-kn/m)), which is how many 1 bits the formula assumes there are.

Table 2 uses the best number of hashes for each size, which is k* = (m/n) ln 2.

| m | n | k* = (m/n) ln 2 | k used | formula | measured | false positives |
|---:|---:|---:|---:|---:|---:|---:|
| 320 | 64 | 3.47 | 3 | 9.18% | 9.74% | 974 |
| 320 | 64 | 3.47 | 4 | 9.20% | 9.76% | 976 |
| 640 | 64 | 6.93 | 7 | 0.82% | 0.83% | 83 |
| 1280 | 64 | 13.86 | 14 | 0.01% | 0.04% | 4 |

Table 3 keeps the size fixed at m = 640, n = 64 (so k* is about 6.93) and changes k.

| k | 1 | 3 | 5 | 7 | 10 | 14 |
|---|---:|---:|---:|---:|---:|---:|
| formula | 9.52% | 1.74% | 0.94% | 0.82% | 1.02% | 1.90% |
| measured | 8.63% | 1.81% | 0.86% | 0.83% | 1.17% | 2.67% |

We also tried bigger filters with the same 10 bits per item and k = 7. `fptest bloom 6400 7 640` measured 0.76%, and
so did `fptest bloom 64000 7 6400`. The formula says 0.82% for both.

Finally, `fptest counting 640 7 64` gave the same 83 false positives as the plain filter, and no counter saturated. A
counter only saturates after 15 additions, and the average here is 0.7 per counter.

### 2.3 Explanation

Differences between sizes. With n and k fixed, a bigger m means a smaller share of the bits is set, and a false
positive only happens when all k of a query's positions land on set bits. Going from 5 to 10 bits per item took the
rate from about 14% down to under 1%, and 20 bits per item brought it to about 0.02%. Each time m doubles, kn/m halves,
the share of set bits drops, and because that share is raised to the k-th power the rate falls much faster than m
grows. What really matters is m/n rather than m by itself. The three filters with m/n = 10 (640/64, 6400/640 and
64000/6400) all have the same formula value, 0.82%, and we measured 0.83%, 0.76% and 0.76%.

Choosing k. At m = 640 the measured rate is lowest somewhere between k = 5 and 7, which fits k* = 6.93. With too few
hashes each query only checks a few bits (at k = 1 about 1 query in 10 gets through). With too many, the filter fills
up (k = 14 sets 491 of the 640 bits). At m = 320, k = 3 and k = 4 give almost the same result because k* = 3.47 sits
right between them. This is also why our similarity filters use m = 10n with k = 7, since that is the best choice for
10 bits per item.

Measured against formula. The formula is an average over every possible filter, but our test builds one filter from
one set of keys. Two things can pull the measured value away from the formula.

The first is how many bits actually got set. The formula expects m(1 - e^(-kn/m)) set bits, and our m = 320 filter
ended up with 249 instead of 241. That is only 3% more, but a false positive needs all 7 bits to be set, so the rate
goes up by roughly (249/241)^7, about 1.26 times. And (249/320)^7 = 17.27%, very close to the 17.54% we measured. So
this filter was just a bit unlucky; the formula was fine. The same thing explains k = 14 at m = 640 (491 bits set
where 482 were expected). Small filters show this the most, because a few extra bits are a bigger share of m. At
m = 640 the bit count was almost exactly what the formula expects (322 against 322.2), and so was the rate (0.83%
against 0.82%).

The second is ordinary noise in the queries. With 10,000 queries at a true rate p, the count varies by about
√(10000·p(1 - p)). At p = 0.82% that is about ±9 queries, or ±0.09 percentage points, so 0.76% and 0.83% are both
normal. At m = 1280 the formula expects about 2 false positives and we got 4. With counts that small, a difference of
2 is just noise, and that row would need a lot more queries to measure properly.

The k = 1 row was the one that confused us at first, because there the measured rate is clearly lower than the set
bits predict: 64 of the 640 bits are set (10%), yet only 8.63% of queries hit. With one hash, a query's position is
just `fnv1a(x) mod 640`, and our query strings `x0` to `x9999` are all very similar to each other. FNV-1a does not
spread them perfectly evenly over 640 slots. To check this we ran 200,000 random 8-character strings against the same
filter in the Python model, and those hit 9.92% of the time, very close to 10%. With 7 hashes a query looks at 7
different positions, which smooths this out, and that is why the k = 7 rows match the formula much better.

One last point is that double hashing (h1 + i·h2 instead of k independent hash functions) means a query's positions
are not completely independent. In theory that raises the false-positive rate a little. At our sizes we could not see
it next to the two effects above, since the m = 640, 6400 and 64000 rows are all within noise of the formula.


## 3. Testing

We tested at several levels.

Unit tests. `tests/UnitTests.cpp` has 710 checks. They include every example from the spec's foundations section
(ring queue layout, hash map buckets and rehashing, the heap sequence, stable sort, the hash values), AVL rotations,
and 3,000 random insert and erase steps compared against a plain array. For the B+ tree they check the exact tree
shapes given in the spec for m = 3 and 4, and run 5,000 random operations for each m from 3 to 7, comparing against a
table and checking the structure after each one. There are also merges driven by fixed answers, and one deliberate
corruption for each invariant the checker knows about. The very first test leaks one allocation and then two on
purpose, to make sure the tracker prints the right `LEAK` line.

Script tests. There are 63 scripts in `tests/scripts/`, each with an expected output in `tests/expected/`. With the 3
keyboard inputs, 2 command-line cases and the fuzz replay that makes 69. We wrote every expected file by hand from the
spec before running the program on it. Together they cover each transcript in the spec plus the error cases, and every
one of them ends with the allocation report, which has to say `0 live`.

Allocation tracker. `Tracker.cpp` overrides the global `operator new` and `delete` and counts every allocation. A leak
prints `LEAK: n live allocations` and makes the program exit with status 1.

Invariant checker. With `check on`, `Checker.cpp` runs after every command and checks AVL balance, heights, sizes and
parent links, the LineID maps, that the commit DAG has no cycles, commit depths and reference counts, B+ tree order,
fill, depth, leaf links, separators and postings, that the Bloom filters have no false negatives, both graphs (rebuilt
from the saved text and compared), that embeds have no cycles, and the blocklist counters.

Fuzzer. `fuzz <seed> <count>` (in `Fuzzer.cpp`) generates random valid commands from our own `Lcg` generator and writes
them to `fuzz_<seed>.txt` before running them, with the checker on and the B+ order set to 3. Seeds 1, 42, 7 and 2026
with 5,000 commands each, and seed 5 with 100,000 commands, all finish without a single invariant failure and with 0
live allocations. Replaying a fuzz file gives the same output every time. A few paths are never reached by the fuzzer,
so we test those with scripts instead: `_restored` names, the `ls` sort keys, relative paths with `..`, `fptest`,
`run`, `similar` with k other than 3, and the 5,000-line limit.

Build checks. With g++ 16.2 and `-std=c++17 -Wall -Wextra -pedantic`, the code compiles with zero warnings at `-O0`,
`-O2` and `-O3`, and the whole test suite also passes on the `-O0` build. We did not have clang++ installed, so we
could not try it. We also have a grep-based check (in Memory.md, section 8) which confirms that no banned header, STL
container, algorithm or smart pointer appears anywhere in the code.


## Appendix: rubric walkthrough

This table goes through the marking scheme one group of rows at a time and lists the code for each part and the tests
that show it works. Script names refer to `tests/scripts/` (with the expected output in `tests/expected/`), and the
unit tests are functions in `tests/UnitTests.cpp`.

| Rows | Area | Code | Tests |
|------|------|------|-------|
| 1-4 | build and code quality | `Makefile` (`strict` adds `-Werror`), one `.h`/`.cpp` per module, templates header-only | zero warnings at -O0/-O2/-O3; banned-code check; formatting check of every file |
| 5-10 | foundations | `DynamicArray.h`, `RingQueue.h`, `Stack.h`, `HashMap.h` (+`HashSet`), `MinHeap.h`, `Sort.h`, `Hashing.cpp`, `TextUtils.cpp` | `testDynamicArray`, `testRingQueue`, `testStack`, `testHashMap`, `testMinHeap`, `testSort`, `testHashing`, `testTextUtils` |
| 11-14 | console, input checks, output | `Console.cpp` (prompt, ticks, scripts, `run`, answers), `CommandLine.cpp` (parsing, usage checks) | `testCommandLine`; `2_usage`, `2_run`, `2_ticks`, `2_breadcrumb`, `3b_ticks`, `4b_ticks`, `4b_reask`, `4b_eof`; keyboard inputs `2_keyboard`, `4b_keyboard`, `6b_keyboard`; `2_missing_script`, `2_two_arguments` |
| 15-20 | explorer | `Explorer.cpp` (N-ary tree, path table, bin), `FileCommands.cpp`, `Engine::moveToBin/emptyBin` | `2_navigation`, `2_ls`, `2_stars`, `2_props`, `2_bin`, `2_restore`, `2_limits`, `3b_props_ls`, `5b_bin` (bin hides search), `5c_heal` (bin hides links), `3c_refcount` (emptybin frees commits) |
| 21-25 | document text | `LineTree.cpp` (order-statistic AVL, `DocText`), `Operation.cpp`, `EditCommands.cpp` (`add insert edit delete show authors`) | `testLineTreeRotations`, `testLineTreeErase`, `testLineTreeEdgeCases`, `testLineTreeRandom`, `testOperations`, `testDocTextCopy`; `3b_ops`, `3b_show`, `3b_show_empty`, `3b_food`, `3b_line_limit`, `3b_errors` |
| 26-31 | staging, commits, history | `Document.h` (staging queue), `EditCommands::save/discard`, `CommitDag.cpp` (ref counts, cascade free, LCA), `HistoryCommands.cpp` (`log view fork common`) | `testCommitDag`, `testEditCommands`, `testCommonAncestor`, `testHistory`; `3b_staging`, `3b_staging_close`, `3c_history`, `3c_log_wide`, `3c_forkids`, `3c_common_many`, `3c_refcount`, `3c_errors` |
| 32-36 | merge | `Merger.cpp` (replay table, conflicts, remembered answers, atomic abort, merge commit) | `testMerge`, `testMergeConflicts`; `4a_example_a`, `4a_example_d`, `4a_note`, `4a_refusals`, `4b_example_b`, `4b_example_c_keep`, `4b_example_c_take`, `4b_abort`, `4b_eof`, `4b_limit`, `4b_remembered`, `4b_reask` |
| 37-38 | B+ tree | `BPlusTree.cpp` (split, borrow, merge, separators, prefix scan, purge) | `testBPlusTreeShapes` (spec dumps), `testBPlusTreePostings`, `testBPlusTreeRandom` (5,000 random ops for m = 3 to 7) |
| 39-41 | index, commit filters, search | `Engine::indexOp`, `CommitDag::createCommit/createMerge` (filters), `QueryCommands::search` | `testBloomFilter`, `testSearchIndex`; `5b_search`, `5b_staged`, `5b_merge`, `5b_bin`, `5b_errors` |
| 42-45 | link graph and embeds | `DocGraph.cpp` (lists, BFS, DFS cycle check, pending refs), `Engine::graphOp/findEmbedCycle`, `QueryCommands` (`backlinks related broken orphans`), embed expansion in `show` | `testDocGraph`, `testEngineGraphs`; `5c_links`, `5c_paths`, `5c_counts`, `5c_heal`, `5c_embed`, `5c_embed_more`, `5c_cycles`, `5c_review` |
| 46-48 | similarity, fptest | `Similarity.cpp`, `QueryCommands::fptest`, `Bloom.cpp` | `6a_similar`, `6a_similar_exact`, `6a_fptest`; section 2 of this report |
| 49-51 | blocklist | `Blocklist.cpp`, `CountingBloomFilter` in `Bloom.cpp`, `Engine::warnBlocked` | `testCountingBloom`, `testBlocklist`, `testEngineBlocklist`; `6a_block`, `6a_tokens`, `6a_merge`, `6a_review` |
| 52 | allocation tracker | `Tracker.cpp`, `main.cpp` (exit status 1 on a leak) | `testTracker` (LEAK line, singular and plural); every script ends with `0 live` |
| 53 | invariant checker | `Checker.cpp`, `Console::executeLine` (`check on/off`, failure stops the program) | `testCheckerCorruption`, `testCheckerMoreFailures`, `testCheckerEmbedsAndStop`; `6b_check`, `6b_all_features`, `6b_keyboard` |
| 54 | fuzzer | `Fuzzer.cpp`, `Console::fuzz` | `testFuzzer`; `6c_fuzz`; `run_tests.sh` replays `fuzz_40.txt` twice (`6c_replay`) |
| 55-65 | report | this file | section 1 (13 operations), section 2 (4 sizes, optimal k, a k sweep, explanation) |

There are two paths that a script cannot reach, so they are only partly tested. One is `main` exiting with status 1
after a real leak: the program has no leak to show, so `testTracker` tests the report function directly instead. The
other is an invariant failure in the middle of a fuzz run, which needs a corrupted engine. The unit tests corrupt one on
purpose and check that the same stop path works.
