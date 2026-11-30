# PaperTrail — Report

| Member | Roll number |
|--------|-------------|
| Huzaifa Raheem | 25i-0574 |
| M. Kashif Khan | 25i-0812 |
| Taha Ahmed | 25i-0523 |

CS2001 Data Structures, Fall 2026, final project. PaperTrail is a terminal document explorer with version control,
written in C++17 with our own data structures (no STL containers or algorithms, no smart pointers). This report covers:

1. the complexity of every operation in the course's target list, justified from our code;
2. the Bloom filter false-positive experiment;
3. how we tested the program;
4. a walkthrough of the marking rubric, pointing at code and tests (appendix).

Build: `make` (or `mingw32-make` on Windows), or by hand
`g++ -std=c++17 -Wall -Wextra -pedantic -O2 -o papertrail src/*.cpp`. On Windows (MSYS2) add `-static`, which the
Makefile does by itself. Linked dynamically, the C++ runtime DLL allocates through its own `operator new`, so our
allocation tracker gives wrong counts, and the exe does not start outside MSYS2. Tests: `sh tests/run_tests.sh`.

---

## 1. Complexity

Symbols: N = lines in a document, L = length of a path or token in characters, m = B+ tree order (a compile-time
constant: 4, or 3 for fuzz runs), T = distinct tokens in the index, V = documents (graph vertices), E = edges,
C = commits, k = Bloom hashes, P = documents compared by `similar`, S = shingles per document.

Hash map operations (`HashMap::find/put/remove` in `HashMap.h`) are O(1) expected. The map uses separate chaining and
doubles its bucket array whenever count > 0.75 × buckets (checked as `4 * count > 3 * bucketTotal`), so the average
chain length stays below 0.75. A rehash moves every entry, but it happens after the size doubles, so its cost spread
over all inserts is O(1) per insert. Keys are hashed with `intHash` (numbers) or `fnv1a` (strings, O(L)).

### 1.1 Path lookup — O(1) expected in the number of files (string work depends only on the path)

`Explorer::resolve(path)` (`Explorer.cpp`) does not search the folder tree. The explorer keeps a hash map `pathTable`
from absolute path to `FsNode*` for every live file and folder. `resolve` builds the absolute path segment by segment
and looks each prefix up in the table, so a path of d segments costs d hash lookups, each O(1) expected. The string
work around them is not constant: each prefix takes O(L) to build and hash, so O(d · L) in all. `resolve` also starts
from the cwd's absolute path, and each `..` asks for one again; `absolutePath` walks up the parents and prepends each
name, O(depth · L). `childNamed` builds the child's path the same way and then does one lookup. None of this depends
on how many files or folders exist, only on the length of the path, so with respect to the size of the tree a path
lookup is O(1) expected.

The table only holds live items: `Explorer::moveToBin` removes a subtree's paths and `restoreFromBin` adds them back,
both O(size of the subtree).

### 1.2 select(k) — O(log N)

`LineTree::select` (`LineTree.cpp`) starts at the root. At each node it compares k with the size of the left subtree
(stored in every node as `size`): go left, stop here, or subtract `leftSize + 1` and go right. Each step is O(1) and
goes one level down. Our tree is an AVL tree (`rebalanceUp` keeps every balance factor in −1..1), and an AVL tree of N
nodes has height at most about 1.44 log2(N + 2). So select is O(log N). Every command that takes a line number
(`insert`, `edit`, `delete`) uses it through `DocText::nodeAt`.

### 1.3 rank(node) — O(log N)

`LineTree::rank` starts with `size(left) + 1` and walks parent pointers up to the root. Whenever it comes up from a
right child it adds the parent and the parent's left subtree. One O(1) step per level, so O(height) = O(log N). We
need the node first: `DocText::lineNumberOf(lineId)` finds it through the LineID hash map in O(1) expected, so going
from a LineID to its line number is O(log N) in total. `search` and the blocked-word warnings
(`Engine::warnBlocked`, after edits and merges) use this.

### 1.4 Line insert — O(log N)

