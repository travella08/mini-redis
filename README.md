# mini-redis

A Redis-compatible in-memory key-value store written in C++17. WIP (last update 11/30/26)

## Prerequisites

- CMake 3.16+
- A C++17 compiler (clang or gcc)

## Build

```bash
git clone https://github.com/travella08/mini-redis.git
cd mini-redis
cmake -S . -B build
cmake --build build
```

## Usage

Start the server (default port 6379):

```bash
./build/mini-redis
```

Then connect with the official Redis client:

```bash
redis-cli PING
redis-cli SET name tanav
redis-cli GET name
```

Supported commands: `PING`, `ECHO`, `SET`, `GET`, `DEL`, `EXISTS`.

To try commands without the network, run `./build/mini-redis --repl`.

## Tests

```bash
ctest --test-dir build --output-on-failure
```
