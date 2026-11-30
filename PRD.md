# PRD.md — PaperTrail (CS2001 Data Structures, Fall 2026 final project)

This is the working spec. It restates the course document in a form Claude Code can follow, keeps every required
output string, and fixes the gaps with team decisions (§6, referred to as D1, D2, …). Section numbers 2–5 follow the
course document, so rubric rows can be checked side by side. **The original PDF is not needed and should not be
opened during development.**

Transcripts: a line starting with a prompt (`root $`, `root > x.txt $`) is input echoed by a script run; every other
line is program output. As in the course document, most transcripts leave out the `staged …` lines; our expected test
files must include them.

---

## 1. Overview

PaperTrail is a terminal document explorer with built-in version control, written in C++ from scratch. Authors create
folders and text documents, edit them line by line, save versions (commits), fork a document into a branch and merge
branches back with conflict resolution. Every line remembers its author. A B+ tree index searches all documents,
`[[links]]` form a graph, `{{embed:…}}` shows one document inside another (no cycles allowed), a similarity checker
finds copied text, and a counting Bloom filter flags blocked words.

- One thread, one process, all data in memory, commands from the keyboard or a script file. Every run is reproducible.
- No live typing. Every change is a command such as `as alice edit 2 "New text."` acting on whole lines. "Several
  authors" are simulated by the `as <author>` prefix.
- Team of three. Deliverables: source code + report (§8). Marks: 220 (§9).

---

## 2. Concepts

### 2.1 Glossary
- **Document**: one named text file = ordered list of lines.
- **Author**: named user; each line records the author who last wrote it.
- **LineID**: unique 64-bit number given to a line when created (L1, L2, … one counter across all documents). A fork
  copies lines with the same IDs. Operations refer to LineIDs, never line numbers.
- **Operation (op)**: InsertLine, DeleteLine, EditLine. A commit is a queue of ops, not a snapshot.
- **Staging**: edits apply to the document immediately and are also queued until `save` turns them into a commit.
- **Commit**: the ops saved together, with parent commit(s). Commits form a DAG.
- **Fork**: a new document copied from another at its head commit; both then have separate heads in one shared DAG.
- **Merge**: replay one branch's ops onto another, with conflict rules.
- **LCA**: the deepest commit both heads descend from.

### 2.2 Tokens
- Letters are `A–Z`, `a–z`; digits `0–9`. Every other byte (space, punctuation, hyphen, apostrophe, underscore,
  brackets, any non-English letter such as `é`) is a separator.
- Scan left to right; a token is a maximal run of letters/digits, lowercased. Repeats are kept.
- Indexing, the blocklist and the similarity checker all tokenise the raw line text (link markup included).
- A line adds at most **one** index posting per distinct token.

| Line text | Tokens | Count |
|-----------|--------|-------|
| `Eggs, Flour!` | eggs flour | 2 |
| `Room 101` | room 101 | 2 |
| `Pay $5 by 5pm` | pay 5 by 5pm | 4 |
| `don't stop` | don t stop | 3 |
| `well-known` | well known | 2 |
| `snake_case` | snake case | 2 |
| `notes.txt` | notes txt | 2 |
| `See [[notes.txt]]` | see notes txt | 3 |
| `Café au lait` | caf au lait | 3 |
| `to be or not to be` | to be or not to be | 6 (4 distinct) |
| `--- !!! ---` | (none) | 0 |
| (empty line) | (none) | 0 |

### 2.3 Shingles
A shingle is w = 3 consecutive tokens joined by single spaces. The document's tokens are joined in line order first,
so shingles can span lines. `Eggs and flour.` + `Add milk.` → tokens `eggs and flour add milk` → shingles
`eggs and flour`, `and flour add`, `flour add milk`. Fewer than 3 tokens → no shingles.

### 2.4 False positives
A Bloom filter may say "probably present" for an item never added. With n items, m bits, k hashes the expected rate is
about (1 − e^(−kn/m))^k, smallest when k ≈ (m/n) ln 2.

### 2.5 Links, backlinks, embeds
`[[name]]` links to another document; a backlink is the reverse view. `{{embed:name}}` displays another document's text
in place. `See [[notes.txt]]` in menu.txt is a link menu.txt → notes.txt, so menu.txt is a backlink of notes.txt.

---

## 3. Global rules

### 3.1 Limits and constraints
- At most **50 documents** (forks and documents in the recycle bin count) and **5,000 lines per document**. An operation
  that would exceed a limit is rejected with an error and changes nothing.
  - `new x.txt` / `fork a.txt b.txt` at 50 → `error: limit of 50 documents reached`. A binned document still counts
    until `emptybin` (rm alone does not make room).
  - A 5,001st line → `error: limit of 5000 lines per document reached`.
- C++, manual memory management. **No STL containers or algorithms, no smart pointers.** `std::string` and `iostream`
  are allowed (full restriction list: Memory.md).
- Single-threaded, no sockets, standard input/output only; files are read only to run scripts (and `fuzz` writes its
  command file, as required in §5.12).

### 3.2 Names, text and syntax
- **Names** (files, folders): 1–32 chars from letters, digits, `.`, `_`, `-`. No spaces, no `/`. Unique within a folder,
  case-sensitive. Extension = text after the last dot (empty if none). `.` and `..` are not valid names (D4).
- **Paths** use `/`. `/university/notes.txt` is absolute; anything else starts in the current folder; `..` = parent.
- **Authors**: 1–16 letters or digits.
- **Line text**: 0–200 characters, in double quotes; `\"` is a literal quote; a backslash is special only before a quote.
- **Links/embeds**: `[[notes.txt]]` / `{{embed:notes.txt}}` name a document in the same folder as the document that
  contains them; `[[/university/notes.txt]]` is absolute.
- **Errors**: a failed command prints `error: <reason>` and changes nothing. Wording in this PRD is exact.

| Rule | Works | Fails |
|------|-------|-------|
| Names | `notes.txt`, `my_notes-2.md`, `README` | `notes@home.txt`, a name with a space or `/`, empty, 33 chars → `error: invalid name "<name>"` |
| Case/duplicates | `Notes.txt` and `notes.txt` can share a folder | creating `notes.txt` twice → `error: notes.txt already exists in /university` |
| Extension | `notes.txt` → `.txt`; `archive.tar.gz` → `.gz`; `README` → none | – |
| Authors | `alice`, `Bob7` (≠ `bob7`) | `bob-1`, empty, 17 chars → `error: invalid author "bob-1"` |
| Line text | `"Hello."`, `""`, `"She said \"hi\"."` stores `She said "hi".` (14 chars), `"C:\temp"` stores `C:\temp` | > 200 chars → `error: line text is longer than 200 characters`; no closing quote → `error: text must be inside double quotes` |
| Paths from /university/assignments | `notes.txt` = /university/assignments/notes.txt; `../notes.txt` = /university/notes.txt; `..` = /university; `/notes.txt` in root | `cd ..` in root → `error: already at the root`; `cd missing` → `error: missing does not exist` |
| Links in /food/menu.txt | `[[recipes.txt]]` = /food/recipes.txt; `[[/university/notes.txt]]` absolute; `{{embed:sauces.txt}}` = /food/sauces.txt; `[[ghost.txt]]` is a link, unresolved until ghost.txt exists | plain text, not links: `[[my notes]]`, `[[../x.txt]]`, `[recipes.txt]` |

### 3.3 IDs and determinism
- IDs come from monotonic counters, never reused: files `F1, F2, …`; commits `c1, c2, …`; lines `L1, L2, …`.
  Folders have no ID. Each new document's root commit takes the next commit ID.
- Time is read only through `now()`: a counter that goes up by one per command line executed ("ticks", e.g. `t=14`).
- Every tie-break is deterministic. Fuzzer RNG: `state = (state × 1103515245 + 12345) mod 2^31`.
- Hashes: integer keys `hash(id) = (id × 2654435761) mod 2^32`; strings FNV-1a 32-bit (start 2166136261; per byte:
  XOR, multiply by 16777619, mod 2^32). Bloom filters: `h1 = FNV-1a(token)`, `h2 = djb2(token) | 1` (djb2: start 5381,
  `h = h×33 + byte`, kept mod 2^32 — D53), `position(i) = (h1 + i·h2) mod m` in 64-bit arithmetic.

### 3.4 Ticks
Every command line read counts, **including failed ones**. Blank lines, `#` comment lines and merge-prompt answer lines
do not.
```
root $ new notes.txt                  t=1
root $ open notes.txt                 t=2
root > notes.txt $ as alice add "Hi." t=3
root > notes.txt $ save               t=4  (c2 gets tick 4)
root > notes.txt $ save               t=5  (nothing to save; tick still advances)
```

### 3.5 What follows what
| Structure | Follows | Changes on |
|-----------|---------|-----------|
| Document text (AVL tree), LineID map | working text | every add, insert, edit, delete, discard |
| Blocklist warnings, `show`, similarity scan | working text | read at the moment of the command |
| B+ tree index, commit Bloom filters, link graph, embed graph | saved text | save, merge, fork, rm, restore, emptybin |

Example: Bob edits line 2 to add "maple" but has not saved: `show` shows it and the blocklist would flag it, but
`search maple` finds nothing until `save`.

---

## 4. Console and command reference

### 4.1 Prompt
Breadcrumb + `$ `. Breadcrumb = path from `root` to the current folder plus the open document, segments joined by
` > `. Let W = 40. If the full string is ≤ 40 characters show it; otherwise `root > ... > ` followed by as many
trailing segments as fit in 40 characters total (at least the last one, even if longer).
```
full (61):  root > university > assignments > project > final > draft.txt
shown (40): root > ... > project > final > draft.txt         ("assignments" would make 54)
full (52):  root > university > a_long_name_of_exactly_32_chars_
shown (45): root > ... > a_long_name_of_exactly_32_chars_
```

