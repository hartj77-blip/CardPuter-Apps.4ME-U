// The Browser's page engine without a screen: Markdown, HTML, layout and
// addresses. cmake ... && ctest, or run browser_test.
#include <cstdio>
#include <string>

#include "apps/browser/page.h"
#include "apps/browser/picture.h"

using namespace zs::web;

static int failures = 0;
static std::string show(const std::string& s) { return s; }
static std::string show(const char* s) { return s; }
template <class T>
static std::string show(T v) {
    return std::to_string(v);
}
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                \
        }                                                              \
    } while (0)
#define CHECK_EQ(a, b)                                                                                   \
    do {                                                                                                 \
        auto _a = (a);                                                                                   \
        auto _b = (b);                                                                                   \
        if (!(_a == _b)) {                                                                               \
            std::printf("FAIL %s:%d  %s\n   got: %s\n  want: %s\n", __FILE__, __LINE__, #a,              \
                        show(_a).c_str(), show(_b).c_str());                               \
            ++failures;                                                                                  \
        }                                                                                                \
    } while (0)

static std::string text_of(const Block& b) {
    std::string s;
    for (auto& r : b.runs) s += r.text;
    return s;
}

// A w x h 24-bit BMP, every pixel (r, g, b).
static std::string bmp(int w, int h, int r, int g, int b) {
    int row = (w * 3 + 3) & ~3;
    int size = 54 + row * h;
    std::string s(size_t(size), '\0');
    auto put = [&](int at, int v, int n) {
        for (int i = 0; i < n; ++i) s[size_t(at + i)] = char((v >> (8 * i)) & 0xFF);
    };
    s[0] = 'B';
    s[1] = 'M';
    put(2, size, 4);
    put(10, 54, 4);
    put(14, 40, 4);
    put(18, w, 4);
    put(22, h, 4);
    put(26, 1, 2);
    put(28, 24, 2);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            size_t p = size_t(54 + y * row + x * 3);
            s[p] = char(b);
            s[p + 1] = char(g);
            s[p + 2] = char(r);
        }
    return s;
}

static std::string base64(const std::string& in) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < in.size(); i += 3) {
        uint32_t v = uint32_t((unsigned char)in[i]) << 16;
        if (i + 1 < in.size()) v |= uint32_t((unsigned char)in[i + 1]) << 8;
        if (i + 2 < in.size()) v |= uint32_t((unsigned char)in[i + 2]);
        out += t[(v >> 18) & 63];
        out += t[(v >> 12) & 63];
        out += i + 1 < in.size() ? t[(v >> 6) & 63] : '=';
        out += i + 2 < in.size() ? t[v & 63] : '=';
    }
    return out;
}

// Text with no-break spaces (form controls use them) as plain spaces.
static std::string shown(const Block& b) {
    std::string s = text_of(b), out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s.compare(i, 2, "\xC2\xA0") == 0) {
            out += ' ';
            ++i;
        } else {
            out += s[i];
        }
    }
    return out;
}

// Every character 6 px wide, every line 14 px high.
static Metrics mono() {
    Metrics m;
    m.width = [](const std::string& s, Style) {
        int n = 0;
        for (unsigned char ch : s)
            if ((ch & 0xC0) != 0x80) ++n;
        return n * 6;
    };
    m.height = [](Style st) { return st == Style::H1 ? 20 : 14; };
    return m;
}

// Every block's text, one per line.
static std::string all_text(const Doc& d) {
    std::string s;
    for (auto& b : d.blocks) s += text_of(b) + "\n";
    return s;
}
static bool has(const Doc& d, const char* part) { return all_text(d).find(part) != std::string::npos; }

