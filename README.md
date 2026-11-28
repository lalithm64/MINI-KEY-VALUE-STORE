# Thread-Safe In-Memory Key-Value Store with TTL Expiration (C++17)

A small Redis-style key-value store written from scratch.

## Features
- **Custom hash table**: separate chaining, FNV-1a hash, load-factor-based resizing (O(1) average lookup).
- **Thread safety**: a `std::mutex` with RAII `lock_guard` protects all reads and writes.
- **TTL expiration**:
  - *Lazy*: expired keys are removed when accessed (`GET`, `TTL`).
  - *Active*: a background thread sweeps expired keys periodically (`condition_variable::wait_for`, so it releases the lock while sleeping and shuts down immediately).
- **CLI**: `SET`, `GET`, `DEL`, `TTL`, `SIZE`, `HELP`, `EXIT`.

## Build and run
```
make            # builds ./kvstore and ./test_kvstore
make test       # unit + concurrency tests
make tsan       # same tests under ThreadSanitizer (race detection)
./kvstore
```

Example session:
```
> SET session abc 30
OK
> GET session
abc
> TTL session
29
```

## Layout
```
include/hash_table.hpp   custom hash table (not thread-safe by itself)
include/kv_store.hpp     thread-safe store + TTL + background evictor
src/main.cpp             CLI
tests/test_kvstore.cpp   tests
Makefile
```

## Design notes / limitations
- One global mutex: simple and correct, but writers serialize. Next step: shard the table into N segments, each with its own lock, or use `std::shared_mutex` for read-heavy loads.
- The sweeper scans the whole table under the lock; a min-heap keyed by expiry would let it touch only expired keys.
- `steady_clock` is used for expiry so system clock changes cannot break TTLs.
- Values are single tokens in the CLI (no spaces). No persistence: data is lost on exit.
