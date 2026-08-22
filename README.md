<p align="center">
  <img src="assets/icon.svg" width="96" alt="Pepper — pixel poodle">
</p>

<h1 align="center">Pepper</h1>

<p align="center">
  A statically typed, compiled language with Python-style indentation,<br>
  a custom bytecode VM, and dog-themed keywords. Good boy. Fast boy.
</p>

---

## Quick start

Requirements: C17 compiler (clang ≥ 14 or GCC ≥ 11), CMake ≥ 3.20, Ninja.

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # use Release on macOS
cmake --build build
build/pepper examples/hello.poodle                   # run a script
build/pepper                                         # interactive REPL
```

## Hello, world

```poodle
fn greet(name: str): str:
    fetch f"Hello, {name}!"

bark(greet("world"))     # Hello, world!
```

## Keywords

Control flow speaks fluent dog; types and operators stay conventional
(`fn`, `let`, `mut`, `int`, `float`, `str`, `bool`, `and` / `or` / `not`).

| Pepper | Means | Pepper | Means |
|---|---|---|---|
| `bark` | print | `sit` / `stay` | break / continue |
| `fetch` | return | `breed` / `trick` / `paw` | class / method / self |
| `sniff` / `esniff` | if / elif | `extends` / `override` / `super` | inheritance |
| `else` | else | `dig` / `bone` | match / case |
| `loop` | for / while | `retrieve ... from` | import |
| `let` / `mut` | immutable / mutable binding | `good` / `bad` | result ok / err |

## Highlights

- **Fully compiled pipeline** — lexer → parser → type checker → bytecode → stack-based VM, all in C
- **Statically typed** — errors caught before running, including in the REPL; no implicit int/float conversion
- **Explicit errors** — no exceptions, no null: fallible functions return `result[T]`, propagate with `snag`
- **Expressive** — closures, arrow lambdas, single inheritance, pattern matching (`dig`/`bone`), f-strings
- **Rich collections** — arrays, dicts, sets, tuples, matrices, and a pipe operator: `"  woof  " |> trim |> upper`
- **Friendly stdlib** — `math`, `str`, `io`, `os` modules plus built-ins `bark()` and `input()`

## Documentation

Full documentation lives at **[voonfoo.github.io/pepper-lang](https://voonfoo.github.io/pepper-lang/)**
([source in `website/`](website/)) — tutorial, language reference, standard library,
keyword cheat sheet, and REPL guide.

Runnable programs live in [`examples/`](examples/): FizzBuzz, Fibonacci, A* pathfinding,
Dijkstra, N-Queens, error handling, pipelines, and more:

```sh
build/pepper examples/fizzbuzz.poodle
```

## CLI

```sh
pepper file.poodle              # compile and run
pepper run file.poodle args...  # explicit run; extra args reach os.args()
pepper check file.poodle        # type-check only
pepper --disassemble            # print bytecode before running
pepper                          # interactive REPL
```

See [CONTRIBUTING.md](CONTRIBUTING.md) to build and contribute, and
[CHANGELOG.md](CHANGELOG.md) for version history.