### 4.2 Commands
Commands are lowercase (case-sensitive). Wrong number of arguments → `error: usage: <syntax>`; unknown first word →
`error: unknown command "frobnicate"`.

| Command | Usage string (after `error: usage: `) | Does |
|---------|------|------|
| `pwd` | `pwd` | print current folder path (`/` at root) |
| `cd <path>` | `cd <path>` | change folder; closes the open document |
| `ls [key] [dir]` | `ls [name\|modified\|size\|ext] [asc\|desc]` | list folder |
| `mkdir <name>` | `mkdir <name>` | create folder (prints nothing) |
| `new <name>` | `new <name>` | create document |
| `open <name>` | `open <name>` | make a document current |
| `star <name>` / `unstar <name>` | `star <name>` / `unstar <name>` | mark / unmark a file |
| `props <name>` | `props <name>` | file properties |
| `rm <name>` | `rm <name>` | move file or folder to the bin |
| `bin` | `bin` | list the bin |
| `restore <n>` | `restore <n>` | restore bin item n |
| `emptybin` | `emptybin` | delete the bin permanently |
| `as <a> add "text"` | `as <author> add "text"` | append a line |
| `as <a> insert <n> "text"` | `as <author> insert <n> "text"` | new line becomes line n |
| `as <a> edit <n> "text"` | `as <author> edit <n> "text"` | replace line n |
| `as <a> delete <n>` | `as <author> delete <n>` | delete line n |
| `as <a> embed <name>` | `as <author> embed <name>` | append `{{embed:name}}` after a cycle check |
| `as` with missing/unknown action | `as <author> add\|insert\|edit\|delete\|embed ...` | (D18) |
| `show` | `show` | numbered lines with authors + status line |
| `authors` | `authors` | lines per author |
| `save` / `discard` | `save` / `discard` | commit staged ops / undo them |
| `log` | `log` | first-parent history of the open document |
| `view <commit>` | `view <commit>` | text at an older commit |
| `fork <doc> <new-name>` | `fork <doc> <new-name>` | copy a document into a branch |
| `common <doc1> <doc2>` | `common <doc1> <doc2>` | lowest common ancestor |
| `merge <incoming> into <current>` | `merge <incoming> into <current>` | merge one branch into another |
| `search <word>` / `search <prefix>*` | `search <word> or search <prefix>*` | search all documents |
| `backlinks` | `backlinks` | incoming links of the open document |
| `related <h>` | `related <h>` | documents within h links (BFS) |
| `broken` / `orphans` | `broken` / `orphans` | link queries |
| `similar <k> [percent]` | `similar <k> [percent]` | top k similar pairs (default 80) |
| `block <w>` / `unblock <w>` / `blocked` | `block <word>` / `unblock <word>` / `blocked` | blocklist |
| `fptest <bloom\|counting> <m> <k> <n>` | `fptest <bloom\|counting> <m> <k> <n>` | false-positive experiment |
| `check on\|off` | `check on\|off` | invariant checker |
| `fuzz <seed> <count>` | `fuzz <seed> <count>` | seeded fuzzer |
| `run <file>` | `run <file>` | run a script, return to the prompt |
| `exit` | `exit` | free everything, print reports, quit |

### 4.3 Parsing
- Split on spaces (runs of spaces count as one) up to the first `"`. From that quote, the text runs to the first
  unescaped `"`; `\"` becomes `"`, every other backslash stays. Only spaces may follow the closing quote (else usage
  error, D20). A quote that never closes → `error: text must be inside double quotes`. Text where none is expected →
  usage error.
- Text commands with words but no quote (`as alice add Hi.`) → `error: text must be inside double quotes`; with nothing
  at all (`as alice add`) → usage error.
- A number argument must be digits only; anything else → usage error (D19). Strip a trailing `\r` from every line.

### 4.4 Scripts
- `papertrail script.txt` runs the script, then behaves as if `exit` was typed (allocation report). `run <file>` returns
  to the prompt.
- One command per line. Blank lines and lines starting with `#` are skipped silently (no echo, no tick) (D51).
- Each command is echoed after its prompt before it runs. A failed command is reported and the script continues.
- A merge conflict prompt takes its answer from the next line (echoed after the prompt; no tick). If the script ends
  while a merge waits, the merge is aborted.

Script `food.txt`:
```
# build a tiny document
mkdir food
cd food
new menu.txt
open menu.txt
as alice add "Soup of the day."
save
```
`papertrail food.txt` prints:
```
root $ mkdir food
root $ cd food
root > food $ new menu.txt
created menu.txt (F1)
root > food $ open menu.txt
root > food > menu.txt $ as alice add "Soup of the day."
staged InsertLine(L1)
root > food > menu.txt $ save
saved c2 (1 op)
allocations: 4217 made, 4217 freed, 0 live
```
(Allocation counts differ per implementation; `0 live` must not.)

### 4.5 Argument check order (D17)
usage (argument count/shape) → `no document is open` → author validity → text quoting/length → number range →
limits → name validity/existence → cycle checks. Per-command orders that differ are in §6.

---

## 5. What to build

### 5.1 Foundations (hand-written, unit-tested)

**Dynamic array** — doubles when full (push O(1) amortised). Backs adjacency lists, the heap and the stack.
```
capacity 4, size 4: [a b c d]
push e -> allocate capacity 8, copy 4 items, write e at index 4
capacity 8, size 5: [a b c d e _ _ _]
```
**Ring queue** — growable indexable circular buffer: push, pop, get(i) (i-th from the front), size. Doubles when full,
never overwrites. Commits and staging use push/get; BFS uses push/pop.
```
before: capacity 4, head = 2, size 4, slots [op3 op4 op1 op2]   front-to-back op1 op2 op3 op4 (get(0) is slot 2)
push op5 -> full: allocate capacity 8, copy in front-to-back order
after:  capacity 8, head = 0, size 5, slots [op1 op2 op3 op4 op5 _ _ _]
```
**Stack** — LIFO on the dynamic array. Used by DFS, commit replay, merge.
```
view c4: push c4, push c2, push c1 (c1 on top); pop c1 (no ops), pop c2 (three inserts), pop c4 (one insert)
```
**Hash map** — separate chaining, new entries at the end of the chain; when size/buckets becomes strictly greater than
0.75 after an insert, double the buckets and reinsert everything. Maps FileID and CommitID to pointers, absolute path to
node, LineID to AVL node; reused as an exact set (shingles, blocked words, merge sets).
```
hash(id) = (id x 2654435761) mod 2^32, bucket = hash mod buckets   (8 buckets; lines L1-L5 and L9)
L1: hash 2654435761 -> bucket 1     L9: hash 2415085369 -> bucket 1     bucket 1: L1 -> L9 -> null
6 entries / 8 buckets = 0.75, not above the limit -> no rehash
add L10: hash 774553834 -> bucket 2, end of chain L2 -> L10
7 / 8 = 0.875 > 0.75 -> grow to 16, reinsert: L1 -> 1, L9 -> 9, L2 -> 2, L10 -> 10
```
(2654435761 mod 16 = 1, so for 8 or 16 buckets the bucket is simply id mod 8 or mod 16.)

**Bounded min-heap** — keeps the k largest scores; root = smallest of them. k = 3, scores 0.10, 0.71, 0.05, 0.40, 0.92:
```
push 0.10, 0.71, 0.05 (swap up)      [0.05 0.71 0.10]
0.40 > root 0.05: replace, sift down [0.10 0.71 0.40]
0.92 > root 0.10: replace, sift down [0.40 0.71 0.92]   result: 0.92, 0.71, 0.40
```
**Stable sort** — own merge or insertion sort. Equal items keep their order; descending reverses the comparison, not the
list. Names compare case-insensitively.
```
creation order: notes.txt, draft.txt, data.csv, todo.md
by extension asc: data.csv, todo.md, notes.txt, draft.txt   (notes.txt stays ahead of draft.txt)
```

### 5.2 The explorer: N-ary tree, path table, sort, recycle bin
Folder tree: each node has name, type, parent and children in creation order; file nodes also have a FileID. A hash map
from absolute path to node (path table) makes open and link resolution O(1) expected.

#### 5.2.1 Navigation
```
root $ mkdir university
root $ cd university
root > university $ mkdir assignments
root > university $ new notes.txt
created notes.txt (F1)
root > university $ new notes.txt
error: notes.txt already exists in /university
root > university $ cd assignments
root > university > assignments $ new draft.txt
created draft.txt (F2)
root > university > assignments $ cd ..
root > university $ pwd
/university
```
- Every new document starts with a root commit (no ops, depth 0). `new` only creates; `open` makes it current.
- `cd` closes the current document without saving or discarding.
- A 51st document → `error: limit of 50 documents reached`.
```
root > university $ new notes@home.txt
error: invalid name "notes@home.txt"
root > university $ cd missing
error: missing does not exist
root > university $ cd notes.txt
error: notes.txt is not a folder
root > university $ open assignments
error: assignments is a folder, not a document
root > university $ new
error: usage: new <name>
root > university $ cd /
root $ cd ..
error: already at the root
root $ as alice add "Hi."
error: no document is open
```

#### 5.2.2 Breadcrumb — see §4.1.

