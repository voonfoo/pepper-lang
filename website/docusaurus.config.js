// @ts-check

const config = {
  title: "Pepper",
  tagline: "A statically typed, compiled language with a custom bytecode VM",
  favicon: "img/favicon.svg",
  url: "https://voonfoo.github.io",
  baseUrl: "/pepper-lang/",

  organizationName: "voonfoo",
  projectName: "pepper-lang",

  onBrokenLinks: "throw",

  markdown: {
    hooks: {
      onBrokenMarkdownLinks: "warn",
    },
  },

  i18n: { defaultLocale: "en", locales: ["en"] },

  trailingSlash: true,

  clientModules: [require.resolve("./src/clientModules/prism-poodle.js")],

  presets: [
    [
      "classic",
      /** @type {import('@docusaurus/preset-classic').Options} */
      ({
        docs: {
          sidebarPath: require.resolve("./sidebars.js"),
          editUrl: "https://github.com/voonfoo/pepper-lang/tree/main/website/",
        },
        blog: false,
        theme: {
          customCss: require.resolve("./src/css/custom.css"),
        },
      }),
    ],
  ],

  themeConfig:
    /** @type {import('@docusaurus/preset-classic').ThemeConfig} */
    ({
      navbar: {
        title: "Pepper",
        logo: {
          alt: "Pepper — pixel poodle",
          src: "img/poodle-mark.svg",
          height: 28,
        },
        items: [
          { to: "/docs/tutorial", label: "Tutorial", position: "left" },
          { to: "/docs/language-reference", label: "Language", position: "left" },
          { to: "/docs/stdlib", label: "Stdlib", position: "left" },
          { to: "/docs/keywords", label: "Keywords", position: "left" },
          { to: "/docs/examples", label: "Examples", position: "left" },
          { to: "/docs/repl", label: "REPL", position: "left" },
          {
            href: "https://github.com/voonfoo/pepper-lang",
            label: "GitHub",
            position: "right",
          },
        ],
      },
      footer: {
        style: "dark",
        copyright: `Built with 🦴 by the Pepper contributors`,
      },
      prism: {
        // poodle is registered as a custom grammar in src/clientModules/prism-poodle.js
        additionalLanguages: ["bash"],
      },
    }),
};

module.exports = config;
