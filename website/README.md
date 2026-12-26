# The Ruby website

Four pages about Ruby and its engine, plus a page for wrong addresses. Plain HTML, CSS and JavaScript, no framework and nothing to install besides [Node.js](https://nodejs.org) 20 or later.

## Build and look at it

```powershell
node website/build.mjs
```

The finished site is in `website/public`. Open `index.html` there with a double click, or serve the folder with any web server.

## Where things are

| Place | Content |
| --- | --- |
| `src/site.mjs` | Address of the site, the repository and the latest release |
| `src/pages` | The text of each page |
| `src/components` | Header and footer, the chessboard, the arrows, the five steps |
| `src/data` | Recorded output of the engines, styles, settings and match results |
| `src/styles` | The look. `tokens.css` holds the colors and fonts of the app. |
| `src/scripts` | Menu, slider, playstyles, bitboard, table of contents |
| `src/images`, `src/fonts` | Screenshots of the app and the stand-ins for Segoe UI and Bahnschrift |

The logo and the pieces come from `assets` in the main folder, so they never differ from the app.

## When a new version of Ruby is out

The download section asks GitHub for the latest release and updates itself, and the marks "Next version" disappear in the browser. To make that permanent, enter the new release in `src/site.mjs`, set `upcoming` to `false` and build again.

## Publish it on GitHub Pages

The workflow in `.github/workflows/website.yml` builds the site and publishes it at https://woahwoahwoahwoahwoahwoah.github.io/ruby/. It has to be allowed once: in the repository on GitHub, open **Settings**, then **Pages**, and choose **GitHub Actions** as the source.

From then on it runs by itself after every push to `main` that changes the website, the logo or the pieces. You can also start it by hand on the **Actions** page with **Run workflow**. The folder `website/public` is built fresh each time, so it isn't part of the repository.

## Fonts

[Selawik](https://github.com/microsoft/Selawik) by Microsoft and [Barlow](https://github.com/jpt/barlow) by Jeremy Tribby, both under the SIL Open Font License. They are used only where Segoe UI and Bahnschrift are missing. Their license texts are next to them.