#### 5.2.3 File properties
Size = sum of line lengths in bytes + one byte per line. Last modified = tick of the last save (or merge), or of
creation if never saved. Lines `Buy milk.` (9), `Call mom.` (9), `Read chapter 4.` (15) → 9 + 9 + 15 + 3 = 36 bytes.
```
root > university $ props notes.txt
name: notes.txt
extension: .txt
lines: 3
size: 36 bytes
last modified: t=9
starred: yes
```
`props` on a folder → `error: only files have properties`. No extension → `extension: (none)` (D9).

#### 5.2.4 Stars and sorting
Order: starred files first (in the active sort), then folders (A to Z), then the other files in the active sort. Default
sort `name asc`. Folder /university contains, in creation order: assignments/, notes.txt (starred), report.md,
data.csv, todo.txt, ideas.txt.
```
root > university $ ls
* notes.txt        3 lines    36 B  t=9
  assignments/
  data.csv         5 lines    75 B  t=3
  ideas.txt        3 lines    48 B  t=11
  report.md        8 lines   210 B  t=15
  todo.txt         4 lines    61 B  t=12
```
Unstarred files under other sorts (notes.txt always first):
- `ls size desc`: report.md (210), data.csv (75), todo.txt (61), ideas.txt (48)
- `ls modified desc`: report.md (t=15), todo.txt (t=12), ideas.txt (t=11), data.csv (t=3)
- `ls ext asc`: data.csv, report.md, todo.txt, ideas.txt (both .txt keep creation order)

Column format: Architecture §8.2. Only files can be starred.
```
root > university $ star report.md
root > university $ star report.md
error: report.md is already starred
root > university $ unstar report.md
root > university $ unstar report.md
error: report.md is not starred
```
`star` on a folder → `error: only files can be starred`.

#### 5.2.5 Recycle bin
`rm` detaches a file or folder (with everything inside) and attaches it under the Recycle Bin node, remembering its
original parent and name. Bin numbers come from a counter that is never reused. Binned documents still count toward 50
but disappear from listings, search, link queries, the similarity scan and blocklist warnings. `rm` is refused for a
document with staged changes: `error: <doc> has staged changes; save or discard first`.
`restore <n>` re-attaches the item to its original parent; if that folder is not available it goes to `/`; if the name
is taken, `_restored` is inserted before the extension (repeated until unique). `emptybin` deletes everything in the bin
permanently: AVL trees, hash entries, index postings and commit references are freed.
```
root > university > assignments $ rm draft.txt
moved draft.txt to the recycle bin as item 1
root > university > assignments $ cd ..
root > university $ rm assignments
moved assignments/ to the recycle bin as item 2
root > university $ bin
1  draft.txt      from /university/assignments
2  assignments/   from /university   (0 documents)
root > university $ restore 1
restored /draft.txt (its folder /university/assignments is not available)
```
If /draft.txt had existed, item 1 would come back as /draft_restored.txt. A restore into the original folder prints just
the path, e.g. `restored /university/notes.txt`.
```
(variant: /draft.txt already exists in the root)
root > university $ restore 1
restored /draft_restored.txt (its folder is not available; draft.txt was taken)
root > university $ restore 7
error: the bin has no item 7
root > university $ bin
2  assignments/   from /university   (0 documents)
root > university $ emptybin
emptied the bin: 1 item deleted permanently, 0 documents freed
root > university $ bin
the bin is empty
```
(The bin listing uses the aligned format for every listing — D16.) Fourth restore form (original folder, name taken):
`restored /university/notes_restored.txt (notes.txt was taken)` (D12).

### 5.3 Document text: order-statistic AVL tree, LineIDs, operations, authors

#### 5.3.1 The order-statistic AVL tree
In-order sequence = line order. Each node: LineID, text, author (last writer), left/right/parent, height, subtree
size. Operations: insert after a node, erase, `select(k)` (node at line k), `rank(node)` (its line number), all
O(log N). Every rotation updates heights, sizes and parent pointers.

Adding A, B, C: after A, B the tree is A (size 2) with right child B; adding C makes A right-heavy → rotate left at A →
B (3) with children A (1) and C (1).
```
select(3): at root B, left size 1, 3 > 1 + 1 -> go right with k = 3 - 2 = 1. At C left size 0 and k = 0 + 1 -> C.
rank(C):   size(C.left) + 1 = 1; C is B's right child -> add size(B.left) + 1 = 2. rank(C) = 3.
```
**Insert after a node** (no keys): `insert 2` puts the new line right after line 1. If the anchor has no right child the
new node becomes its right child; otherwise it becomes the left child of the leftmost node in the anchor's right subtree.
Then walk up, update heights and sizes, rebalance. Example: A (size 2) with right child C; `as bob insert 2 "B"` → B
becomes C's left child; A right-heavy and C left-heavy → right-left double rotation:
```
step 1, rotate right at C:  A(3) -> B(2) -> C(1)      sizes: C = 1, B = 1 + 0 + 1 = 2, A = 1 + 0 + 2 = 3
step 2, rotate left at A:   B(3) with A(1), C(1)      sizes: A = 1, B = 1 + 1 + 1 = 3
```
**Erase with a single rotation, sizes all the way up**: lines A B C D E balanced as D(5){B(3){A,C}, E}. `delete 5`
removes E → D(4) left-heavy (heights 2 and 0), B balanced → one right rotation at D → B(4){A(1), D(2){C(1)}}. Subtree
height 3 before and after; an ancestor's size would still drop by one. Erase of a node with two children must rebalance
correctly too.

#### 5.3.2 LineIDs and the LineID map
One global counter. Each document has a hash map LineID → AVL node (find O(1), line number O(log N)). A fork copies
lines with the same LineIDs.
```
notes.txt holds L1 "A.", L2 "B.", L3 "C."; next free is L4
new recipes.txt, open it, as alice add "Hi."            -> the line is L4
fork notes.txt zed.txt, open zed.txt, as bob insert 1 "Z." -> Z. is L5
zed.txt: 1 Z. (L5)  2 A. (L1)  3 B. (L2)  4 C. (L3)
EditLine(L2, ...) on zed.txt: map -> node of L2, rank 3;  on notes.txt: rank 2
```

#### 5.3.3 Operations and how commands create them
- `InsertLine(newLineID, anchorLineID, text, author)` — after the anchor; anchor 0 = top.
- `DeleteLine(lineID, prevLineID, oldText, oldAuthor)` — prevLineID = line directly above at deletion time (0 if none).
  We also keep the deleting author for `log` (D24).
- `EditLine(lineID, oldText, newText, oldAuthor, author)` — replaces the whole line.

The console turns a line number into a LineID with `select`. Starting each time from L1 "A.", L2 "B.", L3 "C." (alice),
next free L4:

| Command | Operation |
|---------|-----------|
| `as bob add "D."` | `InsertLine(L4, L3, "D.", bob)` |
| `as bob insert 1 "Z."` | `InsertLine(L4, 0, "Z.", bob)` |
| `as bob insert 3 "Y."` | `InsertLine(L4, L2, "Y.", bob)` |
| `as bob edit 2 "B2."` | `EditLine(L2, "B.", "B2.", alice, bob)` |
| `as bob delete 2` | `DeleteLine(L2, L1, "B.", alice)` |

Every op has an inverse: Insert ↔ Delete (prevLineID as the anchor), Edit swaps old and new. `insert n` accepts 1 to
lines + 1 (the last is the same as add); `edit` and `delete` accept 1 to lines. Success prints
`staged <Operation>(<LineID>)`.
```
root > notes.txt $ as bob insert 4 "Last."      (3 lines; same as add)
staged InsertLine(L4)
root > notes.txt $ as bob insert 6 "Oops."
error: cannot insert at line 6 (the document has 4 lines; use 1 to 5)
root > notes.txt $ as bob delete 9
error: line 9 does not exist (the document has 4 lines)
```

#### 5.3.4 Authors and show
The author of a line is the author of the last InsertLine or EditLine that touched it. `authors` counts lines per author
in one pass, in order of first appearance in the document.
```
root > notes.txt $ show
1 [alice] Buy milk.
2 [bob] Call mom.
3 [carol] Read chapter 4.
4 [alice] Pay rent.
notes.txt | head c1 | 4 lines | staged 4 | links out 0 | backlinks 0 | blocked 0
root > notes.txt $ authors
alice 2 lines
bob 1 line
carol 1 line
```
Status line: name, head commit, line count, staged-op count, links out, backlinks, number of lines containing a blocked
word (D35). Empty document: `show` prints only the status line; `authors` prints nothing.
```
root > blank.txt $ show
blank.txt | head c1 | 0 lines | staged 0 | links out 0 | backlinks 0 | blocked 0
```

### 5.4 Staging, save and discard
Edits apply to the AVL tree at once and are pushed on the document's staging queue. `save`:
- creates a commit: parent = old head, depth = parent depth + 1, current tick, the staged queue (now immutable);
- advances the head; updates reference counts;
- updates the B+ tree index, the commit's Bloom filter, the link graph and the embed graph from the saved ops;
- sets last-modified to the current tick; prints `saved cN (k op/ops)`.

`discard` applies the inverse of each staged op in reverse order and empties the queue; derived structures are
untouched. `fork` and `merge` are refused while a document has staged changes. Nothing staged → `nothing to save` /
`nothing to discard` (no commit).
```
root > notes.txt $ save
saved c2 (4 ops)
root > notes.txt $ as alice edit 1 "Buy oat milk."
root > notes.txt $ as alice delete 2
root > notes.txt $ discard
discarded 2 staged ops
```
(discard re-inserts L2 "Call mom." as bob after L1, then L1 goes back to "Buy milk."; text equals c2 again.)
Closing a document (`cd`, or `open` on another) neither saves nor discards; staged ops stay. `exit` does not save.
```
root > university > notes.txt $ as alice add "Pay rent."
root > university > notes.txt $ cd assignments
root > university > assignments $ cd ..
root > university $ open notes.txt
root > university > notes.txt $ show
...
4 [alice] Pay rent.
notes.txt | head c2 | 4 lines | staged 1 | links out 0 | backlinks 0 | blocked 0
root > university > notes.txt $ discard
discarded 1 staged op
root > university > notes.txt $ discard
nothing to discard
```

