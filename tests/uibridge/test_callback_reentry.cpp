#include "FakeWebCore.h"

using namespace WTF;

#include "PortUIBridge.h"

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

int g_reentries = 0;
bool g_reentrySawAlert = true;
bool g_reentryPopped = true;

bool require(bool condition, const char* message)
{
    if (!condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

void reenterAlertAndTake()
{
    ++g_reentries;
    WebCorePort::enqueueAlert("callback-reentry");
    int kind = WebCorePort::UIRequestNone;
    uint64_t id = 0;
    std::string payload;
    if (!WebCorePort::takeNextUIRequest(kind, id, payload)
        || kind != WebCorePort::UIRequestAlert || payload != "callback-reentry")
        g_reentrySawAlert = false;
}

void reenterTakeOnly()
{
    ++g_reentries;
    int kind = WebCorePort::UIRequestNone;
    uint64_t id = 0;
    std::string payload;
    g_reentryPopped = WebCorePort::takeNextUIRequest(kind, id, payload);
}

class FakePopupClient final : public WebCore::PopupMenuClient {
public:
    int listSize() const final { return 2; }
    bool itemIsSelected(unsigned index) const final { return index == 0; }
    WebCore::String itemText(unsigned index) const final { return index == 0 ? "one" : "two"; }
    bool itemIsSeparator(unsigned) const final { return false; }
    bool itemIsLabel(unsigned) const final { return false; }
    bool itemIsEnabled(unsigned) const final { return true; }

    void popupDidHide() final
    {
        ++hideCalls;
        if (onHide)
            onHide();
    }

    void valueChanged(unsigned index, bool fireEvents) final
    {
        ++valueCalls;
        lastIndex = index;
        lastFireEvents = fireEvents;
        if (onValue)
            onValue();
    }

    int hideCalls { 0 };
    int valueCalls { 0 };
    unsigned lastIndex { 0 };
    bool lastFireEvents { false };
    std::function<void()> onHide;
    std::function<void()> onValue;
};

struct ChooserState {
    explicit ChooserState(WebCore::FileChooser& chooser) : value(&chooser) { }

    WebCore::RefPtr<WebCore::FileChooser> value;
};

ChooserState makeChooser(std::function<void()> onCancel = {}, std::function<void()> onChoose = {})
{
    ChooserState state(*new WebCore::FileChooser);
    state.value->onCancel = std::move(onCancel);
    state.value->onChoose = [onChoose = std::move(onChoose)](const WebCore::Vector<WebCore::String>&) {
        if (onChoose)
            onChoose();
    };
    return state;
}

void drainRequests()
{
    for (;;) {
        int kind = WebCorePort::UIRequestNone;
        uint64_t id = 0;
        std::string payload;
        if (!WebCorePort::takeNextUIRequest(kind, id, payload))
            return;
        if (kind == WebCorePort::UIRequestFileChooser)
            WebCorePort::completeFileChooser(id, {});
        else if (kind == WebCorePort::UIRequestSelect)
            WebCorePort::completeSelectPopup(id, -1);
    }
}

void resetBridge()
{
    WebCorePort::clearPendingUIRequests();
    drainRequests();
    WebCorePort::bumpSessionGeneration();
    g_reentries = 0;
    g_reentrySawAlert = true;
    g_reentryPopped = true;
}

bool normalSelectCompletionReenters()
{
    resetBridge();
    auto client = WTF::adoptRef(*new FakePopupClient);
    client->onValue = reenterAlertAndTake;
    const uint64_t id = WebCorePort::enqueueSelectPopup(*client);
    int kind = WebCorePort::UIRequestNone;
    uint64_t popped = 0;
    std::string payload;
    bool ok = require(WebCorePort::takeNextUIRequest(kind, popped, payload), "select request must pop");
    ok &= require(kind == WebCorePort::UIRequestSelect && popped == id, "select identity must survive the queue");
    WebCorePort::completeSelectPopup(id, 1);
    ok &= require(client->valueCalls == 1 && client->lastIndex == 1, "select completion must call valueChanged once");
    ok &= require(client->hideCalls == 0, "successful select completion must not hide");
    ok &= require(g_reentries == 1 && g_reentrySawAlert, "select callback must re-enter alert/take without deadlock");
    return ok;
}

bool staleSelectCompletionReenters()
{
    resetBridge();
    auto client = WTF::adoptRef(*new FakePopupClient);
    client->onHide = reenterAlertAndTake;
    const uint64_t id = WebCorePort::enqueueSelectPopup(*client);
    int kind = WebCorePort::UIRequestNone;
    uint64_t popped = 0;
    std::string payload;
    WebCorePort::takeNextUIRequest(kind, popped, payload);
    WebCorePort::bumpSessionGeneration();
    WebCorePort::completeSelectPopup(id, 0);
    return require(client->hideCalls == 1 && client->valueCalls == 0, "stale select must only hide")
        && require(g_reentries == 1 && g_reentrySawAlert, "stale select hide must re-enter without deadlock");
}

bool cancelSelectPopupReenters()
{
    resetBridge();
    auto client = WTF::adoptRef(*new FakePopupClient);
    client->onHide = reenterAlertAndTake;
    const uint64_t id = WebCorePort::enqueueSelectPopup(*client);
    int kind = WebCorePort::UIRequestNone;
    uint64_t popped = 0;
    std::string payload;
    WebCorePort::takeNextUIRequest(kind, popped, payload);
    WebCorePort::cancelSelectPopup(id);
    return require(client->hideCalls == 1 && client->valueCalls == 0, "cancel must hide without selecting")
        && require(g_reentries == 1 && g_reentrySawAlert, "select cancel must re-enter without deadlock");
}

bool normalFileCompletionReenters()
{
    resetBridge();
    auto chooser = makeChooser({}, reenterAlertAndTake);
    const uint64_t id = WebCorePort::enqueueFileChooser(*chooser.value);
    int kind = WebCorePort::UIRequestNone;
    uint64_t popped = 0;
    std::string payload;
    bool ok = require(WebCorePort::takeNextUIRequest(kind, popped, payload), "file request must pop");
    WebCorePort::completeFileChooser(id, { "chosen.txt" });
    ok &= require(chooser.value->chooseCalls == 1 && chooser.value->chosenPaths == 1, "file completion must choose the supplied path");
    ok &= require(chooser.value->cancelCalls == 0, "successful file completion must not cancel");
    ok &= require(g_reentries == 1 && g_reentrySawAlert, "file callback must re-enter alert/take without deadlock");
    return ok;
}

bool staleFileCompletionReenters()
{
    resetBridge();
    auto chooser = makeChooser(reenterAlertAndTake);
    const uint64_t id = WebCorePort::enqueueFileChooser(*chooser.value);
    int kind = WebCorePort::UIRequestNone;
    uint64_t popped = 0;
    std::string payload;
    WebCorePort::takeNextUIRequest(kind, popped, payload);
    WebCorePort::bumpSessionGeneration();
    WebCorePort::completeFileChooser(id, { "late.txt" });
    return require(chooser.value->cancelCalls == 1 && chooser.value->chooseCalls == 0, "stale file completion must cancel")
        && require(g_reentries == 1 && g_reentrySawAlert, "stale file cancel must re-enter without deadlock");
}

bool staleTakeCancelsAfterUnlock()
{
    resetBridge();
    auto chooser = makeChooser(reenterAlertAndTake);
    WebCorePort::enqueueFileChooser(*chooser.value);
    WebCorePort::bumpSessionGeneration();
    int kind = WebCorePort::UIRequestNone;
    uint64_t id = 0;
    std::string payload;
    const bool popped = WebCorePort::takeNextUIRequestFromUIThread(kind, id, payload);
    return require(!popped, "stale-only queue must report no live request")
        && require(chooser.value->cancelCalls == 1, "stale take must cancel the chooser")
        && require(g_reentries == 1 && g_reentrySawAlert, "stale take cancel must re-enter without deadlock");
}

bool queuedOverflowCancelsAfterUnlock()
{
    resetBridge();
    std::vector<ChooserState> choosers;
    for (int i = 0; i < 8; ++i)
        choosers.push_back(makeChooser(i == 0 ? reenterTakeOnly : std::function<void()> {}));
    for (auto& chooser : choosers)
        WebCorePort::enqueueFileChooser(*chooser.value);
    auto overflow = makeChooser();
    WebCorePort::enqueueFileChooser(*overflow.value);
    bool ok = true;
    ok &= require(choosers[0].value->cancelCalls == 1, "queued overflow must cancel the oldest request");
    ok &= require(g_reentries == 1 && g_reentryPopped, "queued overflow callback must re-enter take without deadlock");
    drainRequests();
    return ok;
}

bool inFlightOverflowCancelsAfterUnlock()
{
    resetBridge();
    std::vector<ChooserState> choosers;
    for (int i = 0; i < 8; ++i)
        choosers.push_back(makeChooser(i == 0 ? reenterAlertAndTake : std::function<void()> {}));
    int kind = WebCorePort::UIRequestNone;
    uint64_t id = 0;
    std::string payload;
    for (auto& chooser : choosers) {
        WebCorePort::enqueueFileChooser(*chooser.value);
        WebCorePort::takeNextUIRequest(kind, id, payload);
    }
    auto ninth = makeChooser();
    const uint64_t ninthId = WebCorePort::enqueueFileChooser(*ninth.value);
    const bool popped = WebCorePort::takeNextUIRequest(kind, id, payload);
    bool ok = require(popped && id == ninthId, "ninth request must still pop");
    ok &= require(choosers[0].value->cancelCalls == 1, "in-flight overflow must cancel the oldest request");
    ok &= require(g_reentries == 1 && g_reentrySawAlert, "in-flight overflow cancel must re-enter without deadlock");
    drainRequests();
    return ok;
}

bool teardownCancelsAfterUnlockInOrder()
{
    resetBridge();
    std::vector<std::string> order;
    auto queuedFile = makeChooser([&order] { order.push_back("queued-file"); reenterAlertAndTake(); });
    auto queuedSelect = WTF::adoptRef(*new FakePopupClient);
    queuedSelect->onHide = [&order] { order.push_back("queued-select"); reenterAlertAndTake(); };
    auto inFlightFile = makeChooser([&order] { order.push_back("in-flight-file"); reenterAlertAndTake(); });
    auto inFlightSelect = WTF::adoptRef(*new FakePopupClient);
    inFlightSelect->onHide = [&order] { order.push_back("in-flight-select"); reenterAlertAndTake(); };

    WebCorePort::enqueueFileChooser(*queuedFile.value);
    WebCorePort::enqueueSelectPopup(*queuedSelect);
    WebCorePort::enqueueFileChooser(*inFlightFile.value);
    WebCorePort::enqueueSelectPopup(*inFlightSelect);
    int kind = WebCorePort::UIRequestNone;
    uint64_t id = 0;
    std::string payload;
    WebCorePort::takeNextUIRequest(kind, id, payload);
    WebCorePort::takeNextUIRequest(kind, id, payload);

    WebCorePort::clearPendingUIRequests();
    const std::vector<std::string> expected { "in-flight-file", "in-flight-select", "queued-file", "queued-select" };
    return require(order == expected, "teardown callbacks must preserve queued-then-in-flight order")
        && require(g_reentries == 4 && g_reentrySawAlert, "teardown callbacks must all re-enter without deadlock");
}

class Watchdog {
public:
    Watchdog()
    {
        m_thread = std::thread([this] {
            std::unique_lock<std::mutex> lock(m_mutex);
            if (m_cv.wait_for(lock, std::chrono::seconds(5), [this] { return m_done; }))
                return;
            std::cerr << "FAIL: UIBridge callback re-entry deadlocked (watchdog timeout)\n";
            std::_Exit(2);
        });
    }

    ~Watchdog()
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_done = true;
        }
        m_cv.notify_all();
        m_thread.join();
    }

private:
    std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_done { false };
    std::thread m_thread;
};

} // namespace

int main()
{
    Watchdog watchdog;
    bool ok = true;
    ok &= normalSelectCompletionReenters();
    ok &= staleSelectCompletionReenters();
    ok &= cancelSelectPopupReenters();
    ok &= normalFileCompletionReenters();
    ok &= staleFileCompletionReenters();
    ok &= staleTakeCancelsAfterUnlock();
    ok &= queuedOverflowCancelsAfterUnlock();
    ok &= inFlightOverflowCancelsAfterUnlock();
    ok &= teardownCancelsAfterUnlockInOrder();
    resetBridge();
    if (!ok)
        return 1;
    std::cout << "UIBridge callback re-entry tests passed\n";
    return 0;
}
