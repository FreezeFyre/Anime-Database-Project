# Request and response logic map

This describes inspected source paths, not a running deployment or a claim of Alpha completion.
For limitations see [current state](current-state.md); the [target architecture](target-library-architecture.md)
is a proposal with requirements beyond the current implementation.

## Transport and dispatch

```mermaid
flowchart TD
    Client["Browser / binary client"]
    HTTP["HTTP :8081 /auth/...<br/>HttpCodec + HttpAppCodec + AuthHttpCodec"]
    WS["WebSocket :8080<br/>handshake + binary frame reader + WebSocketCodec"]
    Router["Router::route<br/>typed payload dispatch"]
    Auth["AuthRouter / Auth<br/>password verification + session issue/revoke"]
    Entry["EntryRouter / LibraryRouter<br/>resolve token, read current user and role"]
    Library["LibraryService<br/>entry/group operations and locks"]
    Context["Shared Context<br/>entries, groups, users, sessions, mutexes"]
    Client <--> HTTP
    Client <--> WS
    HTTP <--> Router
    WS <--> Router
    Router <--> Auth
    Router <--> Entry
    Auth <--> Context
    Entry <--> Context
    Entry <--> Library
    Library <--> Context
```

These are components in one C++ process. The listeners bind using IPv4 `AI_PASSIVE`; they are not
explicitly restricted to loopback. Both use plain TCP, with no TLS configured in the backend.
`SERVER_PORT = 443` is not the active listener setting.

HTTP accepts the authentication domain; WebSocket decoding accepts ENTRY and LIBRARY. Other enum
names do not establish implemented APIs. HTTP library/entry access is not a general REST interface.

Sources: [network service](../src/net/transport/net_service.cpp), [ports](../src/net/transport/net_service.hpp),
[app router](../src/net/routing/router.cpp), [envelope codec](../src/net/protocol/messenger.cpp),
[HTTP codec](../src/net/https/httpCodec.cpp).

## Authentication and shared sessions

1. A client sends length-prefixed binary strings to `/auth/login/password`.
2. `Auth` copies the matching user/identity under `usersMutex`, rejects disabled records, and verifies
   the secret using Argon2id. Successful login creates a token in `Context.sessions`.
3. HTTP returns `200` with an empty body and `Set-Cookie: session=<token>; Path=/; HttpOnly; SameSite=Lax`.
4. A WebSocket handshake extracts that cookie. Its connection retains the token, not a fixed role.
5. Each entry/library request resolves the token and reloads the current user under `usersMutex`.
   Expired, missing, or disabled users fail authentication. Mutation routes require a signed-in EDITOR
   or higher. Untokened reads retain the default session permissions.
6. Logout revokes the token and returns `204` with a cookie deletion header.

Sessions currently expire after seven days and live only in memory; restart loses them. `expireSessions`
is a stub, although `resolve` checks expiration. This differs from the older connection-local-only design.

| HTTP route | Request binary body | Normal success |
| --- | --- | --- |
| `/auth/login/password` | `str(loginKey) + str(secret)` | 200, cookie, empty body |
| `/auth/create/password` | `str(loginKey) + str(secret) + str(email) + str(displayName)` | 201, U32 user ID |
| `/auth/logout` | No decoded fields | 204, expired cookie |

Auth errors represented by `AuthResponse` become HTTP 401 with raw error text. Exceptions outside that
result path are logged by the transport; no uniform HTTP error response is guaranteed. OAuth decode
rejects the action and provider methods remain incomplete. Account creation hashes the password and
calls the user repository, which saves its configured file; it does not automatically log in.

Sources: [auth service/codecs](../src/databases/auth/auth_service.cpp),
[session store](../src/databases/auth/session.cpp), [request authorization](../src/app/entry_handler.cpp),
[handshake](../src/net/websocket/webSocket.cpp), [user storage](../src/databases/user_database.cpp).

## WebSocket application messages

Each binary frame carries a 15-byte application header followed by its action payload:

| Field in order | Size | Value |
| --- | --- | --- |
| Encode version | U32 | 1002 |
| Communication type | U8 | REQ=1 / RESP=2 |
| Domain | U8 | ENTRY=1 / LIBRARY=4 |
| Action | U8 | Domain-specific action |
| Correlation ID | U32 | Chosen by client, echoed in response |
| Payload byte length | U32 | Exactly the following payload size |

