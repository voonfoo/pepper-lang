# Self-Hosted AST Design Decision

Status: **decided** (Phase 0 spike). Supersedes the open question in
`SELFHOST_ROADMAP.md` §3 (G1).

## Question

How should the Pepper-written frontend represent syntax trees?

- **Option A — payload-carrying enums** (`enum Expr { Binary(lhs, op, rhs) }`).
  Requires a new language feature (G1): variant payloads, checked `dig`
  exhaustiveness over variants, runtime tagged representation.
- **Option B — breed hierarchy**: one breed per node kind, shared base fields,
  pattern matching via existing `dig ... bone is Breed:` checks.

## Decision: Option B — breeds

The AST is modeled as a breed hierarchy using only features that exist today.
Payload enums are deferred until after bootstrap; migrating the internal AST
representation later is a mechanical refactor contained to `selfhost/`.

Rationale:

1. **Stage 0 must build everything else.** Every language feature used by
   `selfhost/` has to exist in the frozen C implementation first. Payload
   enums touch lexer, parser, checker, compiler, VM, disassembler, REPL state,
   and serialization — weeks of stage-0 work before a single line of the port.
2. **Breeds already cover the semantics we need.** Positional construction
   (`Binary(op, l, r)` via class-call), field mutation during analysis,
   inheritance for shared fields, `dig/bone is X as b:` narrowing, and
   hashable identity for caching all exist and are tested.
3. **Cost profile is acceptable.** A compiler allocates each node once and
     walks it many times; heap-per-node with name-keyed field access is slower
     than a packed union but well within budget for Phase 1–3 correctness
     milestones. If parse throughput becomes an issue pre-native-backend, the
     fix is localized (field slots / hidden-class optimization in the VM).

## Token representation

Tokens are a small breed plus one integer enum of kinds:

```poodle
enum Tk:            # mirrors TokenType; names match token.c debug strings
    LPAREN RPAREN LBRACKET RBRACKET LBRACE RBRACE COMMA DOT COLON
    PLUS MINUS STAR POW POWEQ SLASH PERCENT AMP PIPE CARET TILDE SHL SHR PARROW
    PLUSEQ MINUSEQ STAREQ SLASHEQ PERCENTEQ AMPEQ PIPEEQ CARETEQ SHLEQ SHREQ
    EQ EQEQ BANG BANGEQ LESS LESSEQ GREATER GREATEREQ FATARROW DOTDOT
    IDENT STRING RAWSTRING MULTISTRING INT FLOAT FSTRING
    BARK RETRIEVE FROM FETCH SIT STAY LOOP SNIFF ESNIFF ELSE TRUE FALSE
    BREED ENUM PAW TRICK EXTENDS OVERRIDE SUPER DIG BONE
    OK ERR SOMETHING NOTHING SNAG
    FN LET MUT AND OR NOT IN INTTY FLOATTY STRTTY BOOLTY DICTTY SETTY MATTY
    INDENT DEDENT NEWLINE EOF ERROR

breed Token:
    kind: Tk
    lexeme: str      # exact source text
    line: int
    col: int
```

The `Tk` member ORDER and the `token_type_name()` mapping are pinned by
`scripts/token_parity` expectations: the Pepper lexer's `--dump-tokens` output
must be byte-identical to stage 0's (kind names, `line:col`, escaped lexeme).

## Node breeds

Shared base (all nodes carry source position):

```poodle
breed Node:
    line: int
    col: int
```

One breed per `NodeType`, mirroring ast.h unions 1:1. Representative shapes
(full set lives in `selfhost/parser/ast.poodle`):

```poodle
breed Literal extends Node:      tok: Token
breed Ident extends Node:        tok: Token
breed Unary extends Node:        op: Tk   operand: Node
breed Binary extends Node:       op: Tk   left: Node  right: Node
breed Call extends Node:         callee: Node  args: [Node]  names: [Token]
breed LetDecl extends Node:      name: Token  ann: TypeAnn  init: Node  mutable: bool
breed Block extends Node:        stmts: [Node]
# ...
```

Conventions:

- Optional children are `Node` typed and hold a shared `EMPTY` sentinel? No —
  Pepper has no null; optionals use the built-in `maybe[T]` (`nothing` when
  absent), which matches `result`/`maybe` machinery already in the checker.
- Lists are `[Node]`; parallel arrays from ast.h become small helper breeds
  where parallelism exists (e.g., `DigArm`), collapsing index-sync bugs.
- The C union's anonymous per-node structs map to flat named fields; the
  checker/compiler read them directly (`n.op`, `n.left`) exactly like C does.

## Matching style

C switch → Pepper `dig` on the node breed:

```poodle
dig emit(node):
    bone is Binary as n:   emit_binary(n)
    bone is Literal as n:  emit_literal(n)
    ...
```

Runtime dispatch cost is a name check per arm; acceptable for v1.

## What this defers

- G1 payload enums: NOT required for bootstrap. Revisit post-cutover as an
  ergonomic upgrade; the port's `ast.poodle` would collapse ~40 breeds into
  ~40 variants mechanically at that point.