`LineTree::insertAfter(anchor, …)` puts the new node in the in-order position right after the anchor: as the anchor's
right child if it has none, otherwise as the left child of the leftmost node of the anchor's right subtree
(`leftmost`, O(height)). Then `rebalanceUp` walks from that spot to the root. At each ancestor it recomputes height
and size in O(1) (`update`) and rotates if the balance factor reaches ±2. A rotation (`rotateLeft`/`rotateRight`)
changes a constant number of pointers and recomputes two nodes. The walk always goes to the root, because every
ancestor's size grows by one, so the cost is O(height) = O(log N). `DocText::insertLine` also adds the node to the
LineID map (O(1) expected).

### 1.5 Line erase — O(log N)

`LineTree::erase(node)` handles the 0- and 1-child cases by linking the child in. For two children it unlinks the
in-order successor (`leftmost(node->right)`, O(log N)) and moves that **node** into the erased node's place. It never
copies data between nodes, because the LineID map points at nodes. Then `rebalanceUp` runs from the lowest changed node
to the root, which is O(log N) as above. `DocText::eraseLine` removes the map entry first (O(1) expected).

### 1.6 B+ tree search — O(log_m T + postings)

`BPlusTree::find(token)` (`BPlusTree.cpp`) calls `leafFor`, which goes from the root to a leaf choosing a child with
`childIndex` at each internal node. All leaves are at the same depth, and every node except the root has at least
⌈m/2⌉ children, so the height is O(log_m T). `childIndex` and `keyPosition` scan at most m − 1 keys in a node. That is
O(m) per level, which is a constant because m is fixed at compile time. `find` returns a pointer to the posting list,
so reading the answer costs O(postings).

For a whole word, the `search` command (`QueryCommands::search`) first goes through every FileID below `nextFileId`
and asks each live document's head-commit Bloom filter. That is O(F + V · k), where F is the number of FileIDs ever
used (freed ones too). It only reads the tree if at least one passes. It then prints each matching posting, using a hash lookup
for the document and `rank` for the line number, O(log N) per printed line. A prefix query (`prefixScan`) descends
once, walks the leaf chain over the matching keys, and sorts the collected postings with our merge sort,
O(log_m T + R log R) for R postings.

Insert and delete (`addPosting`, `removePosting`) also follow one root-to-leaf path. Splits, borrows and merges only
touch the nodes on that path and their direct siblings, so they are O(m · log_m T) too. A posting list is kept sorted,
so inserting into it costs O(list length) for the shift.

### 1.7 Bloom filter query — O(k)

`BloomFilter::mightContain` (`Bloom.cpp`) computes `h1 = fnv1a(x)` and `h2 = djb2(x) | 1` once (O(L)). It then checks
k bit positions `bloomPosition(h1, h2, i, m) = (h1 + i·h2) mod m`, stopping at the first 0 bit. Each check is O(1)
(byte index and mask), so the query is O(k) after hashing. `add` is the same with set instead of test.
`CountingBloomFilter::mightContain` (blocklist) is the same with 4-bit counters (one byte each).

### 1.8 backlinks — O(number of backlinks)

`QueryCommands::backlinks` looks up the open document's vertex in `DocGraph` (hash map, O(1) expected) and prints its
`in` list. That list is kept as a mirror of the other vertices' `out` lists: `DocGraph::addReference` and
`removeReference` update both sides together. So no other document's text is read; the cost is one step per incoming
edge. Several links from one document to the same target are one edge with a `count`, so each linking document is
printed once.

### 1.9 related — O(V + E)

`QueryCommands::related` calls `DocGraph::bfs(start, h, …)`. BFS uses our `RingQueue` as the queue and a hash map
`depthOf` as the visited set. Each vertex is put in the queue at most once (it is marked when first seen), and each
vertex's `out` list is read once when it leaves the queue, so every edge is looked at at most once: O(V + E). With
the hop limit h, vertices at depth h are not expanded, so the real cost is often much smaller.

### 1.10 Embed cycle check — O(V + E) per new edge

`DocGraph::wouldCreateCycle(u, v, path)` answers "if u embeds v, is there a cycle?". That is the same as asking
whether u can already be reached from v. It is an iterative DFS with our `Stack`, a `HashSet` of visited vertices and
a `HashMap` parent table, used to print the cycle path. Each vertex is expanded once and each edge pushed at most once,
so one check is O(V + E). Building the printed path is O(path length).