### 5.5 Commit DAG, history, view, fork, common ancestor
Each commit stores: CommitID, parent1, parent2 (merge commits only), tick, depth (1 + larger parent depth; root 0), op
queue, Bloom filter, reference count (child commits + document heads). At count 0 the commit is freed and its parents'
counts drop, cascading. A hash map maps CommitID → commit.

- **fork**: new document (new FileID) in the same folder: deep copy of the source's AVL tree, same LineIDs, same head
  commit, copies of its index postings and graph edges, new name unique in that folder. Prints
  `created <new> (Fn) as a fork of <src> at cN`.
- **log**: first-parent chain from head to root (format Architecture §8.4).
- **view <commit>**: text at a commit on the open document's first-parent chain: walk parents pushing each commit on a
  stack, pop oldest-first and apply ops to an empty tree. Prints `view cN (read-only, k lines)` then numbered lines.
- **common <doc1> <doc2>**: stamp every ancestor (through all parents) of each head with a per-traversal stamp; among
  commits stamped by both, the LCA is the deepest, ties → lowest CommitID. "Ahead" = commits stamped by one head only.
```
root $ new recipes.txt
created recipes.txt (F1)
root $ open recipes.txt
root > recipes.txt $ as alice add "Pancakes need eggs and flour."
root > recipes.txt $ as bob add "Serve with honey."
root > recipes.txt $ as alice add "Cook five minutes per side."
root > recipes.txt $ save
saved c2 (3 ops)
root > recipes.txt $ fork recipes.txt vegan.txt
created vegan.txt (F2) as a fork of recipes.txt at c2
root > recipes.txt $ open vegan.txt
root > vegan.txt $ as carol edit 2 "Serve with maple syrup."
root > vegan.txt $ as carol insert 4 "Top with berries."
root > vegan.txt $ save
saved c3 (2 ops)
root > vegan.txt $ open recipes.txt
root > recipes.txt $ as alice add "Best served warm."
root > recipes.txt $ save
saved c4 (1 op)
```
LineIDs: L1–L3 first lines, L4 Carol's insert, L5 Alice's add. DAG: c1 (root, depth 0) → c2 (depth 1, fork point) →
c3 (carol, depth 2, head of vegan.txt) and c4 (alice, depth 2, head of recipes.txt).
```
root > recipes.txt $ log
c4  t=14  depth 2  ops 1  authors alice
c2  t=6   depth 1  ops 3  authors alice, bob
c1  t=1   depth 0  root
root > recipes.txt $ view c2
view c2 (read-only, 3 lines)
1 [alice] Pancakes need eggs and flour.
2 [bob] Serve with honey.
3 [alice] Cook five minutes per side.
root > recipes.txt $ view c3
error: c3 is not in the first-parent history of recipes.txt
root > recipes.txt $ common recipes.txt vegan.txt
common ancestor: c2 (depth 1)
recipes.txt is 1 commit ahead (c4)
vegan.txt is 1 commit ahead (c3)
```
No shared commit → `error: notes.txt and recipes.txt share no common ancestor`.
Reference counts here: c1 = 1 (child c2), c2 = 2 (children c3, c4), c3 = 1 (head of F2), c4 = 1 (head of F1). Bin
recipes.txt + emptybin: c4 → 0 and freed, c2 → 1. Same for vegan.txt: c3 freed, then c2, then c1. All four freed.

### 5.6 Merge and conflict resolution
`merge <incoming> into <current>` changes the target (`<current>`). Refused if either document has staged changes or is
in the bin. Runs on a working copy of the target's tree, so aborting or failing just frees the copy.

#### 5.6.1 Steps
1. **Up to date / LCA**: find the LCA as in §5.5. If the incoming head is already an ancestor of the target head →
   `already up to date`, stop. No common ancestor → error.
2. **Incoming ops**: walk the incoming head's first-parent chain until a commit that is an ancestor of the target head;
   push those commits on a stack so they replay oldest-first; read each op queue with `get(i)` (never pop). (First
   parents are enough: a merge commit already contains the translated ops it applied.)
3. **Target touched set**: walk the target head's first-parent chain until an ancestor of the incoming head; put every
   LineID touched by an EditLine or DeleteLine in a hash map.
4. **Replay** each incoming op on the working copy (§5.6.3).
5. **Finish**: result > 5,000 lines → abort. Else swap the working tree in and create a merge commit: parent1 = old
   target head, parent2 = incoming head, depth = 1 + larger parent depth, ops = only the ops actually applied
   (including restores), each recorded with the old text taken from the working copy at replay time. Bloom filter =
   bitwise OR of both parents' filters + tokens of the applied ops. Index and graphs updated from those ops. Each
   parent's reference count goes up by one.

#### 5.6.2 The replay table (course document)
| Incoming op | Situation | Result |
|-------------|-----------|--------|
| InsertLine | newLineID already exists | Skip |
| InsertLine | anchor exists, or is 0 | Insert directly after the anchor (or at the top), ahead of lines the target already placed there |
| InsertLine | anchor missing (deleted on target) | Append at the end, add a note to the report |
| DeleteLine | line already missing | Skip |
| DeleteLine | target edited the line | Conflict |
| DeleteLine | otherwise | Apply |
| EditLine | newText equals the current text | Skip |
| EditLine | line missing and not in the touched set | Skip |
| EditLine | line deleted on target | Conflict |
| EditLine | target edited it, current text equals newText | Skip |
| EditLine | target edited it, text differs | Conflict |
| EditLine | otherwise | Apply |

#### 5.6.3 Decision procedure we implement (same table, written as code order)
```
InsertLine(id, anchor):  id exists -> skip
                         anchor == 0 or exists -> insert after anchor, applied
                         else -> append at end, applied + noted, print the note
DeleteLine(id):          id missing -> skip
                         touched.edited(id) -> CONFLICT (delete vs edit)
                         else -> apply
EditLine(id, new):       id exists:  text == new -> skip
                                     touched.edited(id) -> CONFLICT (edit vs edit)
                                     else -> apply
                         id missing: touched.deleted(id) -> CONFLICT (edit vs delete)
                                     else -> skip
CONFLICT: remembered answer for id? use it silently (keep -> kept, take -> applied)   (D29)
          else prompt; abort -> stop the merge
take:  edit vs edit   -> EditLine with old = working copy text/author
       delete vs edit -> DeleteLine with prev = line above in the working copy
       edit vs delete -> re-insert id with the incoming text and author after the target DeleteLine's prevLineID,
                         or at the end if that line is gone; recorded as InsertLine (D32)
keep:  nothing applied, counted as kept
```

#### 5.6.4 Conflicts
The merge pauses, prints both versions and reads one answer line (keyboard or next script line): `keep` (target's
version), `take` (incoming version) or `abort` (free the working copy, change nothing). The answer is remembered per
LineID for the rest of this merge. Any other answer prints `choose keep, take or abort: ` and asks again.
```
conflict on L1 (edit vs edit)
  current : "Pancakes need eggs, flour and milk."
  incoming: "Pancakes need flax and flour."
choose keep or take (or abort):
```
A deleted side prints `(deleted)` instead of a quoted text. Final report:
`merged <incoming> into <current> as cN: A applied, S skipped, K kept, N noted`.

All four examples start from §5.5's fork at c2: L1 "Pancakes need eggs and flour." (alice), L2 "Serve with honey."
(bob), L3 "Cook five minutes per side." (alice).

**Example A — clean merge (history of §5.5):**
```
root > recipes.txt $ merge vegan.txt into recipes.txt
merged vegan.txt into recipes.txt as c5: 2 applied, 0 skipped, 0 kept, 0 noted
```
LCA c2; incoming stack [c3]; touched set empty. EditLine(L2) applies; InsertLine(L4, L3) goes right after L3, ahead of
L5. Result: 1 [alice] Pancakes need eggs and flour. / 2 [carol] Serve with maple syrup. / 3 [alice] Cook five minutes
per side. / 4 [carol] Top with berries. / 5 [alice] Best served warm. c5: parent1 c4, parent2 c3, depth 3.
```
root > recipes.txt $ log
c5  t=15  depth 3  ops 2  merges c3  authors carol
c4  t=14  depth 2  ops 1  authors alice
c2  t=6   depth 1  ops 3  authors alice, bob
c1  t=1   depth 0  root
```
**Example B — two conflicts.** After the fork, vegan.txt: carol `edit 1 "Pancakes need flax and flour."`, `delete 3`,
save (c3). recipes.txt: alice `edit 1 "Pancakes need eggs, flour and milk."`, `edit 3 "Cook four minutes per side."`,
save (c4). Touched set {L1, L3}. Script:
```
merge vegan.txt into recipes.txt
take
keep
```
prints:
```
root > recipes.txt $ merge vegan.txt into recipes.txt
conflict on L1 (edit vs edit)
  current : "Pancakes need eggs, flour and milk."
  incoming: "Pancakes need flax and flour."
choose keep or take (or abort): take
conflict on L3 (delete vs edit)
  current : "Cook four minutes per side."
  incoming: (deleted)
choose keep or take (or abort): keep
merged vegan.txt into recipes.txt as c5: 1 applied, 0 skipped, 1 kept, 0 noted
```
Result: 1 [carol] Pancakes need flax and flour. / 2 [bob] Serve with honey. / 3 [alice] Cook four minutes per side.
c5 records `EditLine(L1, old = "Pancakes need eggs, flour and milk.", new = "Pancakes need flax and flour.")` (old text
from the working copy). A second incoming edit of L1 would apply silently (L1 = take remembered).