// What a browser without JavaScript and CSS still has to get right.
static void web_tests() {
    // <noscript> is for us; what is hidden stays hidden.
    Doc d = parse_html("<html><head><title>T</title><style>.gone{display:none} #x{visibility:hidden} "
                       "@media (min-width:600px){.wide{display:none}} @media (max-width:600px){.narrow{display:none}}"
                       " .back{display:none} .back{display:block}</style></head><body>"
                       "<p>Seen <noscript>and the no-script text</noscript></p>"
                       "<p hidden>attr</p><div style='display: none'>inline <p>nested</p></div>"
                       "<p class='a gone'>by class</p><p id=x>by id</p><span aria-hidden=true>icon</span>"
                       "<p class=wide>for small screens too</p><p class=narrow>only wide</p><p class=back>shown again</p>"
                       "<dialog>closed dialog</dialog><template>tpl</template><p>" + std::string(300, 'z') + "</p></body></html>");
    CHECK_EQ(d.title, "T");
    CHECK(has(d, "Seen and the no-script text"));
    CHECK(!has(d, "attr") && !has(d, "inline") && !has(d, "nested") && !has(d, "by class") && !has(d, "by id"));
    CHECK(!has(d, "icon") && !has(d, "closed dialog") && !has(d, "tpl") && !has(d, "only wide"));
    CHECK(has(d, "for small screens too") && has(d, "shown again"));

    // type=hidden is not the hidden attribute; a hidden part of a form still sends its tokens.
    d = parse_html("<form action=/login method=post><div style='display:none'><input type=hidden name=csrf value=tok>"
                   "<input name=trap></div><input name=user value=ada><input type=hidden name=h value=1>"
                   "<input name=off value=x disabled><input name=ro value=fixed readonly><input type=submit value=Go></form>");
    Submission sub = submit_form(d, 0, -1, "https://example.com/a");
    CHECK(sub.is_post && !sub.multipart);
    CHECK_EQ(sub.post, "csrf=tok&user=ada&h=1&ro=fixed");
    CHECK(has(d, "[fixed]"));

    // A style sheet that hides everything (a menu a script would open): shown after all.
    d = parse_html("<style>.app{display:none}</style><div class=app><p>" + std::string(400, 'w') + "</p></div>");
    CHECK(has(d, "wwww"));

    // <base>, a page that sends you on, the site's feed, frames, sound and video.
    d = parse_html("<head><base href='https://cdn.example/dir/'><meta http-equiv=Refresh content=\"3; URL='/next page'\">"
                   "<link rel=alternate type='application/rss+xml' href=/feed.xml></head>"
                   "<iframe src='https://maps.example/embed' title='Map'>fallback</iframe>"
                   "<iframe src='https://t.example/pixel' width=0 height=0></iframe>"
                   "<video poster=p.jpg><source src='clip.mp4' type='video/mp4'>No video</video>"
                   "<audio src=song.mp3 title='A song'></audio>");
    CHECK_EQ(d.base, "https://cdn.example/dir/");
    CHECK_EQ(d.refresh, "/next page");
    CHECK_EQ(d.refresh_delay, 3);
    CHECK_EQ(d.feed, "/feed.xml");
    CHECK(has(d, "[Frame: Map]") && has(d, "[Video]") && has(d, "[Sound: A song]"));
    CHECK(!has(d, "fallback") && !has(d, "No video") && !has(d, "pixel"));
    CHECK_EQ(d.links.size(), size_t(3));
    CHECK_EQ(d.links[1], "clip.mp4");

    // Pictures a script would have loaded; the same one twice is shown once.
    d = parse_html("<p><img data-src='real.jpg' src='data:image/gif;base64,R0lGOD' alt=one>"
                   "<noscript><img src='real.jpg' alt=one></noscript>"
                   "<img srcset='small.png 320w, big.png 1024w' alt=two></p>");
    CHECK_EQ(d.images.size(), size_t(2));
    CHECK_EQ(d.images[0].src, "real.jpg");
    CHECK_EQ(d.images[1].src, "small.png");

    // A form that sends a file.
    d = parse_html("<form action='/up' method=post enctype='multipart/form-data'><input type=file name=doc>"
                   "<textarea name=note>hi</textarea><button>Send</button></form>");
    CHECK_EQ(int(d.fields[0].type), int(Field::File));
    CHECK_EQ(field_text(d.fields[0]), "[\xC2\xA0" "Choose\xC2\xA0" "a\xC2\xA0" "file\xC2\xA0]");
    d.fields[0].value = "/home/pi/Pictures/cat photo.jpg";
    update_field(d, 0);
    CHECK(has(d, "cat\xC2\xA0photo.jpg"));
    sub = submit_form(d, 0, -1, "https://example.com/");
    CHECK(sub.is_post && sub.multipart);
    CHECK_EQ(sub.url, "https://example.com/up");
    CHECK_EQ(sub.parts.size(), size_t(2));
    CHECK(sub.parts[0].file && sub.parts[0].name == "doc" && sub.parts[0].value == "/home/pi/Pictures/cat photo.jpg");
    CHECK(!sub.parts[1].file && sub.parts[1].value == "hi");

    // The page's own content, past its menus.
    d = parse_html("<nav><a href=/a>Menu</a><img src=logo-big.png width=200 height=80></nav><main><h1>Story</h1><p>Text</p></main>");
    CHECK(d.main_block > 0 && d.main_block < d.blocks.size());
    CHECK_EQ(text_of(d.blocks[d.main_block]), "Story");

    // A page that is all script.
    d = parse_html("<html><body><div id=root></div><noscript>You need to enable JavaScript to run this app.</noscript>"
                   "<script src=app.js></script></body></html>");
    CHECK(d.needs_js);
    d = parse_html("<p>" + std::string(500, 'a') + "</p><script>var x;</script>");
    CHECK(!d.needs_js);
    d = parse_html("<form action=/s><input name=q></form><script>var x;</script>");
    CHECK(!d.needs_js);
    // example.com: one short paragraph and an analytics script is still a page.
    d = parse_html("<!doctype html><html lang=en><head><title>Example Domain</title></head><body><p>This domain is "
                   "for use in documentation examples without needing permission. This is not a service; avoid "
                   "relying on it for testing and monitoring purposes.</p><script src=/s.js></script></body></html>");
    CHECK(!d.needs_js);

    // Lists of terms, numbered lists that start elsewhere, quotes.
    d = parse_html("<dl><dt>Term</dt><dd>Meaning</dd></dl><ol start=4><li>four</ol><p>He said <q>hi</q></p>");
    CHECK_EQ(text_of(d.blocks[0]), "Term");
    CHECK_EQ(int(d.blocks[0].runs[0].style), int(Style::Strong));
    CHECK_EQ(d.blocks[1].level, 1);
    CHECK_EQ(text_of(d.blocks[2]), "4. four");
    CHECK_EQ(text_of(d.blocks[3]), "He said \"hi\"");

    // Feeds.
    CHECK(content_kind("https://example.com/feed", "application/rss+xml", "<?xml version='1.0'?><rss>") == Kind::Feed);
    CHECK(content_kind("https://example.com/atom.xml", "text/xml", "<feed xmlns='http://www.w3.org/2005/Atom'>") == Kind::Feed);
    CHECK(content_kind("https://example.com/x.xml", "text/xml", "<config/>") == Kind::Text);
    CHECK(content_kind("https://example.com/", "text/html", "<html><p>about <feed> tags") == Kind::Html);
    d = parse_feed("<?xml version='1.0'?><rss><channel><title>News &amp; more</title><description>All of it</description>"
                   "<item><title><![CDATA[First <b>story</b>]]></title><link>https://example.com/1</link>"
                   "<pubDate>Tue, 03 Jun 2025 09:00:00 +0000</pubDate>"
                   "<description>&lt;p&gt;It &lt;i&gt;happened&lt;/i&gt;.&lt;/p&gt;&lt;img src='x.png'&gt;</description></item>"
                   "<item><title>Second</title><guid>https://example.com/2</guid></item></channel></rss>");
    CHECK_EQ(d.title, "News & more");
    CHECK(has(d, "First story") && has(d, "Tue, 03 Jun 2025\n") && has(d, "It happened.") && has(d, "Second"));
    CHECK_EQ(d.links.size(), size_t(2));
    CHECK_EQ(d.links[0], "https://example.com/1");
    CHECK_EQ(d.links[1], "https://example.com/2");
    d = parse_feed("<feed xmlns='http://www.w3.org/2005/Atom'><title>Blog</title>"
                   "<link rel='self' href='https://example.com/atom.xml'/>"
                   "<entry><title>Post</title><link rel='replies' href='https://example.com/c'/>"
                   "<link rel='alternate' href='https://example.com/post'/><updated>2025-06-03T09:00:00Z</updated>"
                   "<summary>Short.</summary></entry></feed>");
    CHECK_EQ(d.title, "Blog");
    CHECK_EQ(d.links.size(), size_t(1));
    CHECK_EQ(d.links[0], "https://example.com/post");
    CHECK(has(d, "2025-06-03\n") && has(d, "Short."));

    // Text the font can't draw, written with what it can.
    CHECK_EQ(fold("Łódź, Čeština, Türkçe ş, Œuvre"), "Lódz, Cestina, Türkçe s, OEuvre");
    CHECK_EQ(fold("Привет, мир"), "Privet, mir");
    CHECK_EQ(fold("Ελλάδα"), "Ellada");
    CHECK_EQ(fold("5 € · 10 ₽ → ★ ½ ２０２５"), "5 EUR · 10 RUB -> * ½ 2025");
    CHECK_EQ(fold("日本語 のページ ok"), "[Japanese] ok");
    CHECK_EQ(fold("中文 x"), "[Chinese characters] x");
    CHECK_EQ(fold("Tokyo (Japanese: 東京, Tōkyō)"), "Tokyo (Japanese: [Chinese characters], Tokyo)");
    CHECK_EQ(fold("العربية"), "[Arabic]");
    CHECK_EQ(fold("한국어, עברית"), "[Korean], [Hebrew]");
    CHECK_EQ(fold("Tiếng Việt, Ǎ ǒ"), "Tieng Viet, A o");
    CHECK_EQ(fold("a \xE1\x9A\xA0 b"), "a ? b");   // Runic: no name, still "?"
    CHECK_EQ(fold("co\xC2\xADoperate e\xCC\x81"), "cooperate e");

    // Names for saved files.
    CHECK_EQ(download_name("https://example.com/files/My%20Report.pdf?dl=1#p2", ""), "My Report.pdf");
    CHECK_EQ(download_name("https://example.com/", "application/pdf"), "download.pdf");
    CHECK_EQ(download_name("https://example.com/get/..%2F..%2F.bashrc", ""), "_.._.bashrc");
    CHECK_EQ(download_name("https://example.com/report", "text/html; charset=utf-8"), "report.html");
    CHECK(media_by_name("https://example.com/a/song.MP3?x=1") && !media_by_name("https://example.com/song.txt"));
    CHECK(unsupported_by_name("https://example.com/a.zip") && !unsupported_by_name("https://example.com/a.html"));
}