`as … embed` does one check. `save` and `merge` call `Engine::findEmbedCycle`, which first replays the ops' effect on
each embed target's edge and pending counts (O(ops × embeds per line), plus a linear search over the targets seen in
this save) and then checks only the targets that would get a **new** edge. For G such targets it is O(G · (V + E)).
Each target is added tentatively so later checks see it, and all of them are removed again at the end. When a
document appears (`new`, `fork`, `restore`), `DocGraph::resolvePending` goes through the FileIDs 1 .. `highestId`,
searches each live vertex's pending list (a linear scan) and runs one cycle check per matching embed source, so
O(V · (V + E)) in the worst case. In practice only a few pending entries match. A forked or restored document also
adds its own references (`Engine::addTextReferences`): it walks its N lines, resolves each link and embed target
path, and runs one cycle check per embed of a live document, O(N + embeds × (V + E)).

### 1.11 LCA — O(C)

`CommitDag::lowestCommonAncestor(a, b, …)` (`CommitDag.cpp`) calls `stampAncestors` once for each head.
`stampAncestors` is an iterative DFS over both parent pointers with a `Stack`. It writes the current traversal number
into `stampA` (or `stampB`) and skips commits already stamped in this traversal, so each commit reachable from that
head is expanded once. Each commit has at most two parents, so the edges are at most 2C. `lowestCommonAncestor` raises
the traversal number by one before its two stamping passes, so we never have to clear old stamps. A pass over the
commits visited from `a` keeps those also stamped from `b` and picks the deepest (ties: lowest id), and puts the rest
in `a`'s "ahead" list; a second pass over the commits visited from `b` fills `b`'s ahead list. Both are O(C), where C
is the number of commits reachable from the two heads. `merge` and `common` use the ahead lists.

`common` then sorts both ahead lists newest first with our merge sort (`stableSort`), so the command is
O(C + C log C). `CommitDag::isAncestor` is one stamping pass, O(C).

### 1.12 view — O(commits on the chain × ops × log N)

`HistoryCommands::view` first walks the open document's first-parent chain to find the commit (O(chain length)).
`Engine::replaySavedText(commit, text)` then pushes the chain onto a `Stack` and pops it, so the commits come out
oldest first, and applies every op of every commit with `DocText::applyOp`. Each op is an insert, erase or edit,
O(log N) (sections 1.4 and 1.5) plus O(1) expected for the LineID map. In total it is O(commits on the chain × ops
per commit × log N). Printing the result is an in-order walk with `LineTree::next`, O(N). Merge commits are replayed
through their first parent only, because a merge commit's own ops already hold everything the merge applied.

### 1.13 Similarity report — O(P²S + P² log k)

`Similarity::run` (`Similarity.cpp`). In this section only, k is the number of pairs asked for (`similar <k>`), as in
the course's target. The number of Bloom hashes is written out as 7.

1. For each live document, `buildShingles` tokenizes the working text, joins each run of 3 tokens into a shingle,
   keeps distinct ones in a `HashSet` and a list, and builds a `BloomFilter` of 10 bits per shingle with 7 hashes.
   That is linear in the document's tokens (at least S, more when text repeats), so linear in the total text.
2. For each of the P(P − 1)/2 pairs, `contained` is called twice. It walks one side's S shingles and asks the other
   side's filter (7 bit checks, a constant) and exact set (O(1) expected), so each pair is O(S) and all pairs are
   O(P²S).
3. Each qualifying pair is offered to our `MinHeap` limited to k entries. `offer` sifts up or down in a heap of size
   at most k, O(log k), so all pairs cost O(P² log k).
4. The k winners are popped (O(k log k)) and printed. For the "fork-related" note, `lowestCommonAncestor` is called
   for printed pairs only, so the LCA work is O(k · C), not O(P² · C).

Scores are compared as fractions by cross-multiplying (`largerFraction`), so no floating point is used. The total is
O(total text + P²S + P² log k), and the P²S term dominates once there are a few documents.

### 1.14 Other costs worth stating

