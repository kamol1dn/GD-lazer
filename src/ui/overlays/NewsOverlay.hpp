#pragma once

#include "../core/ScrollArea.hpp"
#include "WaveOverlay.hpp"

#include <Geode/Geode.hpp>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace lazer {

// GD 2.209's news feed as osu!'s news overlay (osu.Game/Overlays/NewsOverlay.cs):
// one scrolling column of NewsCards, newest first. GD's posts are a few
// sentences, so each card shows the whole post: its picture, the date, the
// title, the text (with GD's colour tags and emotes) and its link buttons.
// Opening it marks the news read, like GD's own news popup.
class NewsOverlay : public WaveOverlay, public MusicDownloadDelegate {
public:
    // `onRead` runs after the news has been marked read (the menu refreshes its badge).
    static NewsOverlay* create(float topInset, std::function<void()> onRead);
    ~NewsOverlay() override;

    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* e) override;
    void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* e) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* e) override;

    // MusicDownloadDelegate: GD's manager reports the feed and its pictures here.
    void musicActionFinished(GJMusicAction action) override;
    void musicActionFailed(GJMusicAction action) override;
    void newsImageDownloaded(std::string key) override;
    void newsImageFailed(std::string key) override;

protected:
    struct Block {
        int type = 0; // 0 text, 1 image, 2 link button (GD's NewsBlock)
        std::string text;
        std::string imageKey;
        int width = 0, height = 0;
        bool video = false;
        std::string url;
    };
    struct Post {
        int id = 0;
        std::string title;
        std::string date;
        std::vector<Block> blocks;
    };
    struct Picture {
        std::string key;
        RoundedBox* box = nullptr;    // the picture itself, faded in once loaded
        Tweened<float> alpha {0.f};
        bool loaded = false;
        bool tried = false;           // looked for on disk / asked GD for it
    };
    // Something on a card that opens a link: a picture or a button.
    struct Link {
        cocos2d::CCNode* hit = nullptr;
        RoundedBox* bg = nullptr;     // the play circle or the button
        std::string url;
        bool button = false;
        bool hovered = false;
    };
    struct Card {
        cocos2d::CCNode* node = nullptr;
        RoundedBox* bg = nullptr;
        Tweened<float> hover {0.f};
        bool hovered = false;
        float top = 0, height = 0;
        std::vector<Picture> pictures;
        std::vector<Link> links;
    };
    enum class State { Cards, Loading, Error, Empty };

    bool init(float topInset, std::function<void()> onRead);
    void onOpened() override;
    void onUpdate(float dt) override;

    bool readFeed();
    void rebuild();
    void buildCard(Post const& post, float& y);
    void setState(State state);
    void markRead();
    void requestPictures();
    void loadPicture(Picture& picture);
    Link* linkAt(cocos2d::CCPoint world);
    void confirmLink(std::string const& url);

    std::function<void()> m_onRead;
    std::vector<Post> m_posts;
    std::vector<Card> m_cards;
    std::set<std::string> m_requested; // pictures asked of GD's manager this session
    int m_lastReadAtOpen = 0;          // GD's last read id before this opening
    State m_state = State::Loading;
    float m_loadingFor = 0;

    float m_columnWidth = 0;
    float m_columnX = 0;
    ScrollArea* m_scroll = nullptr;
    ScrollDragger m_drag;
    cocos2d::CCNode* m_status = nullptr;
    cocos2d::CCNode* m_spinner = nullptr;
    Link* m_pressed = nullptr;
    bool m_retryPressed = false;
};

} // namespace lazer
