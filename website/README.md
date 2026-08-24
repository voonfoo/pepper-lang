# Pepper Documentation Website (Docusaurus)

This is the documentation site for the Pepper language, built with [Docusaurus 3](https://docusaurus.io) and deployed to GitHub Pages.

**Live URL:** https://voonfoo.github.io/pepper-lang/

## Structure

```
website/
├── docusaurus.config.js     # Site config: baseUrl /pepper-lang/, navbar, Prism
├── sidebars.js              # Sidebar structure for the docs
├── docs/                    # Markdown documentation pages
│   ├── intro.md             # Landing doc: what Pepper is + quick start
│   ├── tutorial.md          # Hands-on walkthrough
│   ├── keywords.md          # Keyword cheat sheet
│   ├── examples.md          # Runnable sample programs
│   ├── language-reference.md# Full language spec
│   ├── stdlib.md            # Every stdlib function/method
│   └── repl.mdx             # Interactive REPL guide + embedded live REPL
├── src/
│   ├── pages/index.jsx      # React homepage (hero, features, keyword chips)
│   ├── components/
│   │   └── PepperRepl/      # Live WebAssembly REPL (xterm.js + WASM module)
│   ├── css/custom.css       # Amber theme + sharp corners everywhere
│   └── clientModules/prism-poodle.js  # Custom Prism grammar for .poodle code
├── static/
│   └── repl/                # Built WASM module (gitignored, see below)
```

## The live WebAssembly REPL

The `/docs/repl` page embeds the real Pepper interpreter — parser, type checker,
compiler, and VM compiled to WASM with [Emscripten](https://emscripten.org) and
driven from an xterm.js terminal. It is the same pipeline as the native binary:
state persists across inputs, multi-line blocks work, and errors roll back.

**Build it locally** (requires [Emscripten](https://emscripten.org/docs/getting_started/downloads.html)):

```sh
# from the repo root
emcmake cmake -B build-wasm -DCMAKE_BUILD_TYPE=Release -DPEPPER_ENABLE_SANITIZERS=OFF -G Ninja
cmake --build build-wasm --target pepper_wasm
# outputs website/static/repl/pepper-repl.js + .wasm (gitignored)

bun run dev        # then open http://localhost:3000/docs/repl
```

Without a local build, `website/static/repl/` is empty and the page shows a
"could not load" notice instead of the terminal. CI builds the module fresh on
every deploy (`mymindstorm/setup-emsdk` in `deploy-docs.yml`, which also smoke-tests
it via Node).

The C-side API lives in `src/repl/repl.c` under `__EMSCRIPTEN__`
(`web_repl_init` / `web_repl_eval` / `web_repl_input_incomplete` /
`web_repl_completions` / `web_repl_shutdown` / `pepper_wasm_abi_version`)
with link flags in the root `CMakeLists.txt`.

## Commands (run inside `website/`)

```sh
bun install        # install dependencies (or npm install)
bun run dev        # dev server with hot reload at http://localhost:3000
bun run build      # production build into build/
bun run serve      # serve the local production build
```

## Deployment

GitHub Actions builds the site and deploys it on every push to `main` via
`.github/workflows/deploy-docs.yml` (Bun install → Docusaurus build → Pages artifact).

**One-time repo setup:** Settings → Pages → Source → **GitHub Actions**.

The `url`/`baseUrl` in `docusaurus.config.js` must match the final hosting location:
currently `https://voonfoo.github.io` + `/pepper-lang/`.

## Conventions

- **All corners are sharp.** `src/css/custom.css` enforces `border-radius: 0 !important`
  globally — don't reintroduce rounded elements.
- Code fences use ```` ```poodle ```` for Pepper source; the custom grammar in
  `src/clientModules/prism-poodle.js` highlights it. REPL transcripts use ```` ```text ````.
- Cross-page links are relative markdown links (`./tutorial.md`) — Docusaurus resolves
  them at build time, and broken links fail the build (`onBrokenLinks: throw`).
- Docs content mirrors the markdown files in the repo root's `docs/` folder. Keep both
  in sync when editing, or migrate fully to this site over time.