- **Save**: `EditCommands::save` → `CommitDag::createCommit` copies the staged ops and the parent's 4 KB Bloom filter
  and adds the tokens of the new texts. `Engine::updateDerived` then updates the index and graphs once per op
  (`indexOp`, `graphOp`). Per op, the line's distinct tokens are found with a plain scan (`distinctTokens`,
  `hasToken`), O(t²) for t tokens; a line has at most 200 characters, so t ≤ 100. Each token then costs one B+ tree
  path, O(log_m T), plus the shift inside its sorted posting list, O(list length). So the index part of a save is
  O(ops × (t² + t × (log_m T + list length))). On top of that come the 4 KB filter copy and 3 hashes per new token
  for the commit filter, `findEmbedCycle` before anything changes (1.10), and `graphOp`, which per link or embed
  target builds its absolute path, resolves it (1.1) and scans the source's edge or pending list.
- **Merge** (`Merger::run`): stamping both sides is O(C). The working copy starts as a copy of the target's text
  (`DocText::copyFrom`, O(N)). Replaying the incoming commits on it is O(ops × log N), plus `findEmbedCycle` as in
  1.10, the same index and graph updates as a save, the walk over the target-only commits' ops that marks touched
  lines, and one `warnBlocked` per applied line.
- **emptybin**: `BPlusTree::purgeFiles` removes all postings of the binned documents in one walk along the leaf chain,
  then removes the emptied keys. `CommitDag::release` frees commits whose reference count reaches 0. It uses an
  explicit `Stack`, so a long history cannot overflow the call stack.
- **Invariant checker** (`InvariantChecker::checkAll`, only with `check on`): every check walks all saved text of every
  document (live and binned), every AVL tree, the B+ tree and both graphs. It is close to linear in the size of the
  whole world: each saved token costs one B+ tree lookup and a binary search in its posting list, and the graph check
  finds a document's target paths with a linear search (quadratic in the targets of one document). It runs after
  every command. To keep it fast, the snapshot of each document's saved text (and its tokens and
  link/embed targets) is cached by head commit id and rebuilt only when the head changes. That cache is safe because
  commits never change after they are created. The checker trusts it, so a bug that changed an old commit's ops would
  only show when the head moved. With the checker on, `fuzz 42 5000` takes about 7 s on our machine. Replaying the same
  5,000 commands with the checker off takes about 0.5 s.

---

## 2. False-positive experiment

### 2.1 What `fptest` does

`fptest bloom <m> <k> <n>` (`QueryCommands::fptest`) makes a `BloomFilter` with m bits and k hashes, adds the n
strings `w0 … w<n−1>`, then asks about the 10,000 strings `x0 … x9999`, none of which were added. Every "probably
present" answer is a false positive. It prints the measured rate next to the textbook formula (1 − e^(−kn/m))^k. Our
own `expApprox` computes e^x, because `<cmath>` is not allowed. Positions use double hashing,
`(fnv1a(x) + i·(djb2(x) | 1)) mod m`, the same as everywhere else in the program.

We checked every measured count below twice: once with the program, and once with a small Python model of the same
hashes that we wrote separately. Both gave exactly the same counts. The Python model also counted how many bits ended
up set, which we use in 2.3.

### 2.2 Results

**Main table: four filter sizes, n = 64, k = 7**

| m | m/n | k | n | formula | measured | false positives | bits set (expected) | (bits set / m)^k |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 320 | 5 | 7 | 64 | 13.78% | 17.54% | 1754 of 10000 | 249 (241.1) | 17.27% |
| 640 | 10 | 7 | 64 | 0.82% | 0.83% | 83 of 10000 | 322 (322.2) | 0.82% |
| 1280 | 20 | 7 | 64 | 0.02% | 0.04% | 4 of 10000 | 377 (378.0) | 0.02% |
| 2560 | 40 | 7 | 64 | 0.00% | 0.00% | 0 of 10000 | 409 (411.0) | 0.00% |

"Bits set (expected)" is m(1 − e^(−kn/m)), the number of 1 bits the formula assumes.

**Optimal k rows.** The best number of hashes for a given m and n is k* = (m/n) ln 2.

| m | n | k* = (m/n) ln 2 | k used | formula | measured | false positives |
|---:|---:|---:|---:|---:|---:|---:|
| 320 | 64 | 3.47 | 3 | 9.18% | 9.74% | 974 |
| 320 | 64 | 3.47 | 4 | 9.20% | 9.76% | 976 |
| 640 | 64 | 6.93 | 7 | 0.82% | 0.83% | 83 |
| 1280 | 64 | 13.86 | 14 | 0.01% | 0.04% | 4 |