**Example C — edit vs a deleted line.** vegan.txt: carol `edit 2 "Serve with maple syrup."`, `insert 3 "Add vanilla."`
(L4, anchor L2), save (c3). recipes.txt: alice `delete 2`, save (c4). Touched {L2 (delete)}.
Answer `take` (re-insert L2 after prevLineID L1, then L4 after L2):
```
root > recipes.txt $ merge vegan.txt into recipes.txt
conflict on L2 (edit vs delete)
  current : (deleted)
  incoming: "Serve with maple syrup."
choose keep or take (or abort): take
merged vegan.txt into recipes.txt as c5: 2 applied, 0 skipped, 0 kept, 0 noted
```
Result: 1 [alice] Pancakes need eggs and flour. / 2 [carol] Serve with maple syrup. / 3 [carol] Add vanilla. /
4 [alice] Cook five minutes per side.
Answer `keep` (L2 stays deleted, L4's anchor is missing → appended with a note):
```
root > recipes.txt $ merge vegan.txt into recipes.txt
conflict on L2 (edit vs delete)
  current : (deleted)
  incoming: "Serve with maple syrup."
choose keep or take (or abort): keep
note: L4 appended at the end because its anchor L2 no longer exists
merged vegan.txt into recipes.txt as c5: 1 applied, 0 skipped, 1 kept, 1 noted
```
Result: 1 [alice] Pancakes need eggs and flour. / 2 [alice] Cook five minutes per side. / 3 [carol] Add vanilla.

**Example D — replaying a merge back.** After Example A, `merge recipes.txt into vegan.txt`. Target head c3, incoming
head c5 (not an ancestor of c3). LCA c3. Incoming chain c5, c4 (stop at c2) → replay c4 then c5. Touched set empty.
```
root > vegan.txt $ merge recipes.txt into vegan.txt
merged recipes.txt into vegan.txt as c6: 1 applied, 2 skipped, 0 kept, 0 noted
```
c4: InsertLine(L5, L3) → after L3, ahead of L4 → apply. c5: EditLine(L2) new text equals current → skip;
InsertLine(L4, L3) L4 exists → skip. c6: parent1 c3, parent2 c5, depth 4. vegan.txt now has "Best served warm."
before "Top with berries."; recipes.txt the other way round (merge promises every line is present, not equal order).

**Other outcomes:**
```
error: vegan.txt has staged changes; save or discard first
already up to date
error: notes.txt and vegan.txt share no common ancestor
error: a document cannot be merged into itself
merge aborted, nothing changed                  (answer abort at a prompt, or input ended)
error: merge would exceed 5000 lines; nothing changed
error: merge rejected, it would create an embed cycle
  a.txt -> b.txt -> a.txt
```

### 5.7 Search: B+ tree index and commit Bloom filters

#### 5.7.1 B+ tree inverted index
One global B+ tree maps each token to a posting list: sorted array of (FileID, LineID), sorted by FileID then LineID.
Order m is a compile-time constant ≥ 3. Internal node ≤ m children (m − 1 keys) and ≥ ⌈m/2⌉ (root may have 2); leaf
≤ m − 1 keys and ≥ ⌈(m − 1)/2⌉. Leaves linked left to right (prefix query = range scan). Leaf split: first key of the
new right leaf is copied up. Internal split: middle key moves up.
```
m = 3 (internal 2-3 children; leaf 1-2 keys)
insert eggs, flour:  leaf [eggs flour]
insert honey:        overflow -> [eggs] [flour honey], copy up "flour"
insert milk:         overflow -> [flour] [honey milk], copy up "honey"; root [flour honey], leaves [eggs] [flour] [honey milk]
insert nuts:         leaf -> [honey] [milk nuts], copy up "milk"; root would have 4 children -> split root, move up "honey"
                         [honey]
                  [flour]        [milk]
              [eggs] [flour]  [honey] [milk nuts]
```
Deleting a key that empties a leaf: borrow from a sibling with more than the minimum, or merge with a sibling and remove
the separator from the parent (which may underflow in turn):
```
borrow: root [honey], leaves [eggs flour] [honey]. Delete honey -> leaf empty, left sibling has 2 keys
        -> move flour across: leaves [eggs] [flour], root [flour]
merge (tree above): delete eggs -> leaf empty; sibling [flour] at minimum -> merge -> leaf [flour]. The left internal
        node has one child and its sibling is at minimum -> merge them, pulling "honey" down. The root has one child
        and disappears:   root [honey milk], leaves [flour] [honey] [milk nuts]
```
No empty leaf and no stale separator key may remain.
**Keeping it current** (saved text): on save or merge, per saved op: InsertLine adds (FileID, LineID) to every token of
the text; DeleteLine removes it from every token of the old text; EditLine removes it from tokens only in the old text
and adds it to tokens only in the new text. `fork` copies the source's postings to the new FileID. `emptybin` purges the
postings of permanently deleted documents (one scan along the leaf links). Binned documents are filtered out at query
time.
```
before c3 is saved: honey -> [(F1,L2), (F2,L2)]
vegan.txt EditLine(L2, "Serve with honey." -> "Serve with maple syrup.")
  only old: honey -> remove (F2,L2); only new: maple, syrup -> add (F2,L2); serve, with unchanged
after: honey -> [(F1,L2)]  maple -> [(F2,L2)]  syrup -> [(F2,L2)]
```

#### 5.7.2 Commit Bloom filters and the search flow
Every commit has a Bloom filter (default 4 KB, k = 3, tunable) over the document's tokens as of that commit. A new commit
starts from a copy of its parent's filter and adds the tokens of inserted text and edited new text. A merge commit
starts from the OR of both parents' filters and adds the tokens of its applied ops. Deletions/edits never clear bits (only
false positives, never false negatives). A fork shares its head commit (no copy).
```
m = 16, k = 2, positions of "maple" = {5, 12}; parent {3, 9}; new commit adds maple: {3, 5, 9, 12};
merge OR with {3, 9, 14} -> {3, 5, 9, 12, 14}
```
`search <word>` (lowercased): (1) test the word in the head filter of every live document; if all reject → `no matches`,
skip the tree; (2) look the word up in the B+ tree, keep postings of live documents whose filter passed; (3) print each
match with its current line number (rank of the LineID in the working tree), author and text, in FileID then LineID
order, skipping postings whose line is not in the working tree (e.g. a staged delete).
`search <prefix>*` cannot use filters: range-scan the leaves from the first key ≥ prefix while keys start with it, merge
the posting lists and remove duplicates.
```
(state after §5.5: recipes.txt F1 at c4, vegan.txt F2 at c3, notes.txt F3)
root $ search honey
recipes.txt:2 [bob] Serve with honey.
1 match in 1 document (bloom: 2 of 3 documents passed)
root $ search pan*
recipes.txt:1 [alice] Pancakes need eggs and flour.
vegan.txt:1 [alice] Pancakes need eggs and flour.
2 matches in 2 documents (bloom: skipped for prefix queries)
```
(vegan.txt passed for "honey" because c3 copied c2's bits — a false positive; the tree had no posting for it.)
A term is one word (letters/digits) or a prefix of ≥ 1 such character followed by `*`; anything else →
`error: search takes one word or a prefix ending in *`. No hit → `no matches` (D34).
```
keys in leaf order: eggs flour honey maple milk pancakes serve syrup with
search s*:  first key >= "s" is serve (take); syrup (take); with does not start with s: stop (reached by the leaf link)
search ma*: maple (take); milk does not start with ma: stop
```

### 5.8 The link graph: adjacency lists and BFS
One vertex per live document; per vertex two dynamic-array adjacency lists: outgoing and incoming (backlinks). An edge
is (other FileID, count); edges stay in the order first created. The graph follows saved text: on save and merge, per
saved op, scan old and new text for `[[...]]`; vanished tokens decrement counts, new ones increment; an edge at 0 is
removed.

A link is resolved through the path table when saved. If the target is not a live document, it goes to the source's
unresolved list. Whenever a document is created, forked or restored, the unresolved lists of all documents are scanned
and matching entries become edges. A document moved to the bin is removed from the graph: its edges vanish from its
neighbours' lists and links that pointed at it become unresolved; restore rescans its saved text and re-resolves.

- `backlinks`: incoming list of the open document.
- `related <h>`: every document within h links, BFS along outgoing links with the ring queue, in BFS order with distance.
- `broken`: every unresolved link or embed, per live document in FileID order.
- `orphans`: live documents with no incoming links (embeds do not count), FileID order.
- A document in the same folder as the current one is printed by name, any other by absolute path (D33).

Parsing (D36): `[[` … `]]` is a link only if the content is a valid name or an absolute path (`/` + valid names joined
by `/`). Same for `{{embed:` … `}}`. Repeats count.

| Document | Links to | Backlinks |
|----------|----------|-----------|
| breakfast.txt | recipes.txt | recipes.txt |
| recipes.txt | breakfast.txt, shopping.txt | breakfast.txt, dessert.txt |
| shopping.txt | market.txt | recipes.txt |
| market.txt | – | shopping.txt |
| dessert.txt | recipes.txt | – |
| notes.txt | ghost.txt (does not exist) | – |
```
root > food > recipes.txt $ backlinks
breakfast.txt
dessert.txt
root > food > recipes.txt $ related 2
1 breakfast.txt
1 shopping.txt
2 market.txt
root > food $ broken
notes.txt -> ghost.txt (link)
root > food $ orphans
dessert.txt
notes.txt
```
Counts: `Try [[recipes.txt]] or [[recipes.txt]].` in dessert.txt → edge count 2; edited to `Try [[recipes.txt]].` and
saved → 1; line deleted and saved → 0, edge removed, dessert.txt leaves recipes.txt's backlinks.
Healing: `new ghost.txt` in the same folder resolves notes.txt → ghost.txt (`broken` prints nothing, `backlinks` in
ghost.txt prints notes.txt). `rm market.txt` makes `shopping.txt -> market.txt (link)` appear in `broken`; `restore`
removes it again.

### 5.9 Embeds and cycle detection: DFS
A second directed graph with the same structure (both lists, counts, unresolved lists, saved-text rule) holds embed
edges. An embed u → v is accepted only if v cannot already reach u.
`as <author> embed <name>` appends `{{embed:name}}` after a dry-run `wouldCreateCycle(u, v)`: u = current document,
v = target; self-embed rejected; otherwise iterative DFS from v along outgoing embed edges with an explicit stack,
looking for u. Found → rejected, cycle printed, nothing staged. A line typed by hand with `add` is not checked then, so
`save` and `merge` run the same check for every embed edge they add (one at a time, tentatively); one failure rejects
the whole save/merge, rolls back the tentative edges and leaves the document staged.
`show` expands each embed line by printing the embedded document's lines below it, without line numbers, indented four
spaces per nesting level, recursively. If a document is already being expanded print `[embed cycle skipped]`; nesting
stops at 8 levels (D41).
```
(saved: menu.txt embeds starters.txt, starters.txt embeds sauces.txt)
root > sauces.txt $ as carol embed menu.txt
error: embed rejected, it would create a cycle
  menu.txt -> starters.txt -> sauces.txt -> menu.txt
root > lunch.txt $ as carol embed sauces.txt
staged InsertLine(L21)
root > sauces.txt $ as carol add "{{embed:menu.txt}}"
staged InsertLine(L22)
root > sauces.txt $ save
error: save rejected, it would create an embed cycle
  menu.txt -> starters.txt -> sauces.txt -> menu.txt
root > menu.txt $ show
1 [alice] Today's menu:
2 [alice] {{embed:starters.txt}}
    [bob] Soup of the day.
    [bob] {{embed:sauces.txt}}
        [carol] Mint chutney.
3 [bob] Dessert: ice cream.
menu.txt | head c7 | 3 lines | staged 0 | links out 0 | backlinks 0 | blocked 0
```
(The cycle line lists the DFS path from the target v to the current document u, then v again.)

### 5.10 Similarity checker: Bloom filters and a min-heap
`similar <k> [percent]` compares every pair of live, non-empty documents (bin excluded; ≤ 1,225 pairs) and reports the k
most similar pairs whose score is ≥ the threshold (default 80). Reads the working text.
- **Shingles**: tokens of the whole document in line order, every run of 3 joined by single spaces; keep distinct ones
  (n). < 3 tokens → skipped.
- **Filter and exact set**: per document a Bloom filter with m = 10n bits, k = 7 (double hashing, §3.3), and an exact
  hash set of the same shingles.
- **Containment**: estimate of A in B = A's shingles that B's filter reports present ÷ n(A); exact uses B's set. Score =
  the larger of the two directions.
- **Top k**: pairs visited in (FileID A, FileID B) order with A < B. Min-heap of size k keyed by the Bloom estimate; a
  pair replaces the root only if its score is strictly larger. Equal scores: the pair visited later counts as smaller
  (store the visit number), so the descending report lists equal scores in visit order.
- **Output**: Bloom estimate and exact value side by side, whole percent, halves up; note `fork-related (LCA cN)` when
  the two documents share an ancestor commit. Estimate ≥ exact always.
```
root $ similar 3 50
rank  A            B               bloom  exact  note
1     notes.txt    notes_copy.txt   100%   100%
2     recipes.txt  vegan.txt         71%    57%  fork-related (LCA c2)
(percentages are illustrative)
root $ similar 3 90
no pairs at or above 90%
```
(also printed when fewer than two documents qualify.)
```
bit positions: "quick brown fox" with m = 64, k = 3, h1 = 1000, h2 = 37 -> 40, 13, 50
containment: A (short) "Preheat the oven to 180 degrees." 6 tokens, 4 shingles; B = same + 2 more sentences
  (23 tokens, 21 shingles). A in B 4/4 = 100%, B in A 4/21 = 19% -> score 100%
estimate vs exact: A 7 shingles, 4 really in B; B's small filter m = 32, k = 3 reports 5 -> 71% vs 57%;
  expected FP rate (1 - e^(-21/32))^3 ~ 11%; best k = (32/7) ln 2 = 3.2; default m = 70, k = 7 -> ~0.8%
```
**False-positive experiment**: `fptest bloom <m> <k> <n>` adds `w0 … w<n-1>`, queries `x0 … x9999` (never added), prints
the measured rate beside the formula. Run at least three filter sizes for the report.
```
root $ fptest bloom 640 7 64
fptest bloom m=640 k=7 n=64
formula  : 0.82%   (1 - e^(-kn/m))^k
measured : 0.91%   (91 of 10000 queries answered "probably present")
```
(measured value depends on our hashes.) `fptest counting <m> <k> <n>` is the same and also prints the number of
saturated counters (D44).

### 5.11 Blocklist: counting Bloom filter
m counters (default 1,024), k positions per word (default 3), 4-bit counters (a byte holding 0–15), an exact hash set
behind it.
- `block <word>`: lowercase (letters and digits only, else `error: a blocked word may contain only letters and
  digits`); already present → `error: spam is already blocked`; else add to the set, increment its k counters
  (saturate at 15), print `blocked spam`.
- `unblock <word>`: not present → `error: hello is not blocked`; else remove, decrement its k counters except any at 15;
  print `unblocked spam` (D43).
- Checking a token: any of its k counters 0 → not blocked, exact set not consulted (an avoided lookup); else the exact
  set decides.
- Every add, insert, edit and every line applied by a merge checks each token and prints
  `warning: line <n> contains blocked word "<word>"`. Warnings never stop the edit (D21–D23). Status line `blocked` =
  lines of the current document with ≥ 1 blocked token.
- `blocked`: words alphabetically (own sort), then `exact lookups avoided: N`.
```
m = 16, k = 2; spam -> 3, 9; scam -> 9, 14
block spam -> c[3]=1, c[9]=1; block scam -> c[9]=2, c[14]=1; unblock spam -> c[3]=0, c[9]=1
check "scam": 9, 14 > 0 -> exact set: yes -> flagged;  check "spam": c[3] = 0 -> not blocked, no lookup
unblock hello -> rejected, nothing changes
saturation: 16 words on counter 5 -> stops at 15; unblocking any leaves 15; exact set still decides
```
```
root > notes.txt $ block spam
blocked spam
root > notes.txt $ as bob add "Buy SPAM, eggs and milk."
staged InsertLine(L7)
warning: line 5 contains blocked word "spam"
root > notes.txt $ show
...
5 [bob] Buy SPAM, eggs and milk.
notes.txt | head c2 | 5 lines | staged 1 | links out 0 | backlinks 0 | blocked 1
```
Whole tokens only: `Buy SPAM, eggs` flagged; `SPAM-free` flagged (hyphen separates); `spammer`, `spam2` not flagged;
`block Spam!` → `error: a blocked word may contain only letters and digits`.
```
root > notes.txt $ block scam
blocked scam
root > notes.txt $ blocked
scam
spam
exact lookups avoided: 4
```
(4 = buy, eggs, and, milk each hit a zero counter when the line was added.)

### 5.12 Testing tools
**Allocation tracker**: every allocation goes through it; because `std::string` allocates internally, it overrides the
global `operator new` and `operator delete` (all forms, including array versions). On exit it prints
`allocations: X made, Y freed, Z live`; a leak prints `LEAK: 3 live allocations` and exits non-zero (D52).

**Invariant checker**: `check on` runs it after every command until `check off`; on failure it prints
`INVARIANT FAILED: <name>: <detail>` and stops (D47). It verifies:
- every AVL tree balanced with correct sizes, heights and parent pointers; LineID map and tree hold the same lines;
- the DAG is acyclic, depths correct, ref counts = children + heads, every document head exists;
- B+ tree properties (key order, node fill, leaf links); every posting resolves to a live line in a document whose head
  commit contains that token;
- no head Bloom filter has a false negative;
- link and embed graphs equal graphs rebuilt from scratch from every live document's saved text (replaying the
  first-parent chain), including counts and unresolved lists; the embed graph has no cycle;
