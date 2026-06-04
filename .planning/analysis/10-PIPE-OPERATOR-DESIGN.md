# Pipe Operator `|>`: Design

Pepper gains a left-to-right composition operator, `|>`, that threads a value
into the next call as its **first positional argument**:

```
x |> f          ==  f(x)
x |> f(a, b)    ==  f(x, a, b)
x |> obj.m(a)   ==  obj.m(x, a)     # obj stays the receiver
a |> f |> g     ==  g(f(a))         # left-associative
```

The whole feature lives in the **lexer and parser**: the parser rewrites
`a |> b` into an ordinary `NODE_CALL` at parse time, so the type checker,
compiler, VM, and stdlib are untouched and provide full arity / named-argument /
method-dispatch / reference-counting correctness for free. This mirrors the two
operators shipped with error handling — `or else` (`or_infix`) and `snag`
(`snag_postfix`), both in `src/parser/parser.c`.

This feature was selected by an explore/design workflow that scored it highest
on value-per-risk among five candidates (it beat array comprehensions, tagged
variants/`scent`, `sniff`-as-expression, and did-you-mean diagnostics).

## Collision / backward-compat audit

Adds **no keyword** — one two-character operator token, `TOKEN_PIPE_ARROW`.

- `grep -rn '|>' examples/ tests/ docs/ README.md` → zero matches. No existing
  source uses `|>`.
- Bare bitwise `|` **is** used (`examples/stdlib_tour.poodle` has `{12 | 10}`).
  The lexer forms `|>` only when `>` immediately follows `|`, so `|`, `| `
  (spaced), and `|=` are unchanged. Regression-pinned by a lexer test and an
  integration test (`12 | 10 == 14`).

## Design decisions

### D1. `|>` is a two-char operator token, not a keyword
Lexed in the existing `case '|'` arm of `scan_token` (`src/lexer/lexer.c`),
checking `=` first (`|=`), then `>` (`|>`), else bare `|`. Identical shape to the
`<`/`<<`/`<=` and `>`/`>>`/`>=` disambiguation already there. A keyword would
need an `identifier_type()` trie entry and a full identifier-collision audit —
the exact failure class that bit the error-handling work — so an operator glyph
is deliberately chosen.

### D2. Desugar to `NODE_CALL` — no new AST node, no work below the parser
`a |> b` becomes the existing `NODE_CALL` (`ast.h`), so `check_call`
(`checker.c`) and `emit_call` (`compiler.c`) → `OP_CALL`/`OP_INVOKE` handle it
unchanged. A dedicated `NODE_PIPE` + `OP_PIPE` would duplicate all of that
call machinery in a second path that would drift; rejected.

### D3. Precedence: `PREC_PIPE` just above `PREC_OR`
`|>` binds looser than every arithmetic/comparison/bitwise operator but tighter
than `or`/`or else`, so `a + 1 |> f` is `f(a + 1)` and `m |> f or else 0` is
`(m |> f) or else 0`. `Precedence` is a parser-internal enum compared only by
ordering (never indexed or serialized), so inserting a middle variant is safe —
unlike `OpCode`, which indexes a dispatch table and must only be appended.

### D4. RHS parsed at `PREC_CALL`, then threaded (refinement over the initial design)
`pipe_infix` parses its right side with `parse_expression(p, PREC_CALL)`, so the
RHS binds just the immediate call/name/member chain. This is tighter than the
originally-sketched `PREC_PIPE + 1` and gives strictly better behavior:
`x |> f == 1` parses as `(x |> f) == 1` (a useful comparison) instead of pulling
`f == 1` into the RHS and erroring.

`pipe_thread(target, value)` then threads `value` into the call `target`
denotes:
- `NODE_CALL` → prepend `value` as `args[0]` (and, when the call uses named
  args, shift `arg_names` with a positional null-start sentinel in slot 0 to keep
  `args[i] ↔ arg_names[i]` aligned for `emit_call`'s default/named handling).
- `NODE_IDENTIFIER` / `NODE_MEMBER` → synthesize a one-argument call.
- `NODE_SNAG_EXPR` → recurse into its operand, then re-wrap. Because `snag` is a
  postfix at `PREC_CALL`, it binds tightly to the bare name; recursing under it
  makes `x |> read_file_result snag` mean `read_file_result(x) snag`, so
  pipelines compose with error handling. This case is the reason a flat
  classify-and-prepend (the initial sketch) is insufficient.
- anything else → a clear parse error: "the right side of `|>` must be a
  function call or a name, pup!".

### D5. Method-receiver semantics
`x |> p.m(a)` threads `x` as the **first argument** of `p.m`, not as the
receiver; `p` stays the receiver (the callee remains a `NODE_MEMBER`, so
`OP_INVOKE` binds `p` and passes `x, a`). Documented so users don't expect
`x |> p.m()` to mean `x.m()`.

## Surface syntax

```poodle
let n: int = 5 |> double               # double(5)
let s: str = "  hi  " |> str.trim |> str.upper
let v: int = 12 |> clamp(0, 10)        # clamp(12, 0, 10)

fn load_count(path: str): result[int]:
    let raw: int = path
        |> read_file_result snag        # read_file_result(path) snag -> str
        |> str.trim
        |> try_int snag                 # try_int(<that>) snag         -> int
    fetch good(raw)

let ok: bool = (n |> double) == 10      # parenthesize: == is not part of the pipe target
```

## Risks

- **Lexer ordering** (low): `|=` is checked before `|>`; different second chars,
  so they never overlap. A test pins `|=` still lexes as `TOKEN_PIPE_EQUAL`.
- **Precedence surprise** (low, documented): operators that appear *after* the
  pipe target apply to the pipe result (`x |> f == 1` is `(x |> f) == 1`);
  operators *before* it bind into the LHS (`a + 1 |> f` is `f(a + 1)`). A
  non-call/name RHS is a clear parse error rather than a silent miscompile.
- **Named-argument alignment** (the one real correctness risk): the threaded
  value must keep `args`/`arg_names` aligned with a slot-0 sentinel — covered by
  the design and exercised by the integration tests.

## Deferred / out of scope

Placeholder piping (`x |> f(_, a)`), point-free composition (`f >> g`), and
auto-currying. Not needed for the common case.