**Changing k at a fixed size** (m = 640, n = 64, so k* ≈ 6.93):

| k | 1 | 3 | 5 | 7 | 10 | 14 |
|---|---:|---:|---:|---:|---:|---:|
| formula | 9.52% | 1.74% | 0.94% | 0.82% | 1.02% | 1.90% |
| measured | 8.63% | 1.81% | 0.86% | 0.83% | 1.17% | 2.67% |

**Same bits per item, bigger filters** (m/n = 10, k = 7): `fptest bloom 6400 7 640` measured 0.76% and
`fptest bloom 64000 7 6400` measured 0.76%. The formula gives 0.82% for both.

`fptest counting 640 7 64` gave the same 83 false positives as the plain filter, with 0 saturated counters. A counter
only saturates after 15 additions, and here the average is 0.7 per counter.

### 2.3 Explanation

**Differences between sizes.** With n and k fixed, a bigger m means a smaller fraction of bits set, and a false
positive needs all k positions of a query to hit set bits. Going from 5 to 10 bits per item cut the rate from about
14% to under 1%. Going to 20 bits per item made it about 0.02%. Each doubling of m halves kn/m, which lowers the
fraction of set bits, and that fraction is raised to the k-th power, so the rate drops much faster than m grows. What
matters is the ratio m/n, not m on its own. The
rows with m/n = 10 (640/64, 6400/640, 64000/6400) all have the same formula value, 0.82%, and measured 0.83%, 0.76%
and 0.76%.

**Choosing k.** At m = 640 the measured rate is lowest around k = 5 to 7, which matches k* = 6.93. Fewer hashes means
each query checks too few bits (k = 1: about 1 in 10 queries hit). More hashes fill the filter too much (k = 14 sets
491 of 640 bits). At m = 320, k = 3 and k = 4 are almost the same because k* = 3.47 is between them. This is why the
similarity filters use m = 10n with k = 7: that is the optimum for 10 bits per item.

**Measured against formula.** The formula is an average over all possible filters. Our test builds one filter with
one set of keys, so two things can move the measured value away from it:

1. *How many bits really got set.* The formula assumes m(1 − e^(−kn/m)) set bits. Our m = 320 filter got 249 instead
   of 241. That is only 3% more, but a false positive needs all 7 bits set, so the rate goes up about (249/241)^7 ≈
   1.26 times. (249/320)^7 = 17.27%, which is close to the 17.54% we measured. So this filter was a bit unlucky, and
   the formula itself was not wrong. The same effect explains k = 14 at m = 640 (491 bits set instead of 482). Small
   filters show this effect most, because a few extra bits are a larger share of m. With m = 640 the bit count came
   out almost exactly as expected (322 against 322.2) and so did the rate (0.83% against 0.82%).
2. *Random noise in the queries.* With 10,000 queries at a true rate p, the count varies by about √(10000·p(1 − p)).
   At p = 0.82% that is ±9 queries, or ±0.09 percentage points, so 0.76% and 0.83% are both normal. At m = 1280
   the formula expects about 2 false positives and we got 4. With such small counts, a difference of 2 is just noise.
   That table row would need far more queries to measure well.

The k = 1 row is the one case where the measured value is clearly **below** what the set bits predict: 64 of 640 bits
are set (10%), but only 8.63% of queries hit. With one hash, each query's position is just `fnv1a(x) mod 640`. Our
query strings `x0 … x9999` are very similar to each other, and FNV-1a does not spread them perfectly evenly over 640
slots. To check this, we ran 200,000 random 8-character strings against the same filter in the Python model, and they
hit 9.92% of the time, very close to 10%. With 7 hashes each query looks at 7 different positions, which evens this
out, so the k = 7 rows agree with the formula much better.

Finally, double hashing (h1 + i·h2 instead of k independent hash functions) means a query's positions are not fully
independent. In theory that raises the false-positive rate slightly. At our sizes the effect is too small to see
next to the two effects above: the m = 640, 6400 and 64000 rows are within noise of the formula.

---

## 3. Testing