// Reddit, from the page as Chromium builds it (made-up posts in Reddit's own markup).
static void reddit_tests() {
    CHECK(reddit_url("https://www.reddit.com/r/x/") && reddit_url("http://old.reddit.com") && reddit_url("https://reddit.com/"));
    CHECK(!reddit_url("https://notreddit.com/") && !reddit_url("https://reddit.com.evil.example/") && !reddit_url("file:///reddit.com"));
    CHECK_EQ(reddit_on("http://old.reddit.com/r/x/?sort=new#top", "www"), "https://www.reddit.com/r/x/?sort=new#top");
    CHECK_EQ(reddit_on("https://reddit.com/r/x", "old"), "https://old.reddit.com/r/x");
    CHECK_EQ(reddit_on("https://example.com/r/x", "old"), "https://example.com/r/x");

    const std::string list =
        "<html><head><title>Tiny computers</title></head><body><nav><a href='/login'>Log In</a></nav>"
        "<shreddit-post permalink=\"/r/tiny/comments/abc/a_question/\" content-href=\"https://www.reddit.com/r/tiny/comments/abc/a_question/\""
        " post-title=\"A question &amp; a half\" author=\"ada\" subreddit-prefixed-name=\"r/tiny\" score=\"14\" comment-count=\"1\""
        " created-timestamp=\"2026-12-05T01:30:30.210000+0000\" post-type=\"text\" domain=\"self.tiny\">"
        "<a slot=\"title\" href=\"/r/tiny/comments/abc/a_question/\">A question &amp; a half</a>"
        "<shreddit-post-text-body slot=\"text-body\"><div><p>Which one <b>should</b> I buy?</p><p>Second paragraph.</p></div>"
        "<button>Read more</button></shreddit-post-text-body></shreddit-post>"
        "<shreddit-ad-post post-title=\"Buy things\"></shreddit-ad-post>"
        "<shreddit-post permalink=\"/r/tiny/comments/def/look/\" content-href=\"https://i.redd.it/photo.jpg\" post-title=\"Look\""
        " author=\"bob\" subreddit-prefixed-name=\"r/tiny\" score=\"1\" comment-count=\"0\" post-type=\"image\" domain=\"i.redd.it\"></shreddit-post>"
        "<shreddit-post permalink=\"/r/tiny/comments/ghi/news/\" content-href=\"https://news.example/story\" post-title=\"News\""
        " author=\"cy\" score=\"7\" comment-count=\"3\" post-type=\"link\" domain=\"news.example\"></shreddit-post>"
        "<faceplate-partial src=\"/svc/shreddit/community-more-posts/best/?after=x\"></faceplate-partial></body></html>";
    CHECK(parse_reddit(list).links.back() != "zs-more:");   // only when the browser says there is more
    Doc d = parse_reddit("<zs-more></zs-more>" + list);
    CHECK_EQ(d.title, "Tiny computers");
    CHECK(!has(d, "Log In") && !has(d, "Buy things") && !has(d, "Read more"));
    CHECK_EQ(int(d.blocks[0].kind), int(Block::Heading));
    CHECK_EQ(text_of(d.blocks[0]), "A question & a half");
    CHECK_EQ(d.links[size_t(d.blocks[0].runs[0].link)], "/r/tiny/comments/abc/a_question/");
    CHECK_EQ(text_of(d.blocks[1]), "r/tiny  \xC2\xB7  u/ada  \xC2\xB7  14 points  \xC2\xB7  1 comment  \xC2\xB7  2026-12-05");
    CHECK_EQ(text_of(d.blocks[2]), "Which one should I buy? Second paragraph.");   // a list shows the start of the text
    CHECK_EQ(d.images.size(), size_t(1));
    CHECK_EQ(d.images[0].src, "https://i.redd.it/photo.jpg");
    CHECK(has(d, "news.example\n") && has(d, "7 points"));
    CHECK_EQ(d.links.back(), "zs-more:");
    CHECK_EQ(text_of(d.blocks.back()), "More posts");

    const std::string thread =
        "<title>A question : r/tiny</title>"
        "<shreddit-post permalink=\"/r/tiny/comments/abc/a_question/\" content-href=\"https://www.reddit.com/r/tiny/comments/abc/a_question/\""
        " post-title=\"A question\" author=\"ada\" subreddit-prefixed-name=\"r/tiny\" score=\"14\" comment-count=\"3\">"
        "<shreddit-post-text-body><div><p>Which one?</p><p>The <a href=\"https://example.com/a\">small one</a>?</p></div></shreddit-post-text-body>"
        "</shreddit-post>"
        "<shreddit-comment author=\"bob\" depth=\"0\" score=\"5\" created=\"2026-12-05T02:00:00.000000+0000\">"
        "<div slot=\"commentAvatar\"><img src=\"a.png\"></div>"
        "<div class=\"md\" slot=\"comment\"><div><p>The small one.</p><h1>Really</h1></div></div>"
        "<div slot=\"actionRow\"><button>Reply</button><button>Share</button></div>"
        "<shreddit-comment author=\"ada\" depth=\"1\" score=\"1\" created=\"2026-12-05T03:00:00.000000+0000\">"
        "<div slot=\"comment\"><p>Thanks!</p></div></shreddit-comment></shreddit-comment>"
        "<shreddit-comment author=\"\" depth=\"9\" score=\"0\"></shreddit-comment>";
    d = parse_reddit(thread);
    CHECK_EQ(d.title, "A question : r/tiny");
    CHECK_EQ(d.blocks[0].level, 1);
    CHECK_EQ(d.blocks[0].runs[0].link, -1);   // the post you are on is not a link to itself
    CHECK(has(d, "Which one?\n") && has(d, "The small one?\n"));
    CHECK_EQ(d.links[0], "https://example.com/a");
    CHECK(!has(d, "Reply") && !has(d, "Share"));
    size_t c = 0;
    while (c < d.blocks.size() && text_of(d.blocks[c]) != "Comments") ++c;
    CHECK(c + 6 < d.blocks.size());
    CHECK_EQ(text_of(d.blocks[c + 1]), "u/bob  \xC2\xB7  5 points  \xC2\xB7  2026-12-05");
    CHECK_EQ(text_of(d.blocks[c + 2]), "The small one.");
    CHECK_EQ(int(d.blocks[c + 3].kind), int(Block::Para));   // a heading in a comment isn't one of the page's
    CHECK_EQ(text_of(d.blocks[c + 4]), "u/ada  \xC2\xB7  1 point  \xC2\xB7  2026-12-05");
    CHECK_EQ(d.blocks[c + 4].level, 1);
    CHECK_EQ(text_of(d.blocks[c + 5]), "Thanks!");
    CHECK_EQ(d.blocks[c + 5].level, 1);
    CHECK_EQ(text_of(d.blocks[c + 6]), "[deleted]  \xC2\xB7  0 points");
    CHECK_EQ(d.blocks[c + 6].level, 5);   // no deeper than the screen has room for
    CHECK(d.links.empty() || d.links.back() != "zs-more:");

    // Loaded without Reddit's scripts every page has the site's name for a title: the subreddit or the post is better.
    std::string bare = list;
    bare.replace(bare.find("Tiny computers"), 14, "Reddit - The heart of the internet");
    CHECK_EQ(parse_reddit(bare).title, "Reddit");   // posts from more than one place (one has no subreddit)
    std::string bare_thread = thread;
    bare_thread.replace(bare_thread.find("A question : r/tiny"), 19, "Reddit - The heart of the internet");
    CHECK_EQ(parse_reddit(bare_thread).title, "A question : r/tiny");
    CHECK(has(parse_reddit("<zs-more></zs-more>" + thread), "More comments"));
    CHECK_EQ(reddit_plain("https://www.reddit.com/r/x/?solution=ab&js_challenge=1&sort=new&jsc_token=cd&jsc_orig_r="),
             "https://www.reddit.com/r/x/?sort=new");
    CHECK_EQ(reddit_plain("https://www.reddit.com/r/x/?solution=ab"), "https://www.reddit.com/r/x/");

    // Not Reddit's markup: read as any page.
    d = parse_reddit("<title>Plain</title><h1>Hello</h1><p>World</p>");
    CHECK_EQ(d.title, "Plain");
    CHECK(has(d, "Hello") && has(d, "World"));
}