- every blocked word is in the exact set with all k counters > 0; no counter > 15.

`check off` or `exit` prints `invariants: all ok (checked after N commands)`. N counts commands run while the checker was
on, not `check on`/`check off` themselves.
```
root $ check on
root $ new a.txt
created a.txt (F1)
root $ open a.txt
root > a.txt $ as alice add "Hi."
staged InsertLine(L1)
root > a.txt $ check off
invariants: all ok (checked after 3 commands)
```
**Seeded fuzzer**: `fuzz <seed> <count>` starts from an empty engine, generates `count` random but valid commands (adds,
inserts, edits, deletes, saves, discards, forks, merges with keep/take answers from the generator, folder, star, bin,
embed and blocklist commands) with the §3.3 generator, runs them with the checker on, and writes them to
`fuzz_<seed>.txt` as they are generated (a failing run's file ends with the breaking command). `run fuzz_<seed>.txt`
replays the identical run. B+ tree order is 3 during fuzz runs.
```
root $ fuzz 42 5000
fuzz 42: 5000 commands run, written to fuzz_42.txt
invariants: all ok (checked after 5000 commands)
```
Failure example: `INVARIANT FAILED: avl-balance: recipes.txt, node L3, balance factor 2`.

### 5.13 Output conventions and required wording
A successful edit prints `staged <Operation>(<LineID>)`; `new`, `fork`, `save`, `merge` print one confirmation line;
every failure prints `error: <reason>` and changes nothing.

| When | Printed |
|------|---------|
| name already exists | `error: notes.txt already exists in /university` (root: `in /`) |
| invalid name / author | `error: invalid name "<name>"` / `error: invalid author "<author>"` |
| name or path missing | `error: missing does not exist` |
| cd into a document / open a folder | `error: notes.txt is not a folder` / `error: assignments is a folder, not a document` |
| cd .. in root | `error: already at the root` |
| 51st document | `error: limit of 50 documents reached` |
| 5,001st line | `error: limit of 5000 lines per document reached` |
| no open document | `error: no document is open` |
| wrong arguments / unknown word | `error: usage: new <name>` / `error: unknown command "frobnicate"` |
| star errors | `error: only files can be starred` / `error: report.md is already starred` / `error: report.md is not starred` |
| props on folder | `error: only files have properties` |
| text problems | `error: line text is longer than 200 characters` / `error: text must be inside double quotes` |
| edit/delete past the end | `error: line 9 does not exist (the document has 3 lines)` |
| insert past lines + 1 | `error: cannot insert at line 6 (the document has 4 lines; use 1 to 5)` |
| bad bin number | `error: the bin has no item 7` |
| view outside history | `error: c3 is not in the first-parent history of recipes.txt` |
| unrelated documents | `error: notes.txt and vegan.txt share no common ancestor` |
| rm/fork/merge with staged changes | `error: vegan.txt has staged changes; save or discard first` |
| merge into itself | `error: a document cannot be merged into itself` |
| merge over 5,000 lines | `error: merge would exceed 5000 lines; nothing changed` |
| embed cycle | `error: embed rejected, it would create a cycle` / `error: save rejected, it would create an embed cycle` / `error: merge rejected, it would create an embed cycle` — each followed by a line with two leading spaces: `a.txt -> b.txt -> a.txt` |
| blocklist | `error: spam is already blocked` / `error: a blocked word may contain only letters and digits` / `error: hello is not blocked` |
| bad search term | `error: search takes one word or a prefix ending in *` |
| not errors | `nothing to save`, `nothing to discard`, `already up to date`, `merge aborted, nothing changed`, `no matches`, `no pairs at or above 80%`, `the bin is empty` |
| warning | `warning: line 5 contains blocked word "spam"` |
| team-added errors (§6) | `error: cannot remove the root`, `error: cannot remove a folder that contains the current folder`, `error: cannot open <file>`, `error: scripts nested too deeply` |

Plurals everywhere: count 1 → singular (`1 op`, `1 line`, `1 match`, `1 document`, `1 commit`, `1 item`), otherwise plural.

---

## 6. Team decisions for gaps in the course document

| ID | Topic | Decision |
|----|-------|----------|
| D1 | open | `open <path>` accepts a path; the document's folder becomes the current folder, so the open document is always in cwd |
| D2 | path arguments | `open star unstar props rm`, fork's source, `common`, `merge` accept relative or absolute paths. `new`, `mkdir`, fork's new name take a plain name (a `/` makes it invalid). `cd` takes a path |
| D3 | missing message | `does not exist` / `is not a folder` / `is a folder, not a document` use the argument exactly as typed |
| D4 | special names | `.` and `..` are invalid names. Path segment `..` = parent; `.` segment is not supported (does not exist); empty segments ignored |
| D5 | `..` above root | anywhere in a path → `error: already at the root` |
| D6 | silent success | `mkdir open cd star unstar` and `check on` print nothing |
| D7 | ls sort | applies to that `ls` only; `ls` alone = `name asc`; a key without direction = `asc`; folders always A–Z |
| D8 | empty folder | `ls` prints nothing |
| D9 | props | no extension → `extension: (none)` |
| D10 | rm refusals | root → `cannot remove the root`; folder containing cwd → `cannot remove a folder that contains the current folder`; folder holding a document with staged changes → that document's staged error (first in creation order, depth first) |
| D11 | rm open doc | rm of the open document closes it |
| D12 | restore messages | `restored <path>` · `restored <path> (<old> was taken)` · `restored <path> (its folder <folder> is not available)` · `restored <path> (its folder is not available; <old> was taken)` |
| D13 | `_restored` | inserted before the last dot, repeated (`draft_restored_restored.txt`); no extension → appended |
| D14 | restore position | restored items go to the end of the parent's children |
| D15 | empty emptybin | prints `the bin is empty` |
| D16 | bin format | one aligned format (Architecture §8.3) for every listing (the course document's two examples differ in spacing) |
| D17 | check order | usage → no document → author → text → number range → limits → name/existence → cycle |
| D18 | bad `as` | missing/unknown action → `error: usage: as <author> add\|insert\|edit\|delete\|embed ...` |
| D19 | numbers | non-digits where a number is expected → usage error; line 0 is a range error |
| D20 | quotes | content after the closing quote, or a quoted text on a command that takes none → usage error |
| D21 | warnings | one warning per distinct blocked word in the line, first-appearance order, printed after the `staged` line, line number = current line number. Embed lines are checked; deletes are not |
| D22 | avoided lookups | counted for every token occurrence checked for warnings (add/insert/edit/embed/merge-applied lines). `show` and the checker never count |
| D23 | merge warnings | notes print during replay; warnings for applied lines still present print after a successful merge, before the report line, with final line numbers |
| D24 | DeleteLine author | DeleteLine also stores the deleting author (used only by `log`) |
| D25 | log authors | distinct op authors in op order; the `authors …` part is left out when there are none |
| D26 | view argument | not of the form `c<digits>` → usage error; unknown commit or not on the chain → `is not in the first-parent history of <doc>` |
| D27 | common output | document names; ahead commits newest first, `, `-separated: `is 2 commits ahead (c7, c5)`; `is 0 commits ahead` has no list |
| D28 | merge order | target need not be the open document. Checks: same document → staged (target, then incoming) → no common ancestor → up to date |
| D29 | remembered answers | used only when the table gives Conflict; keep → kept, take → applied |
| D30 | answers | blank/`#` lines skipped while waiting; leading/trailing spaces trimmed; end of input → `merge aborted, nothing changed` |
| D31 | empty merge | a merge that applies 0 ops still creates the merge commit |
| D32 | recorded anchors | "append at end" records anchor = last line at that moment (0 if empty); take on edit vs delete records the InsertLine with the anchor actually used |
| D33 | display names | same folder as cwd → name, otherwise absolute path. Used by search, backlinks, related, broken, orphans, similar, cycle lines |
| D34 | empty search | 0 printed matches → only `no matches` |
| D35 | status counts | `links out` / `backlinks` = entries in the link graph's out / in list (distinct documents); embeds not counted |
| D36 | link parsing | content must be a valid name or `/name/name…`; after an invalid `[[` scanning resumes at the next character |
| D37 | unresolved paths | stored as the absolute path computed when saved, relative to the source's folder |
| D38 | pending embeds | resolving a pending embed on new/fork/restore is skipped (stays in `broken`) if it would create a cycle |
| D39 | broken format | `<src> -> <target> (link)` or `(embed)`; per document: links then embeds, each in list order |
| D40 | empty queries | `related 0`, empty `backlinks`/`related`/`broken`/`orphans` print nothing; the start document is not listed by `related` |
| D41 | show embeds | embedded documents use their working text; missing or binned targets add nothing; beyond 8 levels nothing more is expanded |
| D42 | self-embed | `error: embed rejected, it would create a cycle` + `  a.txt -> a.txt` |
| D43 | blocklist output | `unblocked spam`; `unblock` with other characters → letters-and-digits error; `blocked` with no words prints only the avoided line |
| D44 | fptest | `fptest counting` adds `saturated counters: N`; m ≥ 1, k ≥ 1, n ≥ 0, else usage |
| D45 | similar args | k ≥ 1, 0 ≤ percent ≤ 100, else usage; the threshold is tested on the Bloom score; documents need ≥ 1 shingle to qualify |
| D46 | check on/off | `check on` while on does nothing; turning it on resets N to 0; `check off` while off prints nothing |
| D47 | invariant failure | stops the program: no more commands, free everything, allocation report, exit status 1 |
| D48 | fuzz file | only the generated commands and merge answers (no `check on` line) |
| D49 | run errors | missing file → `error: cannot open <file>`; nesting > 16 → `error: scripts nested too deeply`; `papertrail missing.txt` prints the error then behaves as exit |
| D50 | exit | `exit` inside a script ends the program; end of keyboard input = exit |
| D51 | skipped lines | whitespace-only lines and lines whose first non-space character is `#`; `\r` stripped |
| D52 | leak output | the allocations line, then `LEAK: N live allocations` |
| D53 | djb2 | computed mod 2^32 |
| D54 | initial sizes | hash map 8 buckets; dynamic array and ring queue capacity 4 |
| D55 | new/fork order | new: invalid name → exists → limit. fork: source missing/folder → invalid new name → source staged → name exists → limit |
| D56 | IDs on failure | a failed command (including a rejected embed) consumes no LineID, FileID or CommitID |
| D57 | embed target | must be a valid name or absolute path, else `invalid name "<x>"`; the full `{{embed:x}}` line obeys the 200-character limit |
| D58 | B+ order | `defaultBplusOrder = 4`, `fuzzBplusOrder = 3` |
| D59 | interactive echo | no echo in interactive mode (the terminal already shows the typed command) |
| D60 | ls/props source | lines and size come from the working text; `t=` and `last modified` from lastModified |
| D61 | merge tick | merge commit tick = tick of the merge command; target's last-modified = that tick |
| D62 | leak line | follows the plural rule: `LEAK: 1 live allocation`, otherwise `LEAK: N live allocations` |
| D63 | number values | leading zeros are accepted (`007` = 7); a value above 999,999,999 → usage error (as D19) |
| D64 | star messages | `unstar` on a folder → `error: only files can be starred` (same as `star`); `already starred` / `not starred` use the document's name, not the path typed |
| D65 | quote first | a line that starts with a quote has no command word → `error: unknown command "<first space-separated chunk>"` |
| D66 | script levels | the script named on the command line (or the first `run` typed at the keyboard) is level 1; a `run` that would open level 17 → `scripts nested too deeply` |
| D67 | restore output | a restored folder prints its path without a trailing `/` (`restored /box`); restore never hits the document limit (binned documents already count) |
| D68 | end of input | at the end of keyboard input a newline is printed after the last prompt, so the allocation report starts on its own line |
| D69 | long restored names | a `_restored` name may go past 32 characters; the limit applies to names people type, and cutting it could clash again |
| D70 | rm staged order | the staged document named by `rm <folder>` is the first in the folder's children order, depth first (restored items are at the end, D14) |
| D71 | view commit form | `view c007` is `view c7` (D63); the header and the `is not in the first-parent history` error print the ID without leading zeros |
| D72 | merge names | `merge` resolves the incoming path, then the target path; its errors, notes and report use plain document names (as `fork` and `common` do), and `share no common ancestor` names the incoming document first. A merge never fast-forwards: when only the target is behind it still replays and makes a merge commit |
| D73 | waiting for an answer | the question is not printed again for skipped lines; a script answer is echoed as written, a keyboard answer is not (like commands); when input ends, a newline ends the question line before `merge aborted, nothing changed`; a take on edit vs delete that has to go to the end is not counted as noted. A merge that aborts or is refused uses no CommitID |
| D74 | search summary | `(bloom: P of L documents passed)`: L counts the live documents (binned ones are not tested), and the noun follows L (`1 of 1 document passed`); a document with several matching lines counts once in `in N documents`. With no live document every filter rejects, so `no matches` |
| D75 | embed target existence | `as … embed x` does not require x to exist: a missing or binned document, or a folder, is staged like any line and becomes a pending embed at save (listed by `broken`); only a live target is cycle-checked |
| D76 | unresolved entries | one entry per target path per document (repeats add to its count), so `broken` prints each path once; a target that is a folder or runs through a document is unresolved; the target prints as a display path (D33) |
| D77 | self-links | `[[a.txt]]` inside a.txt is an edge: a.txt is its own backlink and not an orphan, and it counts in `links out` and `backlinks`. A self-embed is always a cycle (D42) |
| D78 | save/merge embed check | the commit's ops are replayed on the counts (a removal takes from the edge first, then from a pending entry; an addition to a live target makes or grows the edge and takes the pending count with it); every live target that ends with an edge it did not have before is checked, in order of first appearance. An embed added and deleted before the save is never checked; deleting a D38 pending embed and adding it again is |
| D79 | show nesting | `[embed cycle skipped]` is printed at the indentation the embedded lines would have; several embeds in one line expand in order; a line at level 8 (32 spaces) is printed but its embeds are not expanded |
| D80 | similar exact column | the exact column is the larger of the two exact directions, worked out on its own (it may come from the other direction than the Bloom score); equal directions keep A in B |
| D81 | merge warning order | after a merge each line still present is warned about once, in the order of the first applied insert or edit of it; a line inserted and then edited by the same merge is checked once |
| D82 | fptest rounding | the formula value is rounded to hundredths of a percent, halves up; the measured value is the hit count out of 10,000, so it is exact |
| D83 | fptest limits | m ≤ 1,000,000, k ≤ 64, n ≤ 1,000,000, else the usage error (as D44), so one experiment stays near a second and a megabyte |
| D84 | checker count | every command line run while the checker is on counts once it has finished: failed commands, a `run` line (after the commands of its script, and only if the checker was on both when it started and when it ended; it then counts in the period open at its end, even if its script turned the checker off and on again) and `exit` too; no `check` line counts, not even a usage error. A program that ends (exit, end of script, end of keyboard input) with the checker on prints the summary before the allocation report |
| D85 | fuzz arguments and output | seed and count are numbers as D63; the seed is printed and names the file without leading zeros (`fuzz 0011 2` writes `fuzz_11.txt`, like D71); count is at most 100,000 (else the usage error, as D83: the checker makes long runs slow and the file large); count 0 writes an empty file and prints `0 commands run`; `1 command run` for one. The fuzz line goes to the console's output, the `invariants:` line to its tool stream. An invariant failure inside the run prints only the `INVARIANT FAILED` line and stops the program (D47); a file that cannot be written gives `error: cannot open fuzz_<seed>.txt`. "Valid" means well formed and chosen from the current state (existing paths, line numbers in range, free names, no staged changes where they block, never a self-embed); an embed through other documents, a save, or a merge that the program refuses because it would close an embed cycle is still generated now and then (a merge can bring in a self-embed: the incoming document embeds the target), since it tests that a refusal changes nothing |

---

## 7. Non-functional requirements

- Compiles with no errors and **no warnings** (`-Wall -Wextra -pedantic`). Output matches the transcripts.
- No memory leaks (tracker shows `0 live` on every test script and after `fuzz`).
- Deterministic: same input → same output, including `fuzz` and replay.
- Performance: `fuzz 42 5000` with the checker on should finish in seconds, not minutes.
- **Complexity targets** (the report justifies each):

| Operation | Target |
|-----------|--------|
| path lookup | O(1) expected |
| select, rank, line insert, erase | O(log N), N lines |
| B+ tree search | O(log_m T + postings), T distinct tokens |
| Bloom filter query | O(k) |
| backlinks | O(number of backlinks) |
| related, embed cycle check | O(V + E) |
| LCA | O(C), commits reachable from both heads |
| view | O(commits on the chain × ops × log N) |
| similarity report | O(P²S + P² log k), P documents of S shingles |

Example of a justified statement: *select(k) is O(log N). Each step compares k with the left subtree size and moves one
level down doing O(1) work; an AVL tree of N nodes has height ≤ ~1.44 log2(N + 2), so O(log N) steps. LCA is O(C):
stamping the ancestors of one head visits each reachable commit once, O(C) per head; the final scan is O(C) too.*

## 8. Report requirements
- State and justify the complexity of each target in §7.
- False-positive experiment for at least three filter sizes: m, k, n, measured rate and formula rate for each; explain
  the differences between sizes and between measured and formula.
- Submit source code + report through Google Classroom, once per team. No executables, files must open.

## 9. Rubric map (220 marks) → build step

| Rows | Area | Marks | Step(s) |
|------|------|-------|---------|
| 1–4 | build and code quality | 6 | all; audited in 6d |
| 5–10 | foundations | 14 | 1 |
| 11–14 | console, input checks, output | 14 | 2 (answers in 4b) |
| 15–20 | explorer | 18 | 2 (bin hides search/links in 5b/5c; emptybin frees commits in 3c, postings in 5b) |
| 21–25 | document text | 24 | 3a (AVL), 3b (ops, show, authors; status fields fill in 5c, 6a) |
| 26–31 | staging, commits, history | 20 | 3b (staging, save, discard), 3c (log, view, fork, common, ref counts) |
| 32–36 | merge | 26 | 4a, 4b |
| 37–38 | B+ tree | 17 | 5a |
| 39–41 | index, commit filters, search | 11 | 5b |
| 42–45 | link graph and embeds | 12 | 5c |
| 46–48 | similarity, fptest | 9 | 6a |
| 49–51 | blocklist | 7 | 6a |
| 52 | allocation tracker | 3 | 1 |
| 53 | invariant checker | 5 | 6b |
| 54 | fuzzer | 4 | 6c |
| 55–65 | report | 30 | 6d |

**Deductions:** any STL container or algorithm −50 each (and the rows of the replaced structure earn 0); smart pointers
−20; code that does not compile cannot be marked; plagiarism → integrity policy.

## 10. Places where the course document contradicts itself
| # | Conflict | How we handle it |
|---|----------|------------------|
| C1 | Bin listing spacing differs between its two examples | one aligned format (D16) |
| C2 | B+ order is "a compile-time constant" but "set to 3 during fuzz runs" | two compile-time constants; the fuzz engine is built with 3 (D58) |
| C3 | "files are read only to run scripts" but `fuzz` must write `fuzz_<seed>.txt` | writing that one file is allowed |
| C4 | "each parent's reference count goes up by one" while the target's head also moves | handled by `setHead` (add new head, release old head), so counts always equal children + heads |
| C5 | §5.9: after the rejected save, sauces.txt still has its staged `{{embed:menu.txt}}`, but menu.txt's `show` lists only `Mint chutney.` under sauces.txt, although `show` reads working text (D41) | we keep D41; `5c_embed` discards sauces.txt first, so menu.txt's `show` matches the transcript |
