# Current state and Alpha gaps

This is a source-inspection summary of the evolving working tree. It does not certify a passing full
build or a completed client workflow. [AGENTS.md](../AGENTS.md) defines Alpha acceptance; the
[request map](request-response-map.md) explains the code paths and [testing](testing.md) lists checks.

## Present in source

- Entry/group/user models and metadata; custom text `.dat` parsing and repository save methods.
- Password hashing/verification, HTTP account/login/logout paths, an in-memory shared session store,
  session cookies, and token resolution for entry/library WebSocket requests.
- Legacy entry get/search/filter/mutation handlers and library group/child-entry codecs and service methods.
- Membership resolution and group compilation at startup, with library mutation code attempting to
  maintain relationships and derived values. Library create/add responses carry stored IDs.
- Standalone parser, auth, codec, integration/service, and column-storage checks registered with CTest.

These are implementation surfaces, not acceptance results. The backend/service refactor is unfinished;
source declarations, definitions and routing still need to agree before full build behavior can be relied on.
The service integration checks also retain expectations that library methods return `NOT_IMPLEMENTED`, which
conflict with the newer method bodies; their presence is not proof those paths currently pass.

## Remaining acceptance work

| Alpha requirement | Current boundary / evidence needed |
| --- | --- |
| Real authenticated client | `temp-portal` has an older HTTP auth contract and no complete library UI. Demonstrate cookie login and the same CRUD flow through a real client. |
| Permissions and ownership | Routers reload current users and gate mutations at EDITOR; this does not establish all ownership rules or every direct service call's authorization. Verify each mutation. |
| IDs, membership and compilation | Library methods exist; prove consistency after creation, updates, transfer and deletion, including missing records and invalid multi-record requests. Legacy entry mutations bypass group maintenance. |
| Invalid requests preserve state | Locks and caught exceptions do not supply rollback. Verify rejected multi-step mutations leave entries and groups consistent. |
| Save and restart | Routed entry/group mutations currently change memory only. Establish a coordinated save operation, report save failures, and test successful save/reload with temporary files. |
| Graceful server lifetime | Blocking accept/read calls and detached client workers still require shutdown coordination. |

Session tokens are memory only and are lost on restart. OAuth, group search/filter completion, generalized
storage frameworks, crash recovery and measured concurrency/performance redesign remain later or deferred
work according to the milestone definitions. Basic error reporting is required for Alpha; broader
standardization is Delta work.

## Column storage and the generic database draft

`src/databases/columnar.hpp` / `.tpp` implement Numeric, Bitmap, Bitset and packed Vector containers;
`columnar.cpp` contains metadata-based construction. Their focused tests use a unified `columnar_test`
executable with 532 registered cases across four families; see [testing](testing.md).

`src/databases/database_template.hpp` / `.cpp` are an evolving generic repository draft, including state
and buffering ideas. Their inclusion in CMake is not evidence that production entry/group repositories
have migrated to a completed columnar snapshot design. Do not infer implemented transactions, atomic
persistence, SIMD gains or concurrent-reader guarantees from declarations or planning notes.

## Where to read next

- [Library wire format](library-wire-format.md): current codec layout.
- [Roadmap](roadmap.md): active and deferred milestones.
- [Target architecture](target-library-architecture.md) and [refactor guide](architecture-refactor.md):
  design intent; use current sources to establish delivered behavior.
