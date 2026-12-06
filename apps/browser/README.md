# Browser

A web browser for the Cardputer Zero, with two ways to show a page:

- **The page view** shows a page as text laid out for the 320 px screen, with its links, pictures
  and forms. It is fast, light and all most pages need: news, Wikipedia, documentation, forums,
  search, READMEs, feeds. It runs no JavaScript and reads only enough CSS to leave out what a
  page hides.
- **The full view** shows the page as Chromium draws it, JavaScript and CSS and all, for the sites
  that need them: web apps, modern shops and sign-ins, maps. **V** switches between the two, and a
  page that is plainly drawn by JavaScript opens in the full view by itself.

Install it from **Apps**. It needs an internet connection for web pages; local files work offline.

The full view needs Chromium, which is not part of ZeroOS (about 220 MB). The first time you press
**V** without it, Browser offers to install it in the Terminal; or install the Dock app, which
brings Chromium, or run `sudo apt install chromium-headless-shell` yourself. Without Chromium the
page view is the whole browser, as before.

It is open source like the rest of ZeroOS, built and tested in public CI, and its updates are
signed. It sends nothing anywhere but the requests for the pages you open.

## What the page view shows

| Page | How it looks |
| --- | --- |
| HTML | Its text, headings, lists, tables, links, pictures and forms. What the page hides (`hidden`, `display:none` in its own style sheet) is left out; what it keeps for browsers without JavaScript (`<noscript>`) is shown |
| Markdown (`.md`, READMEs) | Formatted: headings, lists, tables, code blocks, quotes, links, pictures |
| Feeds (RSS, Atom) | The stories as headings that open them, with their dates and first lines |
| Pictures (PNG, JPEG, GIF, BMP) | In the page, shrunk to fit the screen. A link to a picture opens it on its own |
| Frames, video, sound | A link (`[Frame: Map]`, `[Video]`, `[Sound]`): a frame opens as a page, video and sound are saved to Downloads |
| Anything else that is text | As it is, with line breaks kept |
| Other files (PDF, zip, SVG, WebP ...) | Saved to `~/Downloads`, where Files and Media find them |

A page opens at its own content, past the site's menus (**Home**, on the Fn layer, goes up to
them). Pictures are fetched after the page shows, and appear as they arrive. Icons, badges and
tracking pixels are left out. **I** turns pictures off (and on again): pages load faster without
them.

Pages in Latin-1 or Windows-1252 (older sites) are converted, so accents show properly. The
screen's font has Latin letters only, so other text is written with them: `Łódź` as `Lódz`,
`Привет` as `Privet`, `Ελλάδα` as `Ellada`, `Tiếng Việt` as `Tieng Viet`. Text in a script that
can't be written that way is named in the page view: `[Arabic]`, `[Chinese characters]`,
`[Japanese]`, `[Korean]`, `[Hebrew]`, `[Thai]` and so on (`?` for the rest). The full view draws
them, if the system has a font for them.

GitHub links open the file behind them: `github.com/owner/repo` opens that repository's README,
and a `.../blob/...` link opens the raw file. So docs come as Markdown, which reads well on a small
screen, instead of GitHub's full web page. Wikipedia articles open in Wikipedia's mobile layout,
so the article and its pictures come right after the title (the desktop page starts with a hundred
language links).

A page that only sends you on (`<meta http-equiv="refresh">`) is followed. A site's own error page
(404 and the like) is shown, with what the error was.

## The full view

**V** on any web page shows it as Chromium draws it, 320 pixels wide, so sites made for phones
fit. **V** again goes back to the page view. The title row shows a keyboard while you type into
the page and a pointer mark while the pointer is on.

| Key | In the full view |
| --- | --- |
| Up / Down, J / K | Scroll |
| Fn + Page Down / Page Up, Home / End | A screen down / up, top / bottom |
| Left / Right | Previous / next link, button or box on the page (the page marks it) |
| Enter | Press it. On a text box: start typing into the page. On a list: choose from it. On a tick box: tick it |
| Esc while typing | Done typing (Enter sends what you typed, as on any web page) |
| M | A pointer: the arrows move it (hold one to go faster), Enter clicks, Esc puts it away. For pages the arrows can't get around |
| Z | Zoom out: the page laid out 480, 640 or 960 wide and shrunk to the screen. Again for the real size |
| Esc, Backspace | Back |
| G, S, F, B, L, R, H, N, T, W, 1 to 9 | As in the page view |