- **Unit tests** (`tests/UnitTests.cpp`, 710 checks): every example in the spec's foundations section, such as the
  ring queue layout, hash map buckets and rehash, heap sequence, stable sort and the hash values. Also AVL rotations
  and 3,000 random insert/erase steps checked against a plain array, the exact B+ tree shapes from the spec
  for m = 3 and 4, 5,000 random B+ tree operations for each m = 3 to 7 checked against a table and the structure
  check, merges with fixed answers, and one deliberate corruption per checker invariant. The first test
  leaks one and then two allocations on purpose to check the tracker's `LEAK` line.
- **Script tests** (`tests/scripts/*.txt` → `tests/expected/*.out`, 63 scripts, plus 3 keyboard inputs, 2
  command-line cases and the fuzz replay, 69 in total). We wrote every expected file by hand from the spec before
  running the program. They cover each transcript in the spec and the error cases. Each one ends with the allocation
  report, which must say `0 live`.
- **Allocation tracker** (`Tracker.cpp`): global `operator new`/`delete` overrides count every allocation. A leak
  prints `LEAK: n live allocations` and makes the program exit with status 1.
- **Invariant checker** (`check on`, `Checker.cpp`): after every command it checks AVL balance, heights, sizes and
  parent links, the LineID maps, DAG acyclicity, depths and reference counts, B+ tree order, fill, depth, leaf links,
  separators and postings, Bloom filters (no false negatives), both graphs rebuilt from saved text, embed acyclicity
  and the blocklist counters.
- **Fuzzer** (`fuzz <seed> <count>`, `Fuzzer.cpp`): random valid commands from our own `Lcg`, written to
  `fuzz_<seed>.txt` before they run, with the checker on and the B+ order set to 3. Seeds 1, 42, 7 and 2026 with
  5,000 commands each, and seed 5 with 100,000, all finish with no invariant failure and 0 live allocations.
  Replaying a fuzz file gives the same output every time. Paths the fuzzer does not reach (we test them with scripts
  instead): `_restored` names, `ls` sort keys, relative paths with `..`, `fptest`, `run`, `similar` with k ≠ 3 and
  the 5,000-line limit.
- **Build checks**: g++ 16.2 with `-std=c++17 -Wall -Wextra -pedantic` at `-O0`, `-O2` and `-O3` gives zero warnings,
  and the full test suite also passes with the `-O0` build. clang++ was not installed on our machine. A grep-based
  check (Memory.md §8) confirms that no banned header, STL container, algorithm or smart pointer appears anywhere.

---

## Appendix: rubric walkthrough

Each row group from the marking scheme with the code that implements it and the tests that show it works. Script
names are in `tests/scripts/` (expected output in `tests/expected/`), and unit tests are functions in
`tests/UnitTests.cpp`.

