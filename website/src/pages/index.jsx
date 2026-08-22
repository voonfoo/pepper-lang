import React from "react";
import Layout from "@theme/Layout";
import Link from "@docusaurus/Link";
import CodeBlock from "@theme/CodeBlock";
import useDocusaurusContext from "@docusaurus/useDocusaurusContext";

const FEATURES = [
  { emoji: "🦴", title: "Fully compiled pipeline", text: "Lexer → parser → type checker → bytecode compiler → stack-based VM, written end-to-end in C." },
  { emoji: "🐍", title: "Python-style syntax", text: "Significant indentation, readable blocks, no braces to fight with." },
  { emoji: "🔍", title: "Statically typed", text: "Type errors caught at compile time — including inside the REPL. No implicit int/float surprises." },
  { emoji: "📦", title: "Batteries included", text: "Arrays, dicts, sets, tuples, matrices, breeds (classes), closures, lambdas, and a friendly stdlib." },
  { emoji: "✅", title: "Explicit errors", text: "No exceptions, no null. Fallibility lives in the type system with result[T] and maybe[T]." },
  { emoji: "🎉", title: "Personality", text: "You don't print — you bark(). You don't return — you fetch." },
];

const KEYWORDS = [
  ["bark", "print"], ["fetch", "return"], ["sniff", "if"], ["esniff", "elif"],
  ["loop", "for / while"], ["breed", "class"], ["trick", "method"], ["paw", "self"],
  ["retrieve", "import"], ["sit", "break"], ["stay", "continue"], ["dig", "match"],
  ["bone", "case"], ["good / bad", "ok / err"], ["something / nothing", "some / none"], ["snag", "? propagate"],
];

export default function Home() {
  const { siteConfig } = useDocusaurusContext();
  return (
    <Layout title="Home" description={siteConfig.tagline}>
      <header className="hero-banner">
        <div className="container hero-inner">
          <img
            className="hero-mark"
            src="/pepper-lang/img/poodle-mark.svg"
            alt="Pepper — pixel poodle"
            width="120"
            height="115"
          />
          <div>
            <h1>Pepper</h1>
            <p className="hero-tagline">
              A statically typed, compiled language with Python-like indentation,
              a custom bytecode VM, and dog-themed keywords. Source files end in{" "}
              <code>.poodle</code>. Good boy. Fast boy.
            </p>
            <div className="hero-actions">
              <Link className="button button--primary button--lg" to="/docs/tutorial">
                Read the tutorial
              </Link>
              <Link
                className="button button--secondary button--lg"
                href="https://github.com/voonfoo/pepper-lang"
              >
                GitHub repo
              </Link>
            </div>
          </div>
        </div>
      </header>

      <main>
        <section className="home-section">
          <div className="container">
            <CodeBlock language="poodle" title="hello.poodle">{`fn greet(name: str): str:
    fetch f"Hello, {name}!"

bark(greet("world"))   # Hello, world!`}</CodeBlock>

            <h2>Quick start</h2>
            <CodeBlock language="bash">{`# Requirements: C17 compiler (clang >= 14 or GCC >= 11), CMake >= 3.20, Ninja
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build/pepper examples/hello.poodle

# ...or try the interactive REPL
build/pepper`}</CodeBlock>
          </div>
        </section>

        <section className="home-section">
          <div className="container">
            <h2>Why Pepper?</h2>
            <div className="feature-grid">
              {FEATURES.map((f) => (
                <div className="feature-card" key={f.title}>
                  <div className="emoji">{f.emoji}</div>
                  <h3>{f.title}</h3>
                  <p>{f.text}</p>
                </div>
              ))}
            </div>
          </div>
        </section>

        <section className="home-section">
          <div className="container">
            <h2>The keyword gimmick</h2>
            <p>Control flow speaks fluent dog; types and operators stay conventional.</p>
            <div className="kw-grid">
              {KEYWORDS.map(([kw, equiv]) => (
                <div className="kw-chip" key={kw}>
                  <code>{kw}</code>
                  <span className="equiv">{equiv}</span>
                </div>
              ))}
            </div>
            <p>
              Full mapping on the{" "}
              <Link to="/docs/keywords">keyword cheat sheet</Link>.
            </p>
          </div>
        </section>
      </main>
    </Layout>
  );
}