int main() {
    reddit_tests();
    web_tests();
    // ---- Markdown blocks
    {
        Doc d = parse_markdown(
            "# ZeroOS\n"
            "\n"
            "Some **bold** and `code`, a [link](docs/KEYS.md) and https://example.com.\n"
            "continued line.\n"
            "\n"
            "## How it works\n"
            "\n"
            "- one\n"
            "- two\n"
            "  - nested\n"
            "1. first\n"
            "\n"
            "> quoted\n"
            "\n"
            "```sh\n"
            "  indented code\n"
            "```\n"
            "\n"
            "| Key | What |\n"
            "| --- | --- |\n"
            "| Esc | Back \\| home |\n"
            "\n"
            "---\n"
            "<!-- hidden -->\n"
            "![logo](x.png) [ref link][r]\n"
            "\n"
            "[r]: https://ref.example/\n");
        CHECK_EQ(d.title, "ZeroOS");
        CHECK(d.blocks.size() >= 12);
        CHECK(d.blocks[0].kind == Block::Heading && d.blocks[0].level == 1);
        const Block& p = d.blocks[1];
        CHECK(p.kind == Block::Para);
        CHECK_EQ(text_of(p), "Some bold and code, a link and https://example.com. continued line.");
        bool strong = false, code = false;
        for (auto& r : p.runs) {
            if (r.text == "bold") strong = r.style == Style::Strong;
            if (r.text == "code") code = r.style == Style::Code;
        }
        CHECK(strong);
        CHECK(code);
        CHECK_EQ(d.links.at(0), "docs/KEYS.md");
        CHECK_EQ(d.links.at(1), "https://example.com");
        CHECK(d.anchors.count("how-it-works"));
        CHECK(d.blocks[3].kind == Block::Item && d.blocks[3].level == 0);
        CHECK(d.blocks[5].kind == Block::Item && d.blocks[5].level == 1);
        CHECK_EQ(text_of(d.blocks[6]), "1. first");
        CHECK(d.blocks[7].kind == Block::Quote);
        CHECK(d.blocks[8].kind == Block::Pre && d.blocks[8].code);
        CHECK_EQ(text_of(d.blocks[8]), "  indented code");
        CHECK(d.blocks[9].kind == Block::Row && d.blocks[9].level == 1);
        CHECK_EQ(text_of(d.blocks[10]), "Esc  \xC2\xB7  Back | home");
        CHECK(d.blocks[11].kind == Block::Rule);
        Doc t = parse_markdown("| | State |\n| --- | --- |\n| a | b |\n");
        CHECK_EQ(text_of(t.blocks.at(0)), "State");
        // a picture is a block of its own; its alt text is kept
        CHECK(d.blocks[12].kind == Block::Image && d.blocks[12].image == 0);
        CHECK_EQ(text_of(d.blocks[12]), "logo");
        CHECK_EQ(d.images.at(0).src, "x.png");
        CHECK_EQ(text_of(d.blocks[13]), "ref link");
        CHECK_EQ(d.links.back(), "https://ref.example/");
    }
    // snake_case isn't emphasis, a lone * isn't either, unicode folds to the font
    {
        Doc d = parse_markdown("run zeroos_apps_update now, 2 * 3 \xE2\x86\x92 6 \xF0\x9F\x98\x80\n");
        CHECK_EQ(text_of(d.blocks.at(0)), "run zeroos_apps_update now, 2 * 3 -> 6");
    }
    // setext heading, duplicate heading ids
    {
        Doc d = parse_markdown("Title\n=====\n\n## Notes\n\n## Notes\n");
        CHECK(d.blocks.at(0).kind == Block::Heading);
        CHECK_EQ(d.title, "Title");
        CHECK(d.anchors.count("notes") && d.anchors.count("notes-1"));
    }
    CHECK_EQ(slug("Status: what is tested and what isn't"), "status-what-is-tested-and-what-isnt");
    CHECK_EQ(slug("M5Stack's app store"), "m5stacks-app-store");

    // ---- HTML
    {
        Doc d = parse_html(
            "<!doctype html><html><head><title>Hi &amp; bye</title><style>p{}</style></head>"
            "<body><script>var x = '<p>no</p>';</script><h1 id=top>Hello</h1>"
            "<p>Some <b>bold</b>\n   and <a href=\"/x\">a link</a>.</p>"
            "<ul><li>one</li><li>two <code>c</code></li></ul>"
            "<pre>line 1\n  line 2</pre><table><tr><th>A</th><th>B</th></tr><tr><td>1</td><td>2</td></tr></table>"
            "</body></html>");
        CHECK_EQ(d.title, "Hi & bye");
        CHECK(d.blocks.at(0).kind == Block::Heading);
        CHECK_EQ(text_of(d.blocks.at(1)), "Some bold and a link.");
        CHECK_EQ(d.links.at(0), "/x");
        CHECK(d.anchors.count("top") && d.anchors.at("top") == 0);
        CHECK(d.blocks.at(2).kind == Block::Item);
        CHECK_EQ(text_of(d.blocks.at(3)), "\xE2\x80\xA2 two c");
        CHECK(d.blocks.at(4).kind == Block::Pre);
        CHECK_EQ(text_of(d.blocks.at(4)), "line 1\n  line 2");
        CHECK(d.blocks.at(5).kind == Block::Row);
        CHECK_EQ(text_of(d.blocks.at(6)), "1  \xC2\xB7  2");
    }
    CHECK_EQ(decode_entities("&lt;a&gt; &#39;x&#x27; &copy;"), "<a> 'x' \xC2\xA9");

    // ---- layout
    {
        Doc d = parse_markdown("# T\n\nword word word word word word word word\n\n- item text that wraps around\n");
        auto lines = layout(d, 60, mono());   // 10 characters a line
        CHECK(lines.size() >= 5);
        CHECK(lines.at(0).rule);
        // "word word " fits, the third word wraps
        CHECK_EQ(lines.at(1).pieces.at(0).text, "word word");
        // wrapped list lines hang under the text, not the bullet
        size_t i = 1;
        while (i < lines.size() && lines[i].block != 2) ++i;
        CHECK(i + 1 < lines.size());
        CHECK_EQ(lines.at(i).pieces.at(0).text, "\xE2\x80\xA2 ");
        CHECK(lines.at(i + 1).pieces.at(0).x == 12);
        // nothing runs past the width
        for (auto& l : lines)
            for (auto& p : l.pieces) CHECK(p.x + mono().width(p.text, p.style) <= 60);
    }
    {
        // a word longer than the line breaks between characters
        Doc d = parse_markdown("https://example.com/a/very/long/path\n");
        auto lines = layout(d, 60, mono());
        CHECK(lines.size() >= 3);
        CHECK(lines.at(0).pieces.at(0).link == 0 && lines.at(1).pieces.at(0).link == 0);
    }

    // ---- addresses
    const std::string raw = "https://raw.githubusercontent.com/o/r/HEAD/README.md";
    CHECK_EQ(resolve_url(raw, "docs/KEYS.md#x"), "https://raw.githubusercontent.com/o/r/HEAD/docs/KEYS.md#x");
    CHECK_EQ(resolve_url("https://a.com/x/y/z.md", "../q.md"), "https://a.com/x/q.md");
    CHECK_EQ(resolve_url("https://a.com/x/y.md", "/root"), "https://a.com/root");
    CHECK_EQ(resolve_url("https://a.com/x/y.md", "#sec"), "https://a.com/x/y.md#sec");
    CHECK_EQ(resolve_url("https://a.com/x/y.md", "//b.org/p"), "https://b.org/p");
    CHECK_EQ(resolve_url("https://a.com/x", "https://c.net/"), "https://c.net/");
    CHECK_EQ(resolve_url("file:///home/pi/Notes/a.md", "b.md"), "file:///home/pi/Notes/b.md");
    CHECK_EQ(rewrite_url("https://github.com/o/r"), raw);
    CHECK_EQ(rewrite_url("https://github.com/o/r/blob/main/docs/A.md#k"),
             "https://raw.githubusercontent.com/o/r/main/docs/A.md#k");
    CHECK_EQ(rewrite_url("https://github.com/o/r/tree/main/apps/x"),
             "https://raw.githubusercontent.com/o/r/main/apps/x/README.md");
    CHECK_EQ(rewrite_url("https://github.com/o/r/releases/latest"), "https://github.com/o/r/releases/latest");
    CHECK_EQ(rewrite_url("https://example.com/"), "https://example.com/");
    // Wikipedia: the mobile layout, once, fragment and query kept.
    CHECK_EQ(rewrite_url("https://en.wikipedia.org/wiki/Raspberry_Pi"),
             "https://en.wikipedia.org/wiki/Raspberry_Pi?useformat=mobile");
    CHECK_EQ(rewrite_url("https://en.wikipedia.org/wiki/Raspberry_Pi#History"),
             "https://en.wikipedia.org/wiki/Raspberry_Pi?useformat=mobile#History");
    CHECK_EQ(rewrite_url("http://de.m.wikipedia.org/wiki/Pi?oldid=5"),
             "https://de.wikipedia.org/wiki/Pi?oldid=5&useformat=mobile");
    CHECK_EQ(rewrite_url("https://en.wikipedia.org/wiki/Pi?useformat=mobile"),
             "https://en.wikipedia.org/wiki/Pi?useformat=mobile");
    CHECK_EQ(rewrite_url("https://en.wikipedia.org/w/index.php?search=pi"), "https://en.wikipedia.org/w/index.php?search=pi");
    CHECK_EQ(rewrite_url("https://wikipedia.org/"), "https://wikipedia.org/");

    // DuckDuckGo Lite: the page opens at the results, past its form.
    {
        const std::string lite =
            "<html><body><form action=/lite/ method=post><table><tr><td>"
            "<input name=q value='raspberry pi'><input type=submit value=Search></td></tr></table></form>"
            "<p class='extra'>&nbsp;</p><table border=0><tr><td>[ Next Page &gt; ]</td></tr></table>"
            "<table border=0><tr><td>Zero-click info: <a href='https://en.wikipedia.org/wiki/Raspberry_Pi'>Raspberry Pi</a>"
            "</td></tr></table><table border=0><tr><td>1.&nbsp;</td><td><a href='https://www.raspberrypi.com/'>"
            "Official site</a></td></tr></table></body></html>";
        Doc d = parse_html(lite);
        size_t at = search_results_start(d, "https://lite.duckduckgo.com/lite/?q=raspberry+pi");
        CHECK(at > 0 && at < d.blocks.size());
        std::string t;
        for (auto& r : d.blocks[at].runs) t += r.text;
        CHECK(t.find("Zero-click info") != std::string::npos);
        CHECK_EQ(search_results_start(d, "https://example.com/"), size_t(0));
        Doc none = parse_html("<form><input name=q></form><p>No results.</p>");
        CHECK_EQ(search_results_start(none, "https://lite.duckduckgo.com/lite/?q=zzz"), size_t(0));
    }
    CHECK_EQ(typed_url("example.com", "/home/pi"), "https://example.com");
    CHECK_EQ(typed_url("o/r", "/home/pi"), "https://github.com/o/r");
    CHECK_EQ(typed_url("~/Notes", "/home/pi"), "file:///home/pi/Notes");
    CHECK_EQ(typed_url("o/r/blob/main/A.md", "/home/pi"), "https://github.com/o/r/blob/main/A.md");
    CHECK_EQ(typed_url("example.com/a/b", "/home/pi"), "https://example.com/a/b");
    CHECK_EQ(typed_url("http://x", "/home/pi"), "http://x");
    CHECK_EQ(short_url(raw + "#a"), "github.com/o/r/README.md");
    CHECK(content_kind(raw, "text/plain; charset=utf-8", "# hi") == Kind::Markdown);
    CHECK(content_kind("https://x.org/", "text/html", "") == Kind::Html);
    CHECK(content_kind("https://x.org/LICENSE", "text/plain", "MIT") == Kind::Text);
    CHECK(content_kind("https://x.org/a", "", "<!DOCTYPE html><p>") == Kind::Html);
    CHECK(!unsupported_by_name("https://x.org/a.png"));
    CHECK(image_by_name("https://x.org/a.PNG"));
    CHECK(unsupported_by_name("https://x.org/a.svg"));
    CHECK(!unsupported_by_name("https://x.org/a.md"));

    // ---- pictures: block ones, and the ones that stay text
    {
        Doc d = parse_html(
            "<p>Before <img src=\"/logo.png\" alt=\"Logo\" width=\"272\" height=\"92\"> after</p>"
            "<p>Icon <img src=\"i.png\" width=\"16\" height=\"16\" alt=\"star\"> and "
            "<img src=\"b.svg\" alt=\"badge\"> <a href=\"/x\"><img src=\"p.jpg\"></a></p>");
        CHECK_EQ(d.images.size(), size_t(2));
        CHECK_EQ(d.images.at(0).src, "/logo.png");
        CHECK_EQ(d.images.at(0).w, 272);
        CHECK_EQ(d.images.at(1).src, "p.jpg");
        CHECK_EQ(d.images.at(1).link, 0);
        CHECK_EQ(text_of(d.blocks.at(0)), "Before");
        CHECK(d.blocks.at(1).kind == Block::Image);
        CHECK_EQ(text_of(d.blocks.at(2)), "after");
        CHECK_EQ(text_of(d.blocks.at(3)), "Icon [image: star] and [image: badge]");
        CHECK(d.blocks.at(4).kind == Block::Image && d.blocks.at(4).image == 1);

        // not loaded: alt text (or nothing); loaded: strips of kImageStrip
        Metrics m = mono();
        std::vector<Line> ls = layout(d, 300, m);
        int strips = 0;
        for (auto& l : ls) strips += l.image >= 0;
        CHECK_EQ(strips, 0);
        m.image_size = [](int i, int& w, int& h) {
            if (i != 0) return false;
            w = 272;
            h = 40;
            return true;
        };
        ls = layout(d, 300, m);
        std::vector<int> ys;
        for (auto& l : ls)
            if (l.image == 0) {
                ys.push_back(l.image_y);
                CHECK_EQ(l.image_x, 14);   // centred
            }
        CHECK(ys == std::vector<int>({0, 16, 32}));

        // a picture in Markdown, in a link
        Doc md = parse_markdown("[![Shot](shot.png)](https://x.org/)\n\n![badge](https://img.shields.io/b)\n");
        CHECK_EQ(md.images.size(), size_t(1));
        CHECK_EQ(md.images.at(0).link, 0);
        CHECK_EQ(text_of(md.blocks.at(1)), "[image: badge]");
    }
    // ---- decoding pictures
    {
        Picture p;
        CHECK(decode_picture(bmp(400, 100, 255, 0, 0), 0, 0, 308, 120, 0, p));
        CHECK_EQ(p.w, 308);   // shrunk to the width, shape kept
        CHECK_EQ(p.h, 77);
        CHECK_EQ(p.pixels.size(), size_t(308 * 77));
        CHECK_EQ(int(p.pixels[0]), 0xF800);   // red in RGB565
        CHECK(decode_picture(bmp(100, 50, 0, 0, 255), 0, 0, 308, 120, 0, p));
        CHECK_EQ(p.w, 100);   // never enlarged
        CHECK(decode_picture(bmp(544, 184, 0, 255, 0), 272, 92, 308, 120, 0, p));
        CHECK_EQ(p.w, 272);   // the size the page asks for
        CHECK_EQ(p.h, 92);
        CHECK(decode_picture(bmp(100, 400, 0, 0, 0), 0, 0, 308, 120, 0, p));
        CHECK_EQ(p.h, 120);   // tall: fits the screen's height
        CHECK_EQ(p.w, 30);
        CHECK(!decode_picture(bmp(1, 1, 0, 0, 0), 0, 0, 308, 120, 0, p));   // a tracking pixel
        CHECK(!decode_picture("<html>", 0, 0, 308, 120, 0, p));
        std::string bytes;
        CHECK(data_uri("data:image/bmp;base64," + base64(bmp(40, 20, 0, 255, 0)), bytes));
        CHECK(decode_picture(bytes, 0, 0, 308, 120, 0, p));
        CHECK_EQ(int(p.pixels[5]), 0x07E0);
        CHECK(data_uri("data:text/plain,a%20b", bytes));
        CHECK_EQ(bytes, "a b");
        CHECK(!data_uri("https://x.org/a.png", bytes));
    }
    // ---- forms
    {
        Doc d = parse_html(
            "<form action=\"/search\" name=\"f\">"
            "<input name=\"ie\" value=\"ISO-8859-1\" type=\"hidden\">"
            "<input name=\"q\" title=\"Search\" value=\"\">"
            "<input value=\"Google Search\" name=\"btnG\" type=\"submit\">"
            "<input value=\"Lucky\" name=\"btnI\" type=\"submit\">"
            "</form>"
            "<form method=\"post\" action=\"login\">"
            "<input name=\"user\"><input type=\"password\" name=\"pw\">"
            "<label><input type=\"checkbox\" name=\"keep\"> Remember me</label>"
            "<input type=\"radio\" name=\"s\" value=\"a\" checked><input type=\"radio\" name=\"s\" value=\"b\">"
            "<select name=\"lang\"><option value=\"en\">English<option value=\"fr\" selected>Fran&ccedil;ais</select>"
            "<textarea name=\"note\">hi there</textarea>"
            "<button>Log in</button>"
            "</form>");
        CHECK_EQ(d.forms.size(), size_t(2));
        CHECK_EQ(d.fields.size(), size_t(12));
        CHECK_EQ(text_fields(d, 0), 1);
        CHECK_EQ(text_fields(d, 1), 3);
        int q = 1;
        CHECK_EQ(href_field(d.links.at(size_t(d.fields[1].link))), q);
        CHECK_EQ(shown(d.blocks.at(0)), "[              ] [ Google Search ] [ Lucky ]");
        d.fields[1].value = "zero os";
        update_field(d, 1);
        CHECK_EQ(shown(d.blocks.at(0)), "[zero os       ] [ Google Search ] [ Lucky ]");
        Submission s = submit_form(d, 0, -1, "https://www.google.com/?hl=en#top");
        CHECK(!s.is_post);
        CHECK_EQ(s.url, "https://www.google.com/search?ie=ISO-8859-1&q=zero+os&btnG=Google+Search");
        s = submit_form(d, 0, 3, "https://www.google.com/");
        CHECK_EQ(s.url, "https://www.google.com/search?ie=ISO-8859-1&q=zero+os&btnI=Lucky");

        d.fields[4].value = "me";
        d.fields[5].value = "a&b c";
        update_field(d, 5);
        toggle_field(d, 6);   // the checkbox
        toggle_field(d, 8);   // the second radio
        CHECK(!d.fields[7].checked);
        s = submit_form(d, 1, -1, "https://x.org/a/b");
        CHECK(s.is_post);
        CHECK_EQ(s.url, "https://x.org/a/login");
        CHECK_EQ(s.post, "user=me&pw=a%26b+c&keep=on&s=b&lang=fr&note=hi+there");
        std::string all;
        for (auto& b : d.blocks) all += shown(b) + "|";
        CHECK(all.find("[*****         ]") != std::string::npos);
        CHECK(all.find("[x] Remember me") != std::string::npos);
        CHECK(all.find("( ) (*)") != std::string::npos);
        CHECK(all.find("[Fran\xC3\xA7" "ais v]") != std::string::npos);
        CHECK(all.find("[ Log in ]") != std::string::npos);
    }
    // ---- text encoding, search
    {
        CHECK_EQ(to_utf8("caf\xE9", "text/html; charset=ISO-8859-1"), "caf\xC3\xA9");
        CHECK_EQ(to_utf8("\x93hi\x94", "text/html; charset=windows-1252"), "\xE2\x80\x9Chi\xE2\x80\x9D");
        CHECK_EQ(to_utf8("caf\xC3\xA9", "text/html"), "caf\xC3\xA9");
        CHECK_EQ(to_utf8("<meta charset=\"latin1\">caf\xE9", ""), "<meta charset=\"latin1\">caf\xC3\xA9");
        CHECK_EQ(to_utf8("bad \xE9 bytes", ""), "bad \xC3\xA9 bytes");
        CHECK_EQ(typed_url("raspberry pi", "/home/pi"), "https://lite.duckduckgo.com/lite/?q=raspberry+pi");
        CHECK_EQ(typed_url("weather", "/home/pi"), "https://lite.duckduckgo.com/lite/?q=weather");
        CHECK_EQ(typed_url("localhost", "/home/pi"), "https://localhost");
        CHECK_EQ(typed_url("localhost:8080", "/home/pi"), "https://localhost:8080");
    }

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("browser_test: all passed\n");
    return 0;
}
