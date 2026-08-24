import React, { useEffect, useRef, useState } from "react";
import useBaseUrl from "@docusaurus/useBaseUrl";
import "@xterm/xterm/css/xterm.css";

/* Two leading spaces reserve the cell where the poodle-mark icon overlays
 * the prompt (stamped via a decoration in stampPromptIcon()). */
const MAIN_PROMPT = "  pepper> ";
const CONT_PROMPT = "...> ";
const SCRIPT_FILE = "pepper-repl.js";

/* Load the Emscripten JS glue once; the factory it defines is cached on
 * window so remounts (React strict mode, SPA nav) reuse the same module. */
function loadScript(src) {
  return new Promise((resolve, reject) => {
    if (window.createPepperRepl) {
      resolve();
      return;
    }
    const el = document.createElement("script");
    el.src = src;
    el.onload = () => resolve();
    el.onerror = () => reject(new Error(`Failed to load ${src}`));
    document.head.appendChild(el);
  });
}

export default function PepperRepl() {
  const baseUrl = useBaseUrl("/");
  const hostRef = useRef(null);
  const [status, setStatus] = useState("booting"); // booting | ready | failed

  useEffect(() => {
    let disposed = false;
    let term = null;
    let fit = null;
    let mod = null;

    async function boot() {
      try {
        // Lazy-load xterm so its bundle stays off the initial page load.
        const [{ Terminal }, { FitAddon }] = await Promise.all([
          import("@xterm/xterm"),
          import("@xterm/addon-fit"),
        ]);
        if (disposed) return;

        term = new Terminal({
          cursorBlink: true,
          fontFamily:
            "'SFMono-Regular', Menlo, Consolas, 'Liberation Mono', monospace",
          fontSize: 14,
          scrollback: 5000,
          // registerDecoration (prompt icon) is still a proposed API in
          // @xterm/xterm 5.x despite shipping in the public typings.
          allowProposedApi: true,
          theme: {
            background: "#161b22",
            foreground: "#e6edf3",
            cursor: "#e6edf3",
          },
        });
        fit = new FitAddon();
        term.loadAddon(fit);
        term.open(hostRef.current);
        fit.fit();

        await loadScript(baseUrl + "repl/" + SCRIPT_FILE);
        if (disposed) return;

        mod = await window.createPepperRepl({
          locateFile: (file) => baseUrl + "repl/" + file,
          print: (text) => term.writeln(text),
          printErr: (text) => term.writeln(text), // xterm renders the ANSI codes
        });
        if (disposed) return;

        mod.ccall("web_repl_init", null, [], []);
        setStatus("ready");

        /* ---- Line editor ----
         * Mirrors the native REPL: history via arrows, Tab completion from
         * web_repl_completions(), and multi-line collection driven by
         * web_repl_input_incomplete(): bit 1 = incomplete syntax such as an
         * open bracket, triple string, or block comment; bit 2 = trailing
         * colon opens a block (an empty line ends the block and submits). */

        const ed = {
          buf: "", // full input accumulated across continuation lines
          blockMode: false, // continuation opened by a trailing ':'
          inCont: false, // currently showing the "...> " prompt
          history: [],
          histIdx: 0, // index into history; === length means live entry
        };
        let currentLine = "";

        const promptFor = () => (ed.inCont ? CONT_PROMPT : MAIN_PROMPT);

        /* Anchor the pixel-poodle mark over the leading spaces of every new
         * main-prompt line. Decorations are DOM elements tied to a buffer
         * row, so they scroll and stay put through output — unlike text,
         * which can only be glyphs. */
        const iconSrc = `${baseUrl}img/poodle-mark.svg`;
        const stampPromptIcon = () => {
          const marker = term.registerMarker(0);
          const deco = marker ? term.registerDecoration({ marker }) : null;
          if (!marker || !deco) return;
          deco.onRender((el) => {
            if (el.firstChild) return;
            const cell = term.dimensions?.css?.cell;
            el.style.width = `${cell?.width ?? 8}px`;
            el.style.height = `${cell?.height ?? 17}px`;
            el.style.overflow = "visible";
            el.innerHTML =
              `<img src="${iconSrc}" alt="pepper" draggable="false" ` +
              // The mark is drawn for light backgrounds; invert it so it
              // reads on the dark terminal theme.
              `style="display:block;width:100%;height:100%;object-fit:contain;filter:invert(1)">`;
          });
        };

        const redrawLine = () => {
          term.write("\r\x1b[2K" + promptFor() + currentLine);
        };

        const writePrompt = () => {
          ed.histIdx = ed.history.length;
          term.write(promptFor());
          if (!ed.inCont) stampPromptIcon();
        };

        const resetInput = () => {
          ed.buf = "";
          ed.blockMode = false;
          ed.inCont = false;
          currentLine = "";
        };

        const finishInput = () => {
          const input = ed.buf;
          resetInput();
          try {
            mod.ccall("web_repl_eval", null, ["string"], [input]);
          } catch (e) {
            term.writeln(
              `\r\n\x1b[31m[the Pepper VM crashed: ${e.message}. Reload the page for a fresh session]\x1b[0m`,
            );
            return;
          }
          ed.history.push(input);
          writePrompt();
        };

        const handleEnter = () => {
          term.write("\r\n");
          const raw = currentLine;
          currentLine = "";

          if (!ed.inCont && raw.trim() === "") {
            writePrompt();
            return;
          }

          ed.buf = ed.buf ? `${ed.buf}\n${raw}` : raw;

          const flags = mod.ccall(
            "web_repl_input_incomplete",
            "number",
            ["string"],
            [ed.buf],
          );
          // A structural continuation inside a block still takes precedence
          // over the empty line that normally submits the block.
          if (ed.blockMode && raw === "" && (flags & 1) === 0) {
            finishInput();
            return;
          }
          if ((flags & 1) !== 0) {
            ed.inCont = true;
            writePrompt();
          } else if ((flags & 2) !== 0) {
            ed.blockMode = true;
            ed.inCont = true;
            writePrompt();
          } else {
            finishInput();
          }
        };

        const lastWord = (line) => {
          const match = line.match(/[^ ().,]*$/);
          return match ? match[0] : "";
        };

        const handleTab = () => {
          if (currentLine.length === 0) return;
          const word = lastWord(currentLine);
          if (word.length === 0) return;
          const json = mod.ccall(
            "web_repl_completions",
            "string",
            ["string"],
            [currentLine],
          );
          let cands;
          try {
            cands = JSON.parse(json);
          } catch {
            return;
          }
          if (cands.length === 0) return;

          if (cands.length === 1) {
            currentLine =
              currentLine.slice(0, currentLine.length - word.length) + cands[0];
            redrawLine();
          } else {
            term.write("\r\n\x1b[2m" + cands.join("  ") + "\x1b[0m\r\n");
            redrawLine();
          }
        };

        const handleHistory = (dir) => {
          if (ed.history.length === 0) return;
          if (dir < 0 && ed.histIdx > 0) ed.histIdx -= 1;
          else if (dir > 0 && ed.histIdx < ed.history.length) ed.histIdx += 1;
          else return;
          currentLine =
            ed.histIdx === ed.history.length ? "" : ed.history[ed.histIdx];
          redrawLine();
        };

        term.onData((data) => {
          for (const ch of data) {
            switch (ch) {
              case "\r": // Enter (also the newline of pasted text)
                handleEnter();
                break;
              case "\x7f": // Backspace
                if (currentLine.length > 0) {
                  currentLine = currentLine.slice(0, -1);
                  term.write("\b \b");
                }
                break;
              case "\t":
                handleTab();
                break;
              case "\x1b[A":
                handleHistory(-1);
                break;
              case "\x1b[B":
                handleHistory(1);
                break;
              default:
                if (ch >= " ") {
                  currentLine += ch;
                  term.write(ch);
                }
                break;
            }
          }
        });

        writePrompt();

        const onResize = () => fit.fit();
        window.addEventListener("resize", onResize);

        return () => {
          window.removeEventListener("resize", onResize);
        };
      } catch (err) {
        window.__bootError = (err && (err.stack || err.message)) || String(err);
        if (!disposed) setStatus("failed");
      }
    }

    boot();

    return () => {
      disposed = true;
      try {
        if (mod) mod.ccall("web_repl_shutdown", null, [], []);
      } catch {
        /* module already gone */
      }
      if (term) term.dispose();
    };
  }, [baseUrl]);

  return (
    <div className="pepper-repl">
      {status === "failed" && (
        <div className="pepper-repl__error alert alert--warning" role="alert">
          Could not load the WebAssembly REPL. Try a hard refresh — or run the
          native <code>pepper</code> binary instead.
        </div>
      )}
      <div
        ref={hostRef}
        className="pepper-repl__terminal"
        style={{ minHeight: 320 }}
        aria-label="Interactive Pepper REPL"
      />
      {status === "booting" && (
        <p className="pepper-repl__hint">
          Loading the Pepper VM (WebAssembly, ~1 MB)…
        </p>
      )}
      {status === "ready" && (
        <p className="pepper-repl__hint">
          Runs entirely in your browser — same pipeline as the native REPL.
          Tab completes, ↑ recalls history. A runaway loop freezes the tab;
          reload to recover.
        </p>
      )}
    </div>
  );
}
