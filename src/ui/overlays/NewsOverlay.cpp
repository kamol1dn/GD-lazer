#include "NewsOverlay.hpp"

#include "../../audio/Sfx.hpp"
#include "../core/Text.hpp"
#include "Dialog.hpp"
#include "LevelFacts.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <optional>

using namespace geode::prelude;

namespace lazer {

namespace {
    // NewsOverlay.cs: OverlayColourScheme.Purple.
    constexpr theme::Scheme SCHEME {255};

    constexpr float HORIZONTAL_PADDING = 50.f; // ArticleListing: WaveOverlayContainer.HORIZONTAL_PADDING
    constexpr float LIST_PADDING = 20.f;       // ArticleListing: vertical padding
    constexpr float CARD_SPACING = 10.f;       // ArticleListing: FillFlow spacing
    // osu!'s cards fill the column; GD's art is the post, so the column stops
    // at a width where a whole card (picture and text) fits on screen.
    constexpr float MAX_WIDTH = 680.f;
    constexpr float CORNER_RADIUS = 6.f;       // NewsCard + its image container
    constexpr float FADE_DURATION = 500.f;     // OsuHoverContainer.FADE_DURATION (and NewsPostBackground's fade in)
    constexpr float TEXT_PADDING_X = 15.f;     // NewsCard: text padding
    constexpr float TEXT_PADDING_Y = 10.f;
    // NewsCard's title is 20 and its preview 12; GD's posts are the whole
    // text, read on phones too, so a little larger.
    constexpr float TITLE_SIZE = 22.f;
    constexpr float TEXT_SIZE = 16.f;
    constexpr float DATE_SIZE = 12.f;          // DateContainer: 10 SemiBold, padding 20 / 5
    // Pictures keep their shape up to this height / width (GD's are 800x454).
    constexpr float MAX_PICTURE_ASPECT = 0.6f;
    constexpr float SPIN_SPEED = 300.f;

    // GJMusicAction codes GD's NewsPopup reacts to: 11 = the feed was updated;
    // 9-11 failing = the feed couldn't be fetched.
    constexpr int FEED_UPDATED = 11;
    constexpr float LOADING_TIMEOUT = 20.f;
    // MenuLayer::onNews grants this (GD 2.209: "Checked out the news").
    constexpr char const* NEWS_ACHIEVEMENT = "geometry.ach.moreGames";

    bool nodeContains(CCNode* node, CCPoint world) {
        auto local = node->convertToNodeSpace(world);
        auto size = node->getContentSize();
        return local.x >= 0 && local.y >= 0 && local.x <= size.width && local.y <= size.height;
    }

