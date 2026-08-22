// @ts-check

/** @type {import('@docusaurus/plugin-content-docs').SidebarsConfig} */
const sidebars = {
  docsSidebar: [
    "intro",
    {
      type: "category",
      label: "Learn",
      items: [
        "tutorial",
        { type: "doc", id: "keywords", label: "Keyword cheat sheet" },
        { type: "doc", id: "examples", label: "Example programs" },
      ],
    },
    {
      type: "category",
      label: "Reference",
      items: [
        "language-reference",
        "stdlib",
        "repl",
      ],
    },
  ],
};

module.exports = sidebars;
