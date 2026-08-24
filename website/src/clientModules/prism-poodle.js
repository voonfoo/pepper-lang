/* Custom Prism grammar for the Pepper (.poodle) language.
 * Docusaurus' CodeBlock uses the Prism instance bundled in
 * prism-react-renderer, so we register the grammar there.
 */
import { Prism } from "prism-react-renderer";

Prism.languages.poodle = {
  comment: [
    {
      // Prism regexes cannot recurse; this handles block comments nested two
      // levels deep, while the lexer itself supports arbitrary nesting.
      pattern:
        /#\|(?:(?:#\|(?:(?:#\|(?:(?!#\||\|#)[\s\S])*\|#)|(?!#\||\|#)[\s\S])*\|#)|(?!#\||\|#)[\s\S])*\|#/,
      greedy: true,
    },
    {
      pattern: /#(?!\|).*/,
      greedy: true,
    },
  ],
  string: [
    // triple-quoted multiline strings
    {
      pattern: /"""[\s\S]*?"""/,
      greedy: true,
    },
    // raw strings r"..."
    {
      pattern: /r"(?:[^"\\\n]|\\.)*"/,
      greedy: true,
      alias: "raw-string",
    },
    // f-strings with interpolation
    {
      pattern: /f"(?:[^"\\\n{}]|\\.|(?:\{\{|\}\}))*"/,
      greedy: true,
    },
    // plain double-quoted strings
    {
      pattern: /"(?:[^"\\\n]|\\.)*"/,
      greedy: true,
    },
  ],
  keyword:
    /\b(?:bark|fetch|sniff|esniff|else|loop|while|in|step|sit|stay|fn|let|mut|breed|enum|static|trick|paw|extends|override|super|retrieve|from|dig|bone|when|as|is|ok|err|something|nothing|snag|true|false|and|or|not)\b/,
  "type-name":
    /\b(?:int|float|str|bool|matrix|Matrix|dict|set|result|maybe|void)\b/,
  number: {
    pattern:
      /\b(?:0[xX][0-9a-fA-F]+|0[bB][01]+|(?:\d+\.\d+|\d+)[eE][+-]?\d+|\d+\.\d+|\d+)\b/,
    alias: "number",
  },
  function: /\b[a-z_][a-zA-Z0-9_]*(?=\s*\()/,
  operator:
    /\*\*=|<<=|>>=|\+=|-=|\*=|\/=|%=|&=|\|=|\^=|\*\*|<<|>>|->|=>|==|!=|<=|>=|\|>|&&|\|\||\.\.|[+\-*\/%<>=!&|^~]/,
  punctuation: /[(){}\[\].,:;]/,
};
