# Product

<!-- impeccable:product-schema 1 -->

## Platform

web

## Stack

Static HTML, CSS and JavaScript without a framework or runtime dependencies. A small Node script assembles the pages from shared parts. Hosted on GitHub Pages at https://woahwoahwoahwoahwoahwoah.github.io/ruby/ (confirmed by the owner).

## Users

Engine enthusiasts first (confirmed): programmers and computer chess fans who judge an engine by how it searches, evaluates and was measured. Second, chess players who want to understand positions they see on their screen. Both run 64-bit Windows.

## Product Purpose

Ruby finds a chessboard on the screen, reads the position, runs a chess engine on it and shows the moves with their evaluation, in its own window and as arrows on the board. The website is its official home: it explains the native engine in depth, documents every feature, and leads to the download and the source code. Success means a visitor understands how Ruby thinks and downloads it or opens the repository.

## Positioning

Ruby Engine is its own engine, written and trained for this project, and its playstyles change the evaluation inside the search instead of filtering the final moves. The same app reads any flat board on the screen and can swap its engine for Stockfish 19 or Maia-3.

## Operating Context

Windows desktop. Boards from websites, programs, videos and PDFs. UCI as the protocol between the app and its engines. Engine people compare nodes, depth, Elo intervals and match conditions.

## Capabilities and Constraints

- Facts come from README.md, ruby_engine/README.md, c/README.md, maia/README.md and the source code of this repository.
- The latest release is 1.1.0. Move explanations, Floating Depth / Elo, Instant Humanization, Fluid and the look ahead of Maia-3 come with the version after it and are marked as such (confirmed).
- Ruby shows moves. It never clicks, types or plays them.
- Ratings are targets on engine scales and never FIDE ratings. Measurements are quoted with their conditions.

## Brand Commitments

- Ruby's own logo, unchanged, in navigation, hero, favicon and footer.
- The look of the desktop app: onyx black, ruby red, cut corners, Segoe UI with Bahnschrift for figures (confirmed). Selawik and Barlow stand in where those fonts are missing (confirmed).
- Copy sounds like a person wrote it. American English, no em dashes, no en dashes, no semicolons (confirmed).
- No generic template look: no rows of equal cards, no glow, no glass, no slogans (confirmed).

## Evidence on Hand

- Screenshots in assets/screenshots, logo in assets/ruby.svg, piece artwork in assets/pieces.
- Match results with 95% intervals in ruby_engine/README.md.
- Real output of the engine in ruby_engine/build, which can be recorded for diagrams.
- No testimonials, users counts, press or awards. None may be invented.

## Product Principles

1. Show the engine at work instead of praising it.
2. Every number carries its conditions.
3. Say what Ruby does not do as plainly as what it does.
4. A newcomer can follow the first paragraph of every section, an expert finds the detail below it.

## Accessibility & Inclusion

WCAG AA contrast, full keyboard use, reduced motion respected, content readable without JavaScript.