| Rows | Area | Code | Tests |
|------|------|------|-------|
| 1–4 | build and code quality | `Makefile` (`strict` adds `-Werror`), one `.h`/`.cpp` per module, templates header-only | zero warnings at -O0/-O2/-O3; banned-code check; formatting audit of every file |
| 5–10 | foundations | `DynamicArray.h`, `RingQueue.h`, `Stack.h`, `HashMap.h` (+`HashSet`), `MinHeap.h`, `Sort.h`, `Hashing.cpp`, `TextUtils.cpp` | `testDynamicArray`, `testRingQueue`, `testStack`, `testHashMap`, `testMinHeap`, `testSort`, `testHashing`, `testTextUtils` |
| 11–14 | console, input checks, output | `Console.cpp` (prompt, ticks, scripts, `run`, answers), `CommandLine.cpp` (parsing, usage checks) | `testCommandLine`; `2_usage`, `2_run`, `2_ticks`, `2_breadcrumb`, `3b_ticks`, `4b_ticks`, `4b_reask`, `4b_eof`; keyboard inputs `2_keyboard`, `4b_keyboard`, `6b_keyboard`; `2_missing_script`, `2_two_arguments` |
| 15–20 | explorer | `Explorer.cpp` (N-ary tree, path table, bin), `FileCommands.cpp`, `Engine::moveToBin/emptyBin` | `2_navigation`, `2_ls`, `2_stars`, `2_props`, `2_bin`, `2_restore`, `2_limits`, `3b_props_ls`, `5b_bin` (bin hides search), `5c_heal` (bin hides links), `3c_refcount` (emptybin frees commits) |
| 21–25 | document text | `LineTree.cpp` (order-statistic AVL, `DocText`), `Operation.cpp`, `EditCommands.cpp` (`add insert edit delete show authors`) | `testLineTreeRotations`, `testLineTreeErase`, `testLineTreeEdgeCases`, `testLineTreeRandom`, `testOperations`, `testDocTextCopy`; `3b_ops`, `3b_show`, `3b_show_empty`, `3b_food`, `3b_line_limit`, `3b_errors` |
| 26–31 | staging, commits, history | `Document.h` (staging queue), `EditCommands::save/discard`, `CommitDag.cpp` (ref counts, cascade free, LCA), `HistoryCommands.cpp` (`log view fork common`) | `testCommitDag`, `testEditCommands`, `testCommonAncestor`, `testHistory`; `3b_staging`, `3b_staging_close`, `3c_history`, `3c_log_wide`, `3c_forkids`, `3c_common_many`, `3c_refcount`, `3c_errors` |
| 32–36 | merge | `Merger.cpp` (replay table, conflicts, remembered answers, atomic abort, merge commit) | `testMerge`, `testMergeConflicts`; `4a_example_a`, `4a_example_d`, `4a_note`, `4a_refusals`, `4b_example_b`, `4b_example_c_keep`, `4b_example_c_take`, `4b_abort`, `4b_eof`, `4b_limit`, `4b_remembered`, `4b_reask` |
| 37–38 | B+ tree | `BPlusTree.cpp` (split, borrow, merge, separators, prefix scan, purge) | `testBPlusTreeShapes` (spec dumps), `testBPlusTreePostings`, `testBPlusTreeRandom` (5,000 random ops for m = 3 to 7) |
| 39–41 | index, commit filters, search | `Engine::indexOp`, `CommitDag::createCommit/createMerge` (filters), `QueryCommands::search` | `testBloomFilter`, `testSearchIndex`; `5b_search`, `5b_staged`, `5b_merge`, `5b_bin`, `5b_errors` |
| 42–45 | link graph and embeds | `DocGraph.cpp` (lists, BFS, DFS cycle check, pending refs), `Engine::graphOp/findEmbedCycle`, `QueryCommands` (`backlinks related broken orphans`), embed expansion in `show` | `testDocGraph`, `testEngineGraphs`; `5c_links`, `5c_paths`, `5c_counts`, `5c_heal`, `5c_embed`, `5c_embed_more`, `5c_cycles`, `5c_review` |
| 46–48 | similarity, fptest | `Similarity.cpp`, `QueryCommands::fptest`, `Bloom.cpp` | `6a_similar`, `6a_similar_exact`, `6a_fptest`; this report's section 2 |
| 49–51 | blocklist | `Blocklist.cpp`, `CountingBloomFilter` in `Bloom.cpp`, `Engine::warnBlocked` | `testCountingBloom`, `testBlocklist`, `testEngineBlocklist`; `6a_block`, `6a_tokens`, `6a_merge`, `6a_review` |
| 52 | allocation tracker | `Tracker.cpp`, `main.cpp` (exit status 1 on a leak) | `testTracker` (LEAK line, singular and plural); every script ends with `0 live` |
| 53 | invariant checker | `Checker.cpp`, `Console::executeLine` (`check on/off`, failure stops the program) | `testCheckerCorruption`, `testCheckerMoreFailures`, `testCheckerEmbedsAndStop`; `6b_check`, `6b_all_features`, `6b_keyboard` |
| 54 | fuzzer | `Fuzzer.cpp`, `Console::fuzz` | `testFuzzer`; `6c_fuzz`; `run_tests.sh` replays `fuzz_40.txt` twice (`6c_replay`) |
| 55–65 | report | this file | section 1 (13 operations), section 2 (4 sizes, optimal k, k sweep, explanation) |

Two paths cannot be reached from a script, so only parts of them are tested. The first is `main`'s exit status 1
after a real leak: the program has no leak to show, so `testTracker` checks the report function instead. The second is
an invariant failure inside a fuzz run: it needs a corrupted engine, so the unit tests corrupt one on purpose and check
the same stop path.