Wikipedia's fundraising banner starts closed in the full view, as if you had pressed its Close
button: on a 320-pixel screen it covers the article.

A page's questions (alert, confirm, prompt) are asked on the screen, a link that would open a new
window opens in this one, a page that asks for a file to upload gets the file chooser, and files
it offers are saved to `~/Downloads`.

What to know about it:

- Chromium needs memory the Cardputer has little of (512 MB). One page at a time is open in it,
  whatever the number of tabs, and heavy pages are slow. About 90 seconds after you leave the
  full view, Chromium is closed and its memory given back.
- A page that needs more memory than there is doesn't get to freeze the device: Browser watches
  what Chromium takes, and stops it when that passes 70% of the device's memory or when the
  device as a whole is nearly out, with a message (R tries again, V is the page view). Chromium
  is also the first thing ZeroOS itself gives up if memory runs out.
- It keeps its own cookies and cache (`~/.config/zeroos/browser/chromium/`), apart from the page
  view's: a site you signed in to in one view doesn't know you in the other.
- It tells sites it is Chromium on Linux, as it is.
- Video and sound in pages play only as far as the Cardputer's processor allows.
- Not in the browser simulator, which has no Chromium.

## Reddit, and other sites that turn the page view away

Reddit sends a plain request nothing to read: its pages run a small JavaScript check first. So
Browser has Chromium load a Reddit page out of sight and then shows it in the page view, as text:

- a list of posts (the front page, a subreddit): each title opens its post, with where it was
  posted, by whom, its points and comments under it, the start of its text, and its picture if it
  is one. **More posts** at the end reads the list further down.
- a post: its text, then its comments, each under its author and points and set in by how deep in
  the conversation it is. **More comments** at the end fetches the next ones. **C** jumps between
  the post and the comments.

Any Reddit address works (`reddit.com/r/raspberry_pi`, `old.reddit.com/...`, a link from a search).

Reddit's own scripts, which draw the site around the posts, need more memory than the Cardputer
has: loading them is what froze the device in Browser 0.4.4. So for the text view Chromium loads
only the page itself, which already has the posts and comments in it, and not Reddit's scripts,
styles and pictures. That takes about as much memory as an ordinary page. Reading, scrolling and
going Back then need no Chromium at all.

**V** on a Reddit page is the real site, to sign in, vote or write. That is the heavy one: on the
Cardputer it may be stopped for memory (see below) before it finishes loading.

The same works on any site: **V** in the full view goes back to the page view of the page *as
Chromium has it*, with what JavaScript put there, and links on that site are then read the same
way. Only Reddit's posts and comments are laid out specially; other sites are read as pages.

This needs Chromium (see the top of this page). Without it, Reddit addresses go to
`old.reddit.com`, Reddit's plain site, which shows what Reddit lets a browser without JavaScript
see: from some networks that is only a request to sign in.

## Searching

**S** asks what to search for and searches DuckDuckGo (its Lite page, made for browsers without
JavaScript), in the page view. The results open at the first result, past the search form; **Right**
picks a result and **Enter** opens it. The address box (**G**) searches too when what you type isn't an
address: two or more words, or one word with no dot. Google only shows results to browsers with
JavaScript: open `google.com` and press **V** for the full view to search with it.

## Typing an address

The address box (**G**) guesses website names, not words. Under what you type it shows up to three
sites that finish it, and **Tab** types the bright one: `yo` offers `youtube.com`, `wiki` offers
`wikipedia.org`, `ycomb` offers `news.ycombinator.com` (a name matches from the start of any of its
parts). Your bookmarks come first, then the sites you visit most, then about 160 well-known sites
built into the app. Type a slash (`github.com/me/`) and it offers whole pages from your bookmarks and
history instead. **Tab** again swaps in the next one; **Backspace** straight after **Tab** puts back
what you typed. Whatever you typed in front (`https://`, `www.`) stays in front.

