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
│   ├── keywords.md          # Dog-themed keyword cheat sheet
│   ├── examples.md          # Runnable sample programs
│   ├── language-reference.md# Full language spec
│   ├── stdlib.md            # Every stdlib function/method
│   └── repl.md              # Interactive REPL guide
├── src/
│   ├── pages/index.jsx      # React homepage (hero, features, keyword chips)
│   ├── css/custom.css       # Amber theme + sharp corners everywhere
│   └── clientModules/prism-poodle.js  # Custom Prism grammar for .poodle code
```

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