Application integers are big-endian. Strings are `U32 byteLength + bytes`; lists are `U32 count + elements`.
WebSocket framing/masking is separate from this application envelope. The decoder checks version and
payload length, dispatches by domain/action, and does not enforce that the communication type is REQ.
Malformed application messages are logged and end the connection rather than receiving a typed library
error. PING/PONG and CLOSE are handled outside app routing. Fragmentation, extensions, oversized payload
limits, leftover handshake bytes, and complete handshake validation still need work.

| Domain | Request behavior | Response |
| --- | --- | --- |
| ENTRY | Get, search, filter, create, update, delete through the legacy service overloads | Entry records/schema, IDs, or string success/error |
| LIBRARY | Get/create/update/delete groups and child entries; transfer between groups | Typed result, including newly created IDs |

[Library wire format](library-wire-format.md) describes the nine routed library actions. Group search
and filtering have service declarations/stubs, not completed wire actions. Legacy entry GET treats `[0]`
as all entries; search/filter return IDs and need a subsequent GET for records. Legacy deletion accepts
one ID. Its success/error payloads lack the library protocol's explicit status byte, and GET does not
serialize the handler's `section` field.

`Router` constructs `LibraryService` with references to context repositories and mutexes. Library
mutations attempt membership/aggregate maintenance through the service; the legacy entry mutation
path calls entry storage directly. Neither method presence nor locking establishes transactional rollback
or complete ownership enforcement. Inspect [current state](current-state.md) before relying on Alpha guarantees.

Sources: [message enums](../src/protocol/message_types.hpp), [entry codec](../src/protocol/entry_codec.cpp),
[library codec](../src/protocol/library_codec.cpp), [handlers](../src/app/entry_handler.cpp),
[library service](../src/databases/library_service.cpp).

## Startup and persistence

`main` resolves `src/io` against the working directory, then:

1. Constructs `Context`.
2. Loads `animeDatabase.crunchyroll.dat` and `animeLookupTables.1.dat` into entry storage.
3. Loads `groupDatabase.crunchyroll.dat`, resolves memberships, and compiles group aggregates.
4. Loads `userDatabase.1.dat`.
5. Constructs `NetService` and calls `run`, which starts HTTP/WebSocket listener threads and waits.

The only accepted argument is `--server`. There is no console-selection menu, and networking also starts
without the flag. The `.dat` files contain custom text headers, sections, schema and records; they are
not the network binary payload format. Schema names/types map to domain metadata during load.

| State | Owner | Current persistence boundary |
| --- | --- | --- |
| Entries / lookup data | `Context.entries` | Separate save methods; no routed mutation save |
| Groups / compiled values | `Context.groups` | No coordinated durable library commit on routed mutations |
| Users / identities | `Context.users` | Account creation calls `save(savePath)` |
| Login tokens | `Context.sessions` | Memory only |

Successful library mutation responses currently report memory changes, not durable saves. Graceful
restart persistence and save-failure reporting still require a defined library save path. `stop` flips
`running` and cleans up CURL; it does not wake blocked accept/read calls or join detached client workers.

Sources: [startup](../src/main.cpp), [context](../src/app/context.hpp), [text reader](../src/io/readFile.tpp),
[text writer](../src/io/saveFile.tpp), [group compiler](../src/domain/group_compiler.cpp).

## Client, proxy, and offline import

`temp-portal` currently uses direct HTTP authentication at `http://127.0.0.1:8081/auth`; its active forms
do not implement the library WebSocket workflow. Its role-byte expectations and older enums do not
match the current cookie/login response contract. When served from port 8088 the direct URL is a
different origin; a working credentialed browser login flow is not established by having proxy routes.
On another host, that loopback URL refers to the browser's own machine.

Nginx configuration can proxy `/auth/` to HTTP and `/ws/` to WebSocket while serving portal assets;
see [deployment notes](../deploy/README.md). Deployment templates need target-host configuration.

Offline import is separate from live requests: browser history/catalog exports feed the preparation,
matching, and `.dat` writer scripts, with storyline policy supplying grouping decisions. Generated files
are loaded on a later backend startup. See [import notes](../src/io/crunchyroll-import-notes.md) and
[storyline policy](storyline-groups.md). The live paths do not query an external SQL server or Crunchyroll.
