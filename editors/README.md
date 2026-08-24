# Pepper editor support

Syntax highlighting for Pepper (`.poodle`) source files.

## Contents

- `pepper.tmLanguage.json` — a TextMate grammar (scope `source.poodle`) covering
  keywords, types, strings (including `f"..."`, `r"..."`, and `"""..."""`),
  numbers (decimal, `0x`, `0b`, float), nested `#| ... |#` block comments, and
  operators including `**` / `**=`.
- `language-configuration.json` — line/block comment, bracket, and indentation
  rules.
- `package.json` — a minimal VS Code extension manifest.

The grammar includes the current `enum`, `static`, `step`, `ok`, and `err`
keywords alongside the rest of the language.

## Use in VS Code

Copy this `editors/` directory into your VS Code extensions folder under a
fresh name, or open it and run the **Extensions: Install from Location** command:

```sh
cp -r editors ~/.vscode/extensions/pepper-lang-0.1.0
```

Reload VS Code; `.poodle` files will be highlighted.

## Use on GitHub

The TextMate grammar can be contributed to
[github-linguist](https://github.com/github-linguist/linguist) so that `.poodle`
files render with highlighting on GitHub.

## Other editors

The TextMate grammar is reusable by any editor that supports `.tmLanguage`
grammars (Sublime Text, TextMate, and — via conversion — Vim/Neovim and others).