The parts of an address that are slow to type on a small keyboard have their own keys. They work
anywhere in the box, and are in its menu too (**Tab** when no sites are showing):

| Key | |
| --- | --- |
| Ctrl + H | `https://` in front; again: `http://`; again: neither |
| Ctrl + W | `www.` in front of the name (again: take it away) |
| Ctrl + C | `.com` |
| Ctrl + O | `.org` |
| Ctrl + N | `.net` |
| Ctrl + E | The next ending: `.com`, `.org`, `.net`, `.co.uk`, `.io`, `.gov`, `.edu`, `.uk`, `.de`, `.ca`, `.com.au`, `.info`, `.tv`, `.me`, then round again |

An ending key straight after another ending swaps it rather than adding a second one, so
`google` then **Ctrl + C** then **Ctrl + O** is `google.org`. ZeroOS's own word suggestions (over the
status bar) stay out of the address box, since they would offer words for a site's name; once you
type a space it is a search, and they come back. The **S** search box keeps them.

## Forms

In the page view, text boxes, password boxes, tick boxes, radio buttons, drop-down lists, file
choosers and buttons are links on the page: move to one with **Left** / **Right** and press
**Enter**.

| Control | Looks like | Enter |
| --- | --- | --- |
| Text box | `[hello      ]` | Type in it. In a search box (the form's only text box) Enter sends the form; otherwise it moves on to the next box |
| Password | `[*****      ]` | Type in it (hidden) |
| Big text box | `[two lines  ]` | Type in it: Enter is a new line, Ctrl + D is done |
| Tick box, radio button | `[x]`, `(*)` | Tick or untick, choose |
| Drop-down list | `[English v]` | A list to pick from |
| File | `[ Choose a file ]` | Pick a file from the card, a folder at a time, to send with the form |
| Button | `[ Search ]` | Sends the form (GET or POST, with files if it has them) |

Controls a page has switched off are shown greyed and not sent. **R** on a page a form led to asks
before sending the form again; Back shows the saved answer without sending anything.

Cookies are kept, so a site you sign in to remembers you: they are in
`~/.config/zeroos/browser/cookies.txt`, readable only by you. A site that asks for a user name and
password in the browser's own box (HTTP authentication) gets them for as long as Browser is open;
they are never written to the card. What you type into a form or a sign-in is handed to curl out
of sight of other programs on the device, never on its command line.

## Tabs

**T** lists the tabs, with **New tab** at the end; **1** to **9** go straight to one once there
are two or more, and the title row shows which you are on (`2/3`). **O** opens the focused link
in a new tab, **W** closes the tab. Each tab has its own Back (**Esc**) and Forward (**N**). Up to
nine.

## Saving files

**D** saves the focused link's file to `~/Downloads`, or the page itself when no link is focused.
A link to a file the page view can't show (a PDF, a zip, a video) is saved when you open it, and
so is anything too big to be a page (over 4 MB). The title row shows how far a download is; the
menu (**Tab**) has **Stop saving**. Three at a time. A file with the name of one already there is
saved beside it (`report-1.pdf`).

## Bookmarks and history

**B** bookmarks the page (or removes the bookmark); bookmarks are at the top of the home page
(**H**). **L** lists the pages you visited, newest first. Both are kept in
`~/.config/zeroos/browser/`. **Clear history and cookies** in the menu (**Tab**) forgets the
visited pages, both views' cookies and the saved copies of pages; bookmarks stay.

## Keys

The soft-key bar along the bottom shows the main keys; **Tab** opens the menu (Ctrl + its letter
runs one straight away) and **0** shows every key. On a page, letters are shortcuts. These are
the page view's; the full view's are in its section above.

| Key | |
| --- | --- |
| Up / Down, J / K | Scroll a line |
| Fn + Page Down / Page Up | A screen down / up |
| Left / Right | Previous / next link or form control on the screen. At the edge, turns the page. The title row shows where the link goes |
| Enter | Open the link, or use the form control |
| Esc, Backspace | Back. While a page is loading: stop |
| N | Forward |
| G | Type an address (`example.com`, `owner/repo`, `~/Notes`, `/etc/os-release`) or words to search for. It suggests websites as you type, and has keys for `https://`, `www.` and `.com` (see Typing an address) |
| S | Search the web |
| V | The full view of this page (and back) |
| T, W, O, 1 to 9 | Tabs: the list, close this one, open the link in a new one, go to that one |
| D | Save the link's file, or the page, to Downloads |
| B | Bookmark this page (again: remove it) |
| L | History: the pages you visited |
| C | Contents: the page's headings, as a list. Type to narrow it, Enter (or 1 to 9) jumps to one |
| F | Find on the page. Enter again finds the next one |
| I | Pictures on / off |
| U | The page's source (again: the page) |
| R | Reload |
| H | Home (bookmarks and the ZeroOS docs) |
| Home / End (Fn layer) | Top / bottom of the page |

Space does nothing on a page (Page Down is on the Fn layer).

## In the browser simulator

Browser works in the [browser simulator](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/)
too, with one limit the Cardputer doesn't have: a web page may only read sites that allow it
(CORS). GitHub READMEs and docs (the home page's bookmarks), raw files and many picture hosts
work; most other sites (Google, DuckDuckGo) show "The simulator can't open this site". There it
fetches with the page's own `fetch()` instead of curl, and doesn't keep cookies. It has no full view
and can't save files.

## Offline

Every page and picture that loads is kept in `~/.cache/zeroos/browser/`. Going back uses that
copy, and if a page can't be reached it shows the saved copy with an "Offline" note. Delete the
folder to clear it.

## For other apps

Another app can open a page or a file in Browser:

```cpp
shell_open_app("browser", "https://github.com/owner/repo");
shell_open_app("browser", "/home/pi/Documents/notes.md");
```

## How it works

- `page.cpp` turns Markdown, HTML, a feed or text into one list of blocks (headings, paragraphs,
  list items, code, table rows, pictures), with the page's form controls, then lays them out into
  lines that fit the 320 px screen. It has no LVGL in it, so it's unit tested on any PC
  (`tests/page_test.cpp`).
- `picture.cpp` decodes pictures with [stb_image](https://github.com/nothings/stb) (fetched by
  CMake at a pinned commit), shrinks them with a box filter and keeps them as RGB565, the screen's
  own format. A picture is laid out as strips one line high, so scrolling moves through it like text.
- `net.cpp` makes the requests: each is one run of [curl](https://curl.se/) (part of ZeroOS), told
  what to do on its standard input. `tests/net-test.sh` runs it against a stand-in web site
  (`tests/fake_site.py`): pages, redirects, cookies, forms, uploads, a sign-in, errors, downloads.
- `full.cpp` is the full view's engine: it starts [Chromium](https://www.chromium.org/) without a
  window and talks to it over its DevTools pipe (JSON messages, read with `json.h`): it sends the
  keys and the pointer, and Chromium sends a picture of the page whenever it changes.
  `tests/full_test.cpp` drives a real Chromium when the machine has one.
- `address.cpp` is the address box's helpers: which websites finish what is typed (bookmarks,
  history, then a built-in list of well-known sites) and the edits its Ctrl keys make. No LVGL in it
  either: `tests/address_test.cpp`.
- `browser.cpp` is the screen. It draws only the lines on screen, so a long README uses a few
  dozen labels, not thousands.
- Pages are fetched on a worker thread, pictures on a second one and each download on its own,
  so the screen never freezes. A page or picture to show stops at 4 MB, and a page shows at most
  40 pictures.

## Not yet

In the page view: CSS beyond what is hidden, JavaScript, SVG and WebP pictures, and scripts other
than Latin, Cyrillic and Greek (the full view has all of these). In the full view: more than one
page open at a time, and a site's own user-name-and-password box (HTTP authentication).
