#include "TimelyLevels.hpp"

#include <Geode/modify/DailyLevelPage.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace lazer::timely {

namespace {
    // No answer from the server (or the download) by then: say so.
    constexpr double LOADING_TIMEOUT_S = 20.0;

    // While a level is awaited: how often GD's page is checked on.
    constexpr double NUDGE_EVERY_S = 3.0;

    struct Slot {
        Ref<DailyLevelPage> page;
        double loadingSince = -1;
        double nudgedAt = -1;
    };
    std::array<Slot, 3> g_slots;

    Slot& slot(GJTimedLevelType type) {
        return g_slots[std::clamp(static_cast<int>(type), 0, 2)];
    }

    double now() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }

    // The claim button of GD's node: the menu item wired to its onClaimReward.
    CCMenuItem* claimButton(DailyLevelNode* node) {
        if (!node) return nullptr;
        auto target = static_cast<SEL_MenuHandler>(&DailyLevelNode::onClaimReward);
        std::function<CCMenuItem*(CCNode*)> find = [&](CCNode* parent) -> CCMenuItem* {
            for (auto child : CCArrayExt<CCNode*>(parent->getChildren())) {
                if (auto item = typeinfo_cast<CCMenuItem*>(child); item && item->m_pfnSelector == target) return item;
                if (auto found = find(child)) return found;
            }
            return nullptr;
        };
        return find(node);
    }

    bool shown(CCNode* node, CCNode* upTo) {
        for (auto n = node; n && n != upTo; n = n->getParent()) {
            if (!n->isVisible()) return false;
        }
        return node != nullptr;
    }

    // GD keeps the timer as "now plus what's left", but which "now" differs
    // between its builds (the full Unix time, or the low bits of it the way
    // its page counts): whichever leaves a sane amount is the one it used.
    int secondsLeft(GJTimedLevelType type) {
        auto glm = GameLevelManager::sharedState();
        double timer = glm->getDailyTimer(type);
        if (timer <= 0) return 0;
        using namespace std::chrono;
        auto ms = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        double full = ms / 1000.0;
        double masked = ((ms / 1000 & 0xfffff) * 1000 + ms % 1000) / 1000.0;
        constexpr double SANE = 400.0 * 86400;
        for (double nowValue : {full, masked}) {
            double left = timer - nowValue;
            if (left >= 0 && left < SANE) return static_cast<int>(left);
        }
        return 0;
    }

    void makePage(Slot& s, GJTimedLevelType type) {
        auto page = DailyLevelPage::create(type);
        if (!page) return;
        // Never shown or touched: GD's popup registers touches at a forced
        // priority (see the hook below) and would take Escape.
        page->setUserObject("hidden"_spr, CCBool::create(true));
        page->setTouchEnabled(false);
        page->setKeypadEnabled(false);
        page->setVisible(false);
        s.page = page;
        s.loadingSince = now();
        s.nudgedAt = s.loadingSince;
        log::debug("Timely: made GD's {} page", static_cast<int>(type));
    }

    void dropPage(Slot& s) {
        if (!s.page) return;
        // GD is left with no pointer to it.
        auto glm = GameLevelManager::sharedState();
        if (glm->m_GJDailyLevelDelegate == s.page.data()) glm->m_GJDailyLevelDelegate = nullptr;
        if (glm->m_levelDownloadDelegate == s.page.data()) glm->m_levelDownloadDelegate = nullptr;
        s.page->removeFromParentAndCleanup(true);
        s.page = nullptr;
    }
}

