# 0003: Order id interning at the reader boundary

Status: Accepted

## Context

The v1 book identifies orders with `OrderId`, an unsigned 64-bit integer. Coinbase identifies orders with UUID strings. The replay path (#18) and the event model (#16) have to use one id type, and the choice has to be made before either is built.

## Decision

1. **The book keeps `OrderId` as a 64-bit integer.** Widening it to a string or a 128-bit UUID would slow every id lookup in the hot path for no benefit inside the engine.
2. **The Coinbase reader maps each UUID to an integer `OrderId` once, at the boundary.** It keeps a table from UUID to integer and assigns the next integer the first time it sees a new UUID.
3. **The integer is only meaningful within one session.** The mapping is rebuilt each time a recording is read, so it is deterministic for a given recording and is not stored anywhere else.
4. **Unknown ids are still no-ops in the replay path (#18).** A `done` or `change` for a UUID the reader never saw as open maps to a fresh integer that is not resting, so the primitive does nothing.

## Consequences

- Everything downstream of the reader (the event type, the replay primitives, and the book) uses `OrderId` and never sees a UUID.
- The mapping is the only place that knows about the venue's id format, so a different venue only needs a different reader.
- Keeping the mapping in one place means it can be tested on its own.
