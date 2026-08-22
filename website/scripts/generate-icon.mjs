/**
 * Generates the Pepper pixel-poodle icon as SVG — modeled on Pepper himself:
 * a black/silver poodle with a white blaze from the topknot, between the
 * eyes, down into the muzzle, plus a white chest tuft.
 *
 * Rows are built from run-length segments — ["a", 6] means six pixels —
 * so every row is guaranteed to line up. Colors:
 *   '.' transparent   'a' charcoal coat   'b' near-black (ears, shade)
 *   'c' white (blaze, muzzle, chest)    'd' black (nose, eyes)
 *   'e' silver (curl highlight on the pom)
 *
 * Run: node scripts/generate-icon.mjs
 * Writes: static/img/poodle-mark.svg + static/img/favicon.svg
 */

import { writeFileSync, mkdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const COLORS = {
  a: "#4A4442", // charcoal coat
  b: "#2B2724", // ears + shade
  c: "#F5F0E8", // white blaze, muzzle, chest
  d: "#14100E", // eyes, nose
  e: "#8D8783", // silver curl highlight
};

/** Expand run-length segments into one pixel-map string. */
const R = (...segs) => segs.map(([ch, n]) => ch.repeat(n)).join("");

// Poodle face, front view. One continuous round silhouette — no pinch
// between topknot and head. The white blaze runs unbroken from the crown,
// between the eyes, into the muzzle and chest tuft.
const PIXELS = [
  R([".", 24]), // padding
  R([".", 24]),

  // --- round crown with the blaze starting at the very top ---
  R([".", 9], ["a", 2], ["c", 2], ["a", 2], [".", 9]),
  R([".", 7], ["a", 1], ["e", 2], ["a", 1], ["c", 2], ["a", 4], [".", 7]),   // silver curls beside the streak
  R([".", 5], ["a", 3], ["e", 2], ["a", 1], ["c", 2], ["a", 6], [".", 5]),
  R([".", 4], ["a", 7], ["c", 2], ["a", 7], [".", 4]),

  // --- cheeks flare straight out: no waist, fully round ---
  R([".", 3], ["b", 3], ["a", 5], ["c", 2], ["a", 5], ["b", 3], [".", 3]),   // ears begin
  R([".", 2], ["b", 4], ["a", 5], ["c", 2], ["a", 5], ["b", 4], [".", 2]),
  R([".", 2], ["b", 4], ["a", 5], ["c", 2], ["a", 5], ["b", 4], [".", 2]),
  R([".", 2], ["b", 4], ["a", 5], ["c", 2], ["a", 5], ["b", 4], [".", 2]),

  // --- eyes, streak running between them ---
  R([".", 2], ["b", 4], ["a", 2], ["d", 2], ["a", 1], ["c", 2], ["a", 1], ["d", 2], ["a", 2], ["b", 4], [".", 2]),
  R([".", 2], ["b", 4], ["a", 2], ["d", 2], ["a", 1], ["c", 2], ["a", 1], ["d", 2], ["a", 2], ["b", 4], [".", 2]),

  // --- white muzzle, black nose, mouth ---
  R([".", 2], ["b", 4], ["a", 3], ["c", 6], ["a", 3], ["b", 4], [".", 2]),
  R([".", 2], ["b", 4], ["a", 3], ["c", 1], ["d", 4], ["c", 1], ["a", 3], ["b", 4], [".", 2]),
  R([".", 2], ["b", 4], ["a", 3], ["c", 2], ["d", 2], ["c", 2], ["a", 3], ["b", 4], [".", 2]),

  // --- ear tips taper, chin flows into the white chest ---
  R([".", 3], ["b", 3], ["a", 4], ["c", 4], ["a", 4], ["b", 3], [".", 3]),
  R([".", 4], ["a", 5], ["c", 6], ["a", 5], [".", 4]),
  R([".", 6], ["a", 4], ["c", 4], ["a", 4], [".", 6]),
  R([".", 8], ["a", 2], ["c", 4], ["a", 2], [".", 8]),
  R([".", 11], ["c", 2], [".", 11]),         // chest continues off-frame

  R([".", 24]), // padding
  R([".", 24]),
];

// sanity: all rows must be equal length
const W = PIXELS[0].length;
PIXELS.forEach((row, i) => {
  if (row.length !== W) {
    throw new Error(`Row ${i} is ${row.length} px, expected ${W}`);
  }
});

let rects = "";
PIXELS.forEach((row, y) => {
  let x = 0;
  while (x < W) {
    const ch = row[x];
    if (ch === "." || !COLORS[ch]) {
      x++;
      continue;
    }
    let run = 1;
    while (x + run < W && row[x + run] === ch) run++;
    rects += `<rect x="${x}" y="${y}" width="${run}" height="1" fill="${COLORS[ch]}"/>`;
    x += run;
  }
});

const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${W} ${PIXELS.length}" width="${W * 16}" height="${PIXELS.length * 16}" shape-rendering="crispEdges">
<title>Pepper — pixel poodle</title>
${rects}
</svg>
`;

const outDir = join(dirname(fileURLToPath(import.meta.url)), "../static/img");
mkdirSync(outDir, { recursive: true });
writeFileSync(join(outDir, "poodle-mark.svg"), svg);
writeFileSync(join(outDir, "favicon.svg"), svg);
console.log(`Wrote poodle-mark.svg + favicon.svg (${W}x${PIXELS.length} px grid)`);