void attach(GJTimedLevelType type, CCNode* host) {
    auto& s = slot(type);
    if (!host) return;
    auto glm = GameLevelManager::sharedState();
    if (s.page && !s.page->m_dailyNode) {
        // A page kept from an earlier visit that has no level. GD makes its
        // page anew on every open and the page counts on that: only when
        // it's made does it ask the server, and sign up for the level's
        // download; later it asks at most once more (when the countdown
        // runs out). So ours is made anew too, and the server asked again
        // if the countdown it had is over (or it never had one).
        dropPage(s);
        if (secondsLeft(type) <= 0) glm->resetDailyLevelState(type);
    }
    if (!s.page) makePage(s, type);
    if (!s.page) return;
    auto page = s.page.data();
    if (page->getParent() != host) {
        page->removeFromParentAndCleanup(false);
        host->addChild(page, -1000);
    }
    // GD wires a page up as the server's delegate when it's made: another
    // page since (GD's own, or another type's) would have taken over.
    glm->m_GJDailyLevelDelegate = page;
    // Back from a play: the node is rebuilt from its level, so what it
    // shows (the claim button) is current.
    if (page->m_dailyNode) page->refreshDailyPage();
}

void detach(GJTimedLevelType type) {
    auto& s = slot(type);
    if (s.page) s.page->removeFromParentAndCleanup(false);
}

Status status(GJTimedLevelType type) {
    Status st;
    auto& s = slot(type);
    auto page = s.page.data();
    auto glm = GameLevelManager::sharedState();
    st.dailyID = glm->getDailyID(type);
    st.activeID = glm->getActiveDailyID(type);
    if (!page) {
        st.state = State::Failed;
        return st;
    }
    st.secondsLeft = secondsLeft(type);
    auto node = page->m_dailyNode;
    if (node && node->m_level) {
        st.state = State::Ready;
        st.level = node->m_level;
        st.dailyID = node->m_level->m_dailyID.value() > 0 ? node->m_level->m_dailyID.value() : st.dailyID;
        // GD files a download of the level as a new object: that one has the
        // data and the progress, while the node keeps the old one.
        if (auto saved = glm->getSavedDailyLevel(st.dailyID); saved && saved != st.level && !std::string(saved->m_levelString).empty()) {
            st.level = saved;
        }
        st.downloading = std::string(st.level->m_levelString).empty();
        st.completed = GameStatsManager::sharedState()->hasCompletedDailyLevel(st.dailyID);
        auto claim = claimButton(node);
        st.claimable = claim && shown(claim, page);
        st.skippable = node->m_skipButton && shown(node->m_skipButton, page);
        s.loadingSince = -1;
    } else {
        // No level on GD's page. (Its m_gettingDailyStatus says nothing
        // here: it's set by the page's one later request and never cleared.)
        // The server's answer is in once GD knows the current ID.
        bool answered = st.dailyID > 0 || glm->hasDailyStateBeenLoaded(type);
        if (answered && !page->m_downloadStarted && GameStatsManager::sharedState()->hasCompletedDailyLevel(st.dailyID)) {
            // Its reward was claimed (GD's record of a daily as completed
            // is the claim): GD shows no level then, until the next is set.
            st.state = State::Waiting;
            st.completed = true;
            s.loadingSince = -1;
        } else {
            st.state = State::Loading;
            st.downloading = answered;
            double t = now();
            if (s.loadingSince < 0) s.loadingSince = s.nudgedAt = t;
            if (answered && !page->m_downloadStarted && t - s.nudgedAt > NUDGE_EVERY_S) {
                // The level is taking a while. GD has one listener for
                // level downloads, the last who asked for one (a level's
                // page, song select starting a level), and GD's page only
                // signs up when it's made: an answer that went elsewhere
                // left the level saved with nothing shown.
                s.nudgedAt = t;
                auto saved = glm->getSavedDailyLevel(st.dailyID);
                if (saved && !std::string(saved->m_levelString).empty()) {
                    // GD's own "is it here yet": the node, from the saved level.
                    page->createNodeIfLoaded();
                } else if (!glm->m_levelDownloadDelegate) {
                    // Not here, and nobody is listening: listened for and
                    // asked for again (GD drops a request already under way).
                    glm->m_levelDownloadDelegate = page;
                    glm->downloadLevel(page->m_downloadLevelID, false, 0);
                }
            }
            if (t - s.loadingSince > LOADING_TIMEOUT_S) st.state = State::Failed;
        }
    }
    st.version = static_cast<unsigned>(st.state) * 7919u
        ^ static_cast<unsigned>(reinterpret_cast<uintptr_t>(st.level)) * 31u
        ^ static_cast<unsigned>(st.dailyID) * 131u
        ^ static_cast<unsigned>(st.activeID) * 17u
        ^ (st.completed ? 0x100u : 0u) ^ (st.claimable ? 0x200u : 0u) ^ (st.skippable ? 0x400u : 0u)
        ^ (st.downloading ? 0x800u : 0u);
    return st;
}

