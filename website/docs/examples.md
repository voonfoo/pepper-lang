---
id: examples
title: Examples
description: Runnable Pepper programs from the examples/ directory.
sidebar_position: 4
---

# Example Programs

Every program below is runnable from the repo's `examples/` directory:

```bash
build/pepper examples/fizzbuzz.poodle
```

| File | Demonstrates |
|---|---|
| `hello.poodle` | Hello world |
| `fizzbuzz.poodle` | Loops, conditionals, functions |
| `fibonacci.poodle` | Recursion and iteration |
| `breeds.poodle` | `breed`, `trick`, `paw`, method chaining |
| `closures.poodle` | Nested functions, variable capture |
| `sorting.poodle` | Arrays, while loops |
| `astar.poodle` | Dicts, arrays, algorithms |
| `dijkstra.poodle` | Graph shortest path |
| `primes.poodle` | Sieve of Eratosthenes |
| `nqueens.poodle` | Backtracking recursion |
| `knapsack.poodle` | Dynamic programming |
| `graph_bfs.poodle` | Breadth-first search |
| `edit_distance.poodle` | Dynamic programming on strings |
| `lcs.poodle` | Longest common subsequence |
| `error_handling.poodle` | `result[T]`, `maybe[T]`, `snag`, `or else`, `dig` |
| `pipeline.poodle` | `\|>` pipe operator threading |
| `lambdas.poodle` | Arrow lambdas, closures, higher-order functions |
| `stdlib_tour.poodle` | Tour of the standard library |

## FizzBuzz

The classic — shows `loop`, `sniff`/`esniff`/`else`, and functions in one screen.

```poodle title="fizzbuzz.poodle"
# FizzBuzz - the classic interview question

fn fizzbuzz(n: int):
    loop i in 1..n + 1:
        sniff i % 15 == 0:
            bark("FizzBuzz")
        esniff i % 3 == 0:
            bark("Fizz")
        esniff i % 5 == 0:
            bark("Buzz")
        else:
            bark(i)

fizzbuzz(30)
```

```text
$ build/pepper examples/fizzbuzz.poodle
1
2
Fizz
4
Buzz
Fizz
...
```

## Fibonacci

Recursion and iteration side by side:

```poodle title="fibonacci.poodle"
fn fib_recursive(n: int): int:
    sniff n <= 1:
        fetch n
    fetch fib_recursive(n - 1) + fib_recursive(n - 2)

fn fib_iterative(n: int): int:
    sniff n <= 1:
        fetch n
    mut a: int = 0
    mut b: int = 1
    loop i in 2..n + 1:
        let temp: int = a + b
        a = b
        b = temp
    fetch b

bark(f"fib(10) = {fib_recursive(10)}")   # 55
bark(f"fib(20) = {fib_iterative(20)}")   # 6765
```

## Breeds and methods

A vector type with method chaining, plus a stateful counter:

```poodle title="breeds.poodle"
breed Vector2:
    x: int
    y: int
    trick add(other: Vector2): Vector2:
        fetch Vector2(x: paw.x + other.x, y: paw.y + other.y)
    trick scale(factor: int): Vector2:
        fetch Vector2(x: paw.x * factor, y: paw.y * factor)
    trick to_str(): str:
        fetch f"({paw.x}, {paw.y})"

let a: Vector2 = Vector2(x: 3, y: 4)
let b: Vector2 = Vector2(x: 1, y: 2)

bark(f"a + b = {a.add(b).to_str()}")   # (4, 6)
bark(f"a * 3 = {a.scale(3).to_str()}") # (9, 12)

breed Counter:
    value: int
    trick increment(): int:
        paw.value += 1
        fetch paw.value

mut c: Counter = Counter(value: 0)
bark(c.increment())   # 1
bark(c.increment())   # 2
```

## Closures

Inner functions capture outer variables — including mutable ones:

```poodle title="closures.poodle"
# Closures: inner functions capture outer variables
fn make_counter(): fn(): int:
    mut count: int = 0
    fn increment(): int:
        count = count + 1
        fetch count
    fetch increment

let tick: fn(): int = make_counter()
bark(tick())   # 1
bark(tick())   # 2
bark(tick())   # 3
```

## Error handling

Fallibility is explicit: `result[T]` is `ok`/`err`, `maybe[T]` is `something`/`nothing`. `snag` propagates failures like an early return; `or else` unwraps with a fallback.

```poodle title="error_handling.poodle"
retrieve try_int from "str"

fn sum_two(a: str, b: str): result[int]:
    let x: int = try_int(a) snag      # if a isn't an int, return its err(...)
    let y: int = try_int(b) snag      # likewise for b
    fetch ok(x + y)

dig sum_two("20", "22"):
    bone ok(total):
        bark(f"sum is {total}")
    bone err(message):
        bark(f"could not add: {message}")
    else:
        bark("unreachable")

dig sum_two("20", "not-a-number"):
    bone ok(total):
        bark(f"sum is {total}")
    bone err(message):
        bark("could not add the two strings")
    else:
        bark("unreachable")

# maybe[T]: presence or absence, with `or else`
fn first_even(nums: [int]): maybe[int]:
    loop n in nums:
        sniff n % 2 == 0:
            fetch something(n)
    fetch nothing

let evens: [int] = [1, 3, 4, 7]
bark(f"first even: {first_even(evens) or else -1}")   # 4
bark(f"first even: {first_even([1, 3]) or else -1}")  # -1
```

## The pipe operator

`x |> f(a)` means `f(x, a)` — pipelines read top-to-bottom instead of inside-out:

```poodle title="pipeline.poodle"
retrieve trim, upper, try_int from "str"

fn double(x: int): int:
    fetch x * 2

fn add(a: int, b: int): int:
    fetch a + b

# Basic threading and chaining.
bark(5 |> double)               # double(5)            -> 10
bark(3 |> add(4))               # add(3, 4)            -> 7
bark(5 |> double |> double)     # double(double(5))    -> 20

# Pipe into standard-library functions.
bark("  pepper  " |> trim |> upper)   # upper(trim("  pepper  ")) -> "PEPPER"

# Trailing operators apply to the pipeline's result.
bark(5 |> double == 10)         # true

# Composes with error handling: snag stays outermost.
fn parse_doubled(s: str): result[int]:
    let n: int = s |> trim |> try_int snag
    fetch ok(n * 2)

# Bitwise OR is untouched -- only `|` immediately followed by `>` is a pipe.
bark(f"12 | 10 = {12 | 10}")    # 14
```

## Arrow lambdas

`fn(params): RetType => expr` is a first-class anonymous function that captures its surroundings:

```poodle title="lambdas.poodle"
let double: fn(int): int = fn(x: int): int => x * 2
bark(double(9))                 # 18

# Pass a lambda to a higher-order function.
fn apply_twice(f: fn(int): int, x: int): int:
    fetch f(f(x))

bark(apply_twice(fn(n: int): int => n + 3, 10))   # 16

# A closure: captures `base` from the enclosing scope.
let base: int = 100
let shift: fn(int): int = fn(x: int): int => x + base
bark(shift(5))                  # 105

# A function that returns a lambda (a closure factory).
fn multiplier(factor: int): fn(int): int:
    fetch fn(x: int): int => x * factor

let triple: fn(int): int = multiplier(3)
bark(triple(7))                 # 21

# Lambdas compose with the pipe operator.
fn inc(x: int): int:
    fetch x + 1
let inc_then_double: fn(int): int = fn(x: int): int => x |> inc |> double
bark(inc_then_double(20))       # 42
```

:::info More where those came from
The repo's `examples/` folder also has algorithm showcases (A*, Dijkstra, N-Queens, knapsack, BFS, LCS, edit distance), a sieve of primes, sorting demos, and a full stdlib tour. Browse them on [GitHub](https://github.com/voonfoo/pepper-lang/tree/main/examples) or run any of them locally.
:::
