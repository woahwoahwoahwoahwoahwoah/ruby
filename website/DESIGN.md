---
name: Ruby
description: The look of the Ruby desktop app, carried over to its website
colors:
  onyx: "#0B0A0C"
  charcoal: "#121013"
  graphite: "#191619"
  raised: "#221E23"
  hairline: "#272227"
  edge: "#3D363D"
  ruby: "#C81E3A"
  ruby-lit: "#DB3350"
  ruby-deep: "#9C142C"
  ruby-text: "#F0637B"
  crimson: "#6E2431"
  text: "#EEEAEC"
  muted: "#B3ABB1"
  faint: "#968C94"
  amber: "#D3A04D"
  white-men: "#6FBDF0"
  black-men: "#EDA544"
  square-light: "#968C8F"
  square-dark: "#5B5356"
typography:
  display:
    fontFamily: "Segoe UI Variable Display, Segoe UI, Selawik, system-ui, sans-serif"
    fontSize: "clamp(2.6rem, 1.6rem + 3.6vw, 4.1rem)"
    fontWeight: 600
    lineHeight: 1.03
    letterSpacing: "-0.028em"
  headline:
    fontFamily: "Segoe UI Variable Display, Segoe UI, Selawik, system-ui, sans-serif"
    fontSize: "clamp(1.85rem, 1.4rem + 1.7vw, 2.7rem)"
    fontWeight: 600
    lineHeight: 1.12
    letterSpacing: "-0.02em"
  body:
    fontFamily: "Segoe UI Variable Text, Segoe UI, Selawik, system-ui, sans-serif"
    fontSize: "1rem"
    fontWeight: 400
    lineHeight: 1.62
  figures:
    fontFamily: "Bahnschrift, Barlow, sans-serif"
    fontWeight: 500
spacing:
  gap: "clamp(20px, 4vw, 56px)"
  section: "clamp(72px, 8.4vw, 120px)"
  cut: "9px"
components:
  button-primary:
    backgroundColor: "{colors.ruby}"
    textColor: "#FFFFFF"
    padding: "10px 22px"
    height: "46px"
  button-primary-hover:
    backgroundColor: "{colors.ruby-lit}"
  button-plain:
    backgroundColor: "{colors.graphite}"
    textColor: "#FFFFFF"
    padding: "10px 22px"
    height: "46px"
---

# Design System: Ruby

## Overview

**Creative North Star: "One position, followed through"**

The site is the app seen from further away. It uses the same planes of near black, the same red and the same cut corners, and it shows a real position with real engine output wherever another site would put an illustration. The source of truth for all values is `qml/Theme.qml` in the app and `src/styles/tokens.css` here.

**Key Characteristics:**

- Dark planes parted by hairlines, no floating cards
- Red only where the engine acts or the visitor can act
- Every figure in Bahnschrift
- Boards, arrows and move tags drawn exactly like in the app
- Each section has a composition of its own, taken from what it explains

## Colors

Nearly black with a hint of plum, and one red.

- **Onyx** is the ground. **Charcoal** carries the bars and every second band. **Graphite** and **raised** are for small surfaces inside them.
- **Hairline** separates, **edge** frames controls and heads of tables.
- **Ruby** fills buttons, the leading move and results that are certain. **Ruby lit** is for lines and arrows, **ruby text** for red words on dark ground.
- **Amber** marks what is uncertain or not released yet. **White men** and **black men** are the outline colors of the overlay.

**The One Red Rule.** If something is red, it is either the engine's choice, a statistically certain result or a control.

## Typography

Segoe UI for text and Bahnschrift for numbers, as in the app. Selawik and Barlow stand in where Windows fonts are missing. Consolas or Cascadia Mono only for code and protocol text.

- **Display** for the one headline of a page, **headline** for sections, 1.25rem for smaller headings, 1rem for text at up to 44em, 0.875rem for notes.
- Numbers use tabular figures.

## Layout

Up to 1440px wide with fluid margins. Overview sections mix 7 to 5, 5 to 7, full bleed and tables. The other pages have a contents rail of 220px and a column of up to 980px, with text at 44em and figures at full width. Breakpoints: 1180, 1100, 860, 760, 700, 560. Below 700px wide tables stack with labeled answers.

## Elevation & Depth

Flat. No shadows, no glow, no glass. Depth comes from the four dark tones.

## Shapes

No rounded corners. Primary buttons, tags and the panel of reasons are cut at the top left and bottom right, plain buttons only at the bottom right. The current tab has a flat trapezoid below it. Markers are small cut squares.

## Components

- **Button:** ruby, brighter on hover, darker while pressed, light inner outline on focus. The plain one is graphite with an edge.
- **Slider:** a 2px line, ruby up to a white handle with eight corners.
- **Board:** `src/components/board.mjs`. Looks: app, a website, a wooden one, a pale one for the grid.
- **Arrow and tag:** black core, red outline, corner marks on both squares, rank and evaluation in a cut tag. Shafts are drawn before tags.
- **Interval chart:** labeled axis, value and 95% interval in figures. Ruby if the interval doesn't touch zero.
- **Next version mark:** amber frame for everything that isn't in the released version.

## Do's and Don'ts

### Do:

- **Do** use the app's own logo, pieces and screenshots.
- **Do** give every number its conditions.
- **Do** record new engine output when the engine changes.

### Don't:

- **Don't** use rows of equal cards, labels above headings, gradients as decoration or icons in place of content.
- **Don't** write em dashes, en dashes or semicolons in the text of the site.
- **Don't** add motion beyond the opening strip and direct answers to input.