void refresh(GJTimedLevelType type) {
    auto& s = slot(type);
    if (!s.page) return;
    if (s.page->m_dailyNode) s.page->refreshDailyPage();
    // Nothing to rebuild: the server is asked again.
    else if (!s.page->m_downloadStarted) retry(type);
}

void retry(GJTimedLevelType type) {
    auto& s = slot(type);
    if (!s.page) return;
    // GD's page gives up after a failure; a fresh one asks again from the start.
    Ref<CCNode> host = s.page->getParent();
    dropPage(s);
    GameLevelManager::sharedState()->resetDailyLevelState(type);
    if (host) attach(type, host);
}

void claim(GJTimedLevelType type) {
    auto& s = slot(type);
    if (!s.page || !s.page->m_dailyNode) return;
    auto node = s.page->m_dailyNode;
    if (auto button = claimButton(node)) {
        log::info("Timely: claiming the {} reward", static_cast<int>(type));
        button->activate();
    }
}

void skip(GJTimedLevelType type) {
    auto& s = slot(type);
    if (!s.page || !s.page->m_dailyNode) return;
    auto node = s.page->m_dailyNode;
    if (!node->m_level) return;
    log::info("Timely: skipping the {} level", static_cast<int>(type));
    s.loadingSince = now();
    s.page->skipDailyLevel(node, node->m_level);
}

std::string timeLeft(int seconds) {
    seconds = std::max(0, seconds);
    int days = seconds / 86400;
    int hours = seconds / 3600 % 24;
    int minutes = seconds / 60 % 60;
    int secs = seconds % 60;
    if (days > 0) return fmt::format("{}d {}h {:02}m", days, hours, minutes);
    if (hours > 0) return fmt::format("{}h {:02}m {:02}s", hours, minutes, secs);
    return fmt::format("{}m {:02}s", minutes, secs);
}

} // namespace lazer::timely

// Our hidden pages must never grab touches (FLAlertLayer registers at a very
// high priority and swallows everything).
class $modify(LazerHiddenDailyPage, DailyLevelPage) {
    void registerWithTouchDispatcher() {
        if (this->getUserObject("hidden"_spr)) return;
        DailyLevelPage::registerWithTouchDispatcher();
    }

    // GD adds what a claim shows to the page itself: a weekly or event
    // level's chest (RewardUnlockLayer), a daily's orbs and diamonds
    // (CurrencyRewardLayer). On our hidden page that's out of sight, yet the
    // chest is a popup: it takes every touch and the back key, and waits for
    // a tap on a close button nobody can see (#72). Both go over song select
    // instead, where GD's page would have shown them.
    void claimLevelReward(DailyLevelNode* node, GJGameLevel* level, CCPoint position) {
        DailyLevelPage::claimLevelReward(node, level, position);
        if (!this->getUserObject("hidden"_spr)) return;
        auto scene = CCDirector::get()->getRunningScene();
        if (!scene) return;
        std::vector<Ref<CCNode>> shown;
        for (auto child : CCArrayExt<CCNode*>(this->getChildren())) {
            if (typeinfo_cast<RewardUnlockLayer*>(child) || typeinfo_cast<CurrencyRewardLayer*>(child)) shown.emplace_back(child);
        }
        for (auto& child : shown) {
            int z = 105;
            for (auto other : CCArrayExt<CCNode*>(scene->getChildren())) z = std::max(z, other->getZOrder() + 1);
            child->removeFromParentAndCleanup(false);
            scene->addChild(child, z);
        }
    }
};