    bool sameColour(ccColor3B a, ccColor3B b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

    // GD's text colour tags (<cj>...</c>), as its MultilineBitmapFont reads them.
    std::optional<ccColor3B> tagColour(char c) {
        switch (c) {
            case 'b': return ccColor3B {74, 82, 225};
            case 'g': return ccColor3B {64, 227, 72};
            case 'l': return ccColor3B {96, 171, 239};
            case 'j': return ccColor3B {50, 200, 255};
            case 'y': return ccColor3B {255, 255, 0};
            case 'o': return ccColor3B {255, 165, 75};
            case 'r': return ccColor3B {255, 90, 90};
            case 'p': return ccColor3B {255, 0, 255};
            case 'a': return ccColor3B {150, 50, 255};
            case 'd': return ccColor3B {255, 150, 255};
            case 'c': return ccColor3B {255, 255, 150};
            case 'f': return ccColor3B {150, 255, 255};
            case 's': return ccColor3B {255, 220, 65};
            default: return std::nullopt;
        }
    }

    // ":party:" -> one of GD's emotes, when GD knows the name.
    bool isEmote(std::string const& name) {
        if (name.empty() || name.size() > 32) return false;
        for (unsigned char c : name) {
            if (!std::isalnum(c) && c != '_' && c != '-') return false;
        }
        return EmoteSprite::defForName(name) != nullptr;
    }

    // A run of one colour, or an emote, inside a word.
    struct Piece {
        std::string text;
        ccColor3B colour;
        std::string emote;
    };
    using Word = std::vector<Piece>;

    // GD's news text -> lines (at its own line breaks) of words.
    std::vector<std::vector<Word>> parseText(std::string const& s, ccColor3B base) {
        std::vector<std::vector<Word>> lines(1);
        Word word;
        ccColor3B colour = base;
        auto endWord = [&] {
            if (!word.empty()) lines.back().push_back(std::move(word));
            word.clear();
        };
        for (size_t i = 0; i < s.size();) {
            char c = s[i];
            if (c == '<') {
                if (s.compare(i, 4, "</c>") == 0) { colour = base; i += 4; continue; }
                if (i + 3 < s.size() && s[i + 1] == 'c' && s[i + 3] == '>') {
                    colour = tagColour(s[i + 2]).value_or(base);
                    i += 4;
                    continue;
                }
            }
            if (c == ':') {
                auto end = s.find(':', i + 1);
                if (end != std::string::npos) {
                    auto name = s.substr(i + 1, end - i - 1);
                    if (isEmote(name)) {
                        word.push_back({"", colour, name});
                        i = end + 1;
                        continue;
                    }
                }
            }
            if (c == ' ') { endWord(); i++; continue; }
            if (c == '\n') { endWord(); lines.emplace_back(); i++; continue; }
            if (c == '\r') { i++; continue; }
            if (!word.empty() && word.back().emote.empty() && sameColour(word.back().colour, colour)) {
                word.back().text += c;
            } else {
                word.push_back({std::string(1, c), colour, ""});
            }
            i++;
        }
        endWord();
        return lines;
    }

    // Wrapped text with GD's colours and emotes. Origin bottom-left; the content
    // size is the block's.
    CCNode* makeRichText(std::string const& text, Weight weight, float size, float maxWidth, ccColor3B base) {
        auto measure = [&](std::string const& s) { return makeText(s, weight, size)->getScaledContentSize().width; };
        float space = measure("a a") - measure("aa");
        float emoteSize = size * 1.05f;
        float lineHeight = size * 1.15f;
        auto wordWidth = [&](Word const& w) {
            float sum = 0;
            for (auto& p : w) sum += p.emote.empty() ? measure(p.text) : emoteSize;
            return sum;
        };

        // Greedy wrap, by words.
        std::vector<std::vector<Word const*>> lines;
        auto parsed = parseText(text, base);
        for (auto& hard : parsed) {
            std::vector<Word const*> line;
            float x = 0;
            for (auto& word : hard) {
                float w = wordWidth(word);
                if (!line.empty() && x + space + w > maxWidth) {
                    lines.push_back(std::move(line));
                    line.clear();
                    x = 0;
                }
                x += (line.empty() ? 0 : space) + w;
                line.push_back(&word);
            }
            lines.push_back(std::move(line));
        }
        while (!lines.empty() && lines.back().empty()) lines.pop_back();

        auto holder = CCNode::create();
        float height = lineHeight * lines.size();
        float width = 0;
        for (size_t i = 0; i < lines.size(); i++) {
            float top = height - lineHeight * i;
            float x = 0;
            float runX = 0;
            std::string run;
            ccColor3B runColour = base;
            auto flush = [&] {
                if (run.empty()) return;
                auto label = makeText(run, weight, size);
                label->setColor(runColour);
                label->setAnchorPoint({0, 1});
                label->setPosition({runX, top});
                holder->addChild(label);
                x = runX + label->getScaledContentSize().width;
                run.clear();
            };
            bool first = true;
            for (auto word : lines[i]) {
                bool spaceBefore = !first;
                first = false;
                for (auto& piece : *word) {
                    if (!piece.emote.empty()) {
                        flush();
                        if (spaceBefore) x += space;
                        if (auto emote = EmoteSprite::createWithName(piece.emote)) {
                            float h = emote->getContentSize().height;
                            if (h > 0) emote->setScale(emoteSize / h);
                            emote->setAnchorPoint({0, 0.5f});
                            emote->setPosition({x, top - size * 0.5f});
                            holder->addChild(emote);
                            x += emote->getScaledContentSize().width;
                        }
                    } else if (!run.empty() && sameColour(runColour, piece.colour)) {
                        run += (spaceBefore ? " " : "") + piece.text;
                    } else {
                        flush();
                        if (spaceBefore) x += space;
                        runX = x;
                        run = piece.text;
                        runColour = piece.colour;
                    }
                    spaceBefore = false;
                }
            }
            flush();
            width = std::max(width, x);
        }
        holder->setContentSize({width, height});
        return holder;
    }

    // "November 28, 2026" -> "28 NOV 2026" (DateContainer: ToLocalisedMediumDate().ToUpper()).
    std::string formatDate(std::string const& date) {
        static constexpr std::array<char const*, 12> MONTHS {
            "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC",
        };
        std::string upper = date;
        for (auto& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        auto space = upper.find(' ');
        auto comma = upper.find(',');
        if (space == std::string::npos || comma == std::string::npos || comma < space || upper.size() < 3) return upper;
        auto month = upper.substr(0, 3);
        auto day = upper.substr(space + 1, comma - space - 1);
        auto year = upper.substr(comma + 1);
        year.erase(0, year.find_first_not_of(' '));
        if (std::find_if(MONTHS.begin(), MONTHS.end(), [&](char const* m) { return month == m; }) == MONTHS.end()) return upper;
        return fmt::format("{} {} {}", day, month, year);
    }
}

NewsOverlay* NewsOverlay::create(float topInset, std::function<void()> onRead) {
    auto ret = new NewsOverlay();
    if (ret->init(topInset, std::move(onRead))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

NewsOverlay::~NewsOverlay() {
    // GD's manager keeps a plain pointer to us.
    MusicDownloadManager::sharedState()->removeMusicDownloadDelegate(this);
}

bool NewsOverlay::init(float topInset, std::function<void()> onRead) {
    // NewsHeader: OsuIcon.News, "news", "get up-to-date on community happenings".
    if (!WaveOverlay::init(topInset, SCHEME, icon::NEWSPAPER, "news", "get up-to-date on community happenings")) {
        return false;
    }
    m_onRead = std::move(onRead);
    auto size = bodySize();
    m_columnWidth = std::min(MAX_WIDTH * m_k, size.width - HORIZONTAL_PADDING * m_k * 2);
    m_columnX = (size.width - m_columnWidth) / 2;

    m_scroll = ScrollArea::create(size);
    body()->addChild(m_scroll, 1);

    m_status = CCNode::create();
    m_status->setPosition({size.width / 2, size.height / 2});
    body()->addChild(m_status, 2);

    MusicDownloadManager::sharedState()->addMusicDownloadDelegate(this);
    return true;
}

// --- the feed ---

bool NewsOverlay::readFeed() {
    auto mdm = MusicDownloadManager::sharedState();
    // MusicDownloadManager::tryLoadNewsFeed, which GD's Windows build only has
    // inlined (in NewsPopup::init): read the copy on disk once.
    if (!mdm->m_triedToLoadNewsFeed) {
        mdm->m_triedToLoadNewsFeed = true;
        if (mdm->m_newsItems.empty()) mdm->parseNewsFeed();
    }
    // Our own copy: GD replaces its list whenever the feed is parsed again.
    std::vector<Post> posts;
    for (auto const& item : mdm->m_newsItems) {
        if (item.m_id <= 0) continue;
        // The bindings' names are the wrong way round: m_title holds the date
        // ("November 28, 2026") and m_subtitle the title (news.dat keys 2 and 3).
        Post post {item.m_id, item.m_subtitle, item.m_title, {}};
        for (auto const& b : item.m_blocks) {
            post.blocks.push_back({b.m_type, b.m_text, b.m_imageKey, b.m_imageWidth, b.m_imageHeight, b.m_isVideo, b.m_url});
        }
        posts.push_back(std::move(post));
    }
    std::stable_sort(posts.begin(), posts.end(), [](Post const& a, Post const& b) { return a.id > b.id; });
    m_posts = std::move(posts);
    return !m_posts.empty();
}

void NewsOverlay::markRead() {
    // NewsPopup::refreshFromManager: everything up to the newest post is read.
    auto mdm = MusicDownloadManager::sharedState();
    auto gm = GameManager::sharedState();
    if (mdm->m_latestNewsID > gm->m_newsLastReadID) gm->m_newsLastReadID = mdm->m_latestNewsID;
    if (m_onRead) m_onRead();
}

void NewsOverlay::setState(State state) {
    m_state = state;
    m_status->removeAllChildren();
    m_spinner = nullptr;
    m_status->setVisible(state != State::Cards);
    if (state == State::Cards) return;

    auto colour = theme::rgb(m_scheme.content2());
    char const* text = state == State::Loading ? "loading news..."
        : state == State::Error ? "couldn't load the news"
        : "no news yet";
    auto label = makeText(text, Weight::Regular, 20 * m_k);
    label->setColor(colour);
    m_status->addChild(label);
    if (state == State::Loading) {
        m_spinner = facts::makeSpinner(28 * m_k, theme::rgb(m_scheme.highlight1()));
        m_spinner->setPosition({0, 34 * m_k});
        m_status->addChild(m_spinner);
    }
    if (state == State::Error) {
        auto retry = makeText("tap to retry", Weight::SemiBold, 16 * m_k);
        retry->setColor(theme::rgb(m_scheme.highlight1()));
        retry->setPosition({0, -26 * m_k});
        m_status->addChild(retry);
    }
    // Hit area for the retry tap: around the text.
    m_status->setContentSize({300 * m_k, 120 * m_k});
    m_status->setAnchorPoint({0, 0});
    for (auto child : CCArrayExt<CCNode*>(m_status->getChildren())) {
        child->setPosition(child->getPosition() + ccp(150 * m_k, 60 * m_k));
    }
    m_status->setPosition({bodySize().width / 2 - 150 * m_k, bodySize().height / 2 - 60 * m_k});
}

void NewsOverlay::rebuild() {
    m_scroll->content()->removeAllChildren();
    m_cards.clear();
    m_cards.reserve(m_posts.size());
    m_pressed = nullptr;

    float y = LIST_PADDING * m_k;
    for (auto const& post : m_posts) {
        buildCard(post, y);
        y += CARD_SPACING * m_k;
    }
    if (!m_posts.empty()) y -= CARD_SPACING * m_k;
    m_scroll->setContentHeight(y + LIST_PADDING * m_k);
    // NewsOverlay: ScrollFlow.ScrollToStart() on each load.
    m_scroll->scrollTo(0, false);
    setState(m_posts.empty() ? State::Empty : State::Cards);
}

void NewsOverlay::buildCard(Post const& post, float& y) {
    float k = m_k;
    float w = m_columnWidth;
    float padX = TEXT_PADDING_X * k;
    Card card;

    // Built top-down (y going negative) into `col`, which is lifted once the height is known.
    auto node = CCNode::create();
    node->setAnchorPoint({0, 1});
    auto col = CCNode::create();
    node->addChild(col, 1);

    std::vector<Block const*> pictures, paragraphs, buttons;
    for (auto const& b : post.blocks) {
        if (b.type == 1 && !b.imageKey.empty()) pictures.push_back(&b);
        else if (b.type == 2 && !b.url.empty()) buttons.push_back(&b);
        else if (b.type == 0 && !b.text.empty()) paragraphs.push_back(&b);
    }

    auto addPicture = [&](Block const& b, float x, float width, float top) {
        float aspect = b.width > 0 && b.height > 0 ? float(b.height) / b.width : 454.f / 800.f;
        float height = width * std::min(aspect, MAX_PICTURE_ASPECT);
        auto holder = CCNode::create();
        holder->setContentSize({width, height});
        holder->setAnchorPoint({0, 1});
        holder->setPosition({x, top});
        col->addChild(holder, 1);

        // Until it's loaded: a dark well with a newspaper glyph (NewsPostBackground
        // falls back to the news header art). Background5 is the page's own colour.
        auto placeholder = RoundedBox::create({width, height}, CORNER_RADIUS * k, m_scheme.background6());
        placeholder->setPosition({width / 2, height / 2});
        holder->addChild(placeholder);
        auto glyph = makeIcon(icon::NEWSPAPER, std::min(48 * k, height * 0.3f));
        glyph->setColor(theme::rgb(m_scheme.background3()));
        glyph->setPosition({width / 2, height / 2});
        holder->addChild(glyph);

        auto picture = RoundedBox::create({width, height}, CORNER_RADIUS * k, {255, 255, 255, 255});
        picture->setPosition({width / 2, height / 2});
        picture->setVisible(false);
        holder->addChild(picture, 1);
        Picture pic;
        pic.key = b.imageKey;
        pic.box = picture;
        card.pictures.push_back(std::move(pic));

        RoundedBox* play = nullptr;
        if (b.video) {
            // A video: GD draws a play button on its thumbnail.
            float d = 64 * k;
            play = RoundedBox::create({d, d}, d / 2, {0, 0, 0, 150});
            play->setPosition({width / 2, height / 2});
            auto arrow = makeIcon(icon::PLAY, d * 0.4f);
            arrow->setPosition({d / 2 + d * 0.04f, d / 2});
            play->addChild(arrow, 1);
            holder->addChild(play, 2);
        }
        if (!b.url.empty()) card.links.push_back({holder, play, b.url, false, false});
        return holder;
    };

    // The date (and "new" for posts since the last visit), top right of the
    // picture, or of the text when there's none.
    auto addDate = [&](CCNode* parent, float right, float top) {
        auto label = makeText(formatDate(post.date), Weight::SemiBold, DATE_SIZE * k);
        float pillH = DATE_SIZE * k + 10 * k;
        float pillW = label->getScaledContentSize().width + 40 * k;
        auto bg = m_scheme.background6();
        bg.a = 128;
        auto pill = RoundedBox::create({pillW, pillH}, pillH / 2, bg);
        pill->setPosition({right - pillW / 2, top - pillH / 2});
        label->setPosition({pillW / 2, pillH / 2});
        pill->addChild(label, 1);
        parent->addChild(pill, 3);
        float left = right - pillW;
        if (post.id > m_lastReadAtOpen) {
            auto text = makeText("NEW", Weight::Bold, DATE_SIZE * k);
            text->setColor(theme::rgb(m_scheme.background6()));
            float newW = text->getScaledContentSize().width + 20 * k;
            auto marker = RoundedBox::create({newW, pillH}, pillH / 2, m_scheme.highlight1());
            marker->setPosition({left - 6 * k - newW / 2, top - pillH / 2});
            text->setPosition({newW / 2, pillH / 2});
            marker->addChild(text, 1);
            parent->addChild(marker, 3);
            left -= newW + 6 * k;
        }
        return right - left;
    };

    float cursor = 0; // distance down from the card's top
    float titleWidth = w - padX * 2;
    if (!pictures.empty()) {
        auto holder = addPicture(*pictures.front(), 0, w, 0);
        auto size = holder->getContentSize();
        addDate(holder, size.width - 15 * k, size.height - 10 * k); // DateContainer: margin top 10, right 15
        cursor = size.height;
    } else {
        float used = addDate(col, w - padX, -TEXT_PADDING_Y * k);
        titleWidth -= used + 10 * k;
    }

    cursor += TEXT_PADDING_Y * k;
    auto title = makeRichText(post.title, Weight::SemiBold, TITLE_SIZE * k, titleWidth, theme::CONTENT1);
    title->setPosition({padX, -cursor - title->getContentSize().height});
    col->addChild(title, 1);
    cursor += title->getContentSize().height;

    for (auto para : paragraphs) {
        cursor += 6 * k;
        auto text = makeRichText(para->text, Weight::Regular, TEXT_SIZE * k, w - padX * 2, theme::rgb(m_scheme.content2()));
        text->setPosition({padX, -cursor - text->getContentSize().height});
        col->addChild(text, 1);
        cursor += text->getContentSize().height;
    }

    for (size_t i = 1; i < pictures.size(); i++) {
        cursor += 10 * k;
        auto holder = addPicture(*pictures[i], padX, w - padX * 2, -cursor);
        cursor += holder->getContentSize().height;
    }

    // Link buttons, in a row that wraps.
    if (!buttons.empty()) {
        cursor += 12 * k;
        float h = 34 * k;
        float x = padX;
        for (auto b : buttons) {
            auto label = makeText(b->text.empty() ? b->url : b->text, Weight::SemiBold, 15 * k);
            auto glyph = makeIcon(icon::LINK, 13 * k);
            float bw = label->getScaledContentSize().width + glyph->getScaledContentSize().width + 44 * k;
            bw = std::min(bw, w - padX * 2);
            if (x > padX && x + bw > w - padX) {
                x = padX;
                cursor += h + 8 * k;
            }
            auto button = RoundedBox::create({bw, h}, h / 2, m_scheme.colour3());
            button->setAnchorPoint({0, 1});
            button->setPosition({x, -cursor});
            glyph->setPosition({18 * k + glyph->getScaledContentSize().width / 2, h / 2});
            button->addChild(glyph, 1);
            label->setAnchorPoint({0, 0.5f});
            label->setPosition({glyph->getPositionX() + glyph->getScaledContentSize().width / 2 + 8 * k, h / 2});
            float maxLabel = bw - (label->getPositionX() + 18 * k);
            if (label->getScaledContentSize().width > maxLabel && maxLabel > 0) {
                label->setScale(label->getScale() * maxLabel / label->getScaledContentSize().width);
            }
            button->addChild(label, 1);
            col->addChild(button, 1);
            card.links.push_back({button, button, b->url, true, false});
            x += bw + 8 * k;
        }
        cursor += h;
    }
    cursor += TEXT_PADDING_Y * k + 4 * k;

    float height = cursor;
    node->setContentSize({w, height});
    col->setPosition({0, height});
    auto bg = RoundedBox::create({w, height}, CORNER_RADIUS * k, m_scheme.background4());
    bg->setPosition({w / 2, height / 2});
    node->addChild(bg, 0);
    node->setPosition({m_columnX, -y});
    m_scroll->content()->addChild(node);

    card.node = node;
    card.bg = bg;
    card.top = y;
    card.height = height;
    m_cards.push_back(std::move(card));
    y += height;
}

// --- pictures ---

void NewsOverlay::requestPictures() {
    // Only what's on screen or a screen away: GD fetches them one by one.
    float viewTop = m_scroll->scroll();
    float viewH = m_scroll->getContentSize().height;
    for (auto& card : m_cards) {
        if (card.top + card.height < viewTop - viewH || card.top > viewTop + viewH * 2) continue;
        for (auto& pic : card.pictures) {
            if (!pic.tried) loadPicture(pic);
        }
    }
}

void NewsOverlay::loadPicture(Picture& pic) {
    if (pic.loaded) return;
    pic.tried = true;
    auto mdm = MusicDownloadManager::sharedState();
    auto path = mdm->pathForNewsImage(pic.key);
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) {
        if (auto texture = CCTextureCache::sharedTextureCache()->addImage(path.c_str(), false)) {
            pic.box->setTexture(texture);
            pic.box->setOpacity(0);
            pic.box->setVisible(true);
            // NewsPostBackground: FadeIn(500, Easing.OutQuint) once loaded.
            pic.alpha.set(0.f);
            pic.alpha.to(1.f, FADE_DURATION, Easing::OutQuint);
            pic.loaded = true;
            return;
        }
    }
    if (m_requested.insert(pic.key).second) mdm->downloadNewsImage(pic.key);
}

void NewsOverlay::newsImageDownloaded(std::string key) {
    for (auto& card : m_cards) {
        for (auto& pic : card.pictures) {
            if (pic.key == key) loadPicture(pic);
        }
    }
}

void NewsOverlay::newsImageFailed(std::string key) {
    // Keeps its placeholder; the next opening asks again.
    m_requested.erase(key);
}

// --- GD's manager ---

void NewsOverlay::musicActionFinished(GJMusicAction action) {
    if (static_cast<int>(action) != FEED_UPDATED || !isOpen()) return;
    std::vector<int> before;
    for (auto& p : m_posts) before.push_back(p.id);
    if (!readFeed()) return;
    std::vector<int> after;
    for (auto& p : m_posts) after.push_back(p.id);
    if (m_state != State::Cards || before != after) rebuild();
    markRead();
}

void NewsOverlay::musicActionFailed(GJMusicAction action) {
    int code = static_cast<int>(action);
    if (m_state == State::Loading && code >= 9 && code <= 11) setState(State::Error);
}

// --- opening ---

void NewsOverlay::onOpened() {
    auto gm = GameManager::sharedState();
    m_lastReadAtOpen = gm->m_newsLastReadID;

    // As MenuLayer::onNews does.
    auto am = AchievementManager::sharedState();
    if (am->percentForAchievement(NEWS_ACHIEVEMENT) < 100) {
        gm->completedAchievement(NEWS_ACHIEVEMENT);
        am->reportAchievementWithID(NEWS_ACHIEVEMENT, 100, false);
    }

    if (readFeed()) {
        rebuild();
    } else {
        // Nothing on disk yet: ask GD's server (MenuLayer usually already has).
        m_loadingFor = 0;
        setState(State::Loading);
        MusicDownloadManager::sharedState()->tryUpdateNewsFeed();
    }
    markRead();
}

void NewsOverlay::onUpdate(float dt) {
    if (m_spinner) m_spinner->setRotation(m_spinner->getRotation() + dt * SPIN_SPEED);

    if (m_state == State::Loading) {
        m_loadingFor += dt;
        auto mdm = MusicDownloadManager::sharedState();
        if (!mdm->m_newsItems.empty() && readFeed()) {
            rebuild();
            markRead();
        } else if (m_loadingFor > LOADING_TIMEOUT && !mdm->m_updatingNewsFeed) {
            setState(State::Error);
        }
    }
    if (m_state != State::Cards) return;

    requestPictures();

    auto mouse = geode::cocos::getMousePos();
    bool interactive = isOpen() && !m_drag.dragging() && !Dialog::isOpen() && m_scroll->containsWorldPoint(mouse);
    for (auto& card : m_cards) {
        for (auto& pic : card.pictures) {
            if (!pic.loaded) continue;
            pic.alpha.update(dt);
            pic.box->setOpacity(static_cast<GLubyte>(pic.alpha.get() * 255));
        }

        // OsuHoverContainer: Background4 -> Background3, 500 ms OutQuint.
        bool hovered = interactive && nodeContains(card.node, mouse);
        if (hovered != card.hovered) {
            if (hovered) sfx::hover(sfx::sound::BUTTON_HOVER); // HoverSampleSet.Button
            card.hover.to(hovered ? 1.f : 0.f, FADE_DURATION, Easing::OutQuint);
            card.hovered = hovered;
        }
        card.hover.update(dt);
        card.bg->setFillColor(theme::lerp(m_scheme.background4(), m_scheme.background3(), card.hover.get()));

        for (auto& link : card.links) {
            bool over = hovered && nodeContains(link.hit, mouse);
            if (over == link.hovered) continue;
            link.hovered = over;
            if (!link.bg) continue;
            if (link.button) {
                link.bg->setFillColor(over ? m_scheme.highlight1() : m_scheme.colour3());
            } else {
                auto play = m_scheme.highlight1();
                link.bg->setFillColor(over ? ccColor4B {play.r, play.g, play.b, 220} : ccColor4B {0, 0, 0, 150});
            }
        }
    }
}

// --- clicks ---

NewsOverlay::Link* NewsOverlay::linkAt(CCPoint world) {
    if (m_state != State::Cards || !m_scroll->containsWorldPoint(world)) return nullptr;
    for (auto& card : m_cards) {
        for (auto& link : card.links) {
            if (nodeContains(link.hit, world)) return &link;
        }
    }
    return nullptr;
}

void NewsOverlay::confirmLink(std::string const& url) {
    // osu!'s ExternalLinkOpener dialog; GD asks too before opening its news links.
    sfx::click(sfx::sound::BUTTON_SELECT);
    Dialog::show(icon::TRIANGLE_EXCLAMATION, "Caution",
        fmt::format("Are you sure you want to open the following link in a web browser?\n\n{}", url), {
            {"Open in browser", Dialog::Kind::Ok, [url] { web::openLinkInBrowser(url); }},
            {"Copy link", Dialog::Kind::Cancel, [url] { utils::clipboard::write(url); }},
            {"Cancel", Dialog::Kind::Cancel, nullptr},
        });
}

bool NewsOverlay::ccTouchBegan(CCTouch* touch, CCEvent* e) {
    if (!WaveOverlay::ccTouchBegan(touch, e)) return false;
    auto loc = touch->getLocation();
    m_pressed = linkAt(loc);
    m_retryPressed = m_state == State::Error && nodeContains(m_status, loc);
    m_drag.began(m_scroll, loc);
    return true;
}

void NewsOverlay::ccTouchMoved(CCTouch* touch, CCEvent*) {
    if (m_drag.moved(touch->getLocation())) m_pressed = nullptr;
}

void NewsOverlay::ccTouchEnded(CCTouch* touch, CCEvent* e) {
    WaveOverlay::ccTouchEnded(touch, e);
    bool scrolled = m_drag.ended();
    auto link = m_pressed;
    bool retry = m_retryPressed;
    m_pressed = nullptr;
    m_retryPressed = false;
    if (scrolled || !isOpen()) return;
    auto loc = touch->getLocation();
    if (link && linkAt(loc) == link) {
        confirmLink(link->url);
    } else if (retry && m_state == State::Error && nodeContains(m_status, loc)) {
        sfx::click(sfx::sound::DEFAULT_SELECT);
        m_loadingFor = 0;
        setState(State::Loading);
        MusicDownloadManager::sharedState()->tryUpdateNewsFeed();
    }
}

} // namespace lazer
