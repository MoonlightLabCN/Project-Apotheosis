// PortUIBridge.cpp — see PortUIBridge.h for the design and the threading rules.

#include "config.h"

#include "PortUIBridge.h"

#include <WebCore/ColorChooser.h>
#include <WebCore/ColorChooserClient.h>
#include <WebCore/ColorSerialization.h>
#include <WebCore/DateTimeChooser.h>
#include <WebCore/DateTimeChooserClient.h>
#include <WebCore/DateTimeChooserParameters.h>
#include <WebCore/FileChooser.h>
#include <WebCore/PopupMenu.h>
#include <WebCore/PopupMenuClient.h>
#include <WebCore/LocalFrameView.h>
#include <wtf/MainThread.h>
#include <wtf/RefPtr.h>
#include <wtf/text/WTFString.h>
#include <atomic>
#include <cstring>
#include <wtf/Ref.h>
#include <wtf/RefPtr.h>
#include <wtf/Vector.h>
#include <wtf/text/WTFString.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <functional>
#include <mutex>

namespace WebCorePort {

using namespace WebCore;

namespace {

struct PendingRequest {
    uint64_t id { 0 };
    int kind { UIRequestNone };
    uint64_t generation { 0 };
    std::string payload;
    RefPtr<FileChooser> chooser;   // FileChooser only
    // Apotheosis (0.2.5.15): the <select> counterpart. WeakPtr-capable by the
    // interface itself (AbstractRefCountedAndCanMakeWeakPtr), so this stays valid
    // to test: RefPtr keeps the object alive, and the element dying does not
    // dangle - it just means a later valueChanged() is a no-op.
    RefPtr<PopupMenuClient> client;
    // Apotheosis (0.2.5.16): the colour / date chooser clients. Each request kind
    // owns exactly one of these, so they are separate fields rather than a variant
    // or a void* - three unrelated refcounted interfaces sharing one slot would
    // need a cast at every use, and a cast on the wrong request kind is exactly
    // the kind of bug this file's staleness machinery exists to prevent.
    RefPtr<ColorChooserClient> colorClient;
    // CheckedPtr, not RefPtr: DateTimeChooserClient is CanMakeCheckedPtr but NOT
    // refcounted. It stays valid for as long as WebCore keeps the <input> alive,
    // and a dead client shows up as null instead of a dangling reference.
    CheckedPtr<DateTimeChooserClient> dateClient;
};

// The one parked dialog. Only one can exist at a time: the engine thread is
// inside enqueueConfirm/enqueuePrompt for as long as it lives, and nothing else
// on that thread can enqueue a second one. Guarded by queueMutex; the answer
// side sets the fields under the same mutex and notifies the CV.
struct DialogWaiter {
    uint64_t id { 0 };
    bool active { false };
    bool answered { false };
    bool ok { false };
    std::string text;
};

uint64_t g_nextRequestId = 1;
uint64_t g_sessionGeneration = 1;

// Every queue operation and the waiter live under this one mutex. The engine
// drain path used to be lock-free (single consumer); the confirm/prompt answer
// path added a second, UI-thread consumer, and a std::deque is not safe for
// concurrent pop/push.
std::mutex g_queueMutex;

// Requests waiting to be handed to the shell.
std::deque<PendingRequest>& queued()
{
    static std::deque<PendingRequest> q;
    return q;
}

// Requests the shell has taken and still owes an answer for. Bounded: a page that
// spams file inputs must not be able to grow this without limit on a phone.
std::deque<PendingRequest>& inFlight()
{
    static std::deque<PendingRequest> q;
    return q;
}

constexpr size_t maxQueued = 8;
constexpr size_t maxInFlight = 8;

// WebCore callbacks can synchronously dispatch DOM events, and page JavaScript
// may re-enter this bridge (for example onchange="alert(1)"). Never invoke them
// while g_queueMutex is held: it is deliberately non-recursive. A callback is
// detached under the lock together with the Ref/CheckedPtr that keeps its client
// alive, then run after the lock in the same order as the old synchronous path.
using DeferredCallback = std::function<void()>;
using DeferredCallbacks = std::vector<DeferredCallback>;

static void deferChooserCancel(DeferredCallbacks& callbacks, RefPtr<FileChooser> chooser)
{
    if (chooser)
        callbacks.emplace_back([chooser = WTF::move(chooser)] { chooser->cancelFileChoosing(); });
}

static void deferPopupHide(DeferredCallbacks& callbacks, RefPtr<PopupMenuClient> client)
{
    if (client)
        callbacks.emplace_back([client = WTF::move(client)] { client->popupDidHide(); });
}

static void runDeferredCallbacks(DeferredCallbacks& callbacks)
{
    for (auto& callback : callbacks)
        callback();
    callbacks.clear();
}

// A dialog the shell never answers would park the engine thread (and with it
// every navigation and every frame) for as long as the process lives. Suspend,
// a torn-down window, a dialog the shell fails to show - all end with Cancel,
// which is what every site expects from a dialog the user walked away from.
constexpr int kDialogTimeoutMs = 60 * 1000;

DialogWaiter g_dialog;
std::condition_variable g_dialogCV;

UIRequestWakeCallback g_wakeCallback = nullptr;
void* g_wakeContext = nullptr;

void appendTabSeparated(std::string& out, const String& value)
{
    out += '\t';
    auto utf8 = value.utf8();
    if (utf8.data())
        out.append(utf8.data(), utf8.length());
}

// Pop the oldest live request under the lock. Shared by the engine drain and the
// UI-thread wake path. Cancellation callbacks caused by stale/overflow requests
// are detached for the caller to run after unlocking.
bool popRequestLocked(int& outKind, uint64_t& outId, std::string& outPayload, bool& outTracked,
    DeferredCallbacks& deferred)
{
    while (!queued().empty()) {
        PendingRequest request = WTF::move(queued().front());
        queued().pop_front();

        // Queued before a navigation that has since happened: nobody is waiting
        // for this any more.
        if (request.generation != g_sessionGeneration) {
            deferChooserCancel(deferred, request.chooser);
            continue;
        }

        outKind = request.kind;
        outId = request.id;
        outPayload = request.payload;

        // One-way requests never enter the in-flight set.
        if (request.kind != UIRequestAlert && request.kind != UIRequestNewWindow
            && request.kind != UIRequestDownload && request.kind != UIRequestPdf) {
            while (inFlight().size() >= maxInFlight) {
                deferChooserCancel(deferred, inFlight().front().chooser);
                inFlight().pop_front();
            }
            inFlight().push_back(WTF::move(request));
            outTracked = true;
        } else
            outTracked = false;
        return true;
    }
    return false;
}

} // namespace

uint64_t currentSessionGeneration()
{
    return g_sessionGeneration;
}

void bumpSessionGeneration()
{
    std::lock_guard<std::mutex> lock(g_queueMutex);
    ++g_sessionGeneration;
}

uint64_t enqueueFileChooser(FileChooser& chooser)
{
    ASSERT(isMainThread());

    // A page can call click() on a file input in a loop. Drop the oldest rather
    // than grow: the user can only answer one picker at a time anyway. Detach
    // the oldest request first; its cancel event runs before the new request is
    // published, preserving the old observable order without holding the mutex
    // across page JavaScript.
    for (;;) {
        DeferredCallbacks deferred;
        {
            std::lock_guard<std::mutex> lock(g_queueMutex);
            if (queued().size() < maxQueued) {
                PendingRequest request;
                request.id = g_nextRequestId++;
                request.kind = UIRequestFileChooser;
                request.generation = g_sessionGeneration;
                request.chooser = &chooser;

                const auto& settings = chooser.settings();
                request.payload = settings.allowsMultipleFiles ? "1" : "0";
                for (const auto& mimeType : settings.acceptMIMETypes)
                    appendTabSeparated(request.payload, mimeType);
                for (const auto& extension : settings.acceptFileExtensions)
                    appendTabSeparated(request.payload, extension);

                uint64_t id = request.id;
                queued().push_back(WTF::move(request));
                return id;
            }
            while (queued().size() >= maxQueued) {
                deferChooserCancel(deferred, queued().front().chooser);
                queued().pop_front();
            }
        }
        runDeferredCallbacks(deferred);
    }
}

uint64_t enqueueAlert(const std::string& utf8Message)
{
    ASSERT(isMainThread());
    std::lock_guard<std::mutex> lock(g_queueMutex);
    while (queued().size() >= maxQueued)
        queued().pop_front();

    PendingRequest request;
    request.id = g_nextRequestId++;
    request.kind = UIRequestAlert;
    request.generation = g_sessionGeneration;
    request.payload = utf8Message;

    uint64_t id = request.id;
    queued().push_back(WTF::move(request));
    return id;
}

// Apotheosis (0.2.5.15): <select> popup. The shell shows a native list and answers
// with an index, which comes back through completeSelectPopup() ->
// PopupMenuClient::valueChanged(). Every rule the file chooser already follows
// applies: bounded queue, generation check, and the client is a weak pointer
// (AbstractRefCountedAndCanMakeWeakPtr), so a dead <select> cannot be touched.
//
// Payload: "<selectedIndex>\t<text>\t<text>\t..." (UTF-8, NUL-free). A phone
// dropdown is tens of entries at most; the cap is a layout guard on the shell
// card, not a semantic limit, and it is applied here so a pathological
// <select> with ten thousand options cannot blow up the payload buffer.
uint64_t enqueueSelectPopup(PopupMenuClient& client)
{
    ASSERT(isMainThread());

    std::lock_guard<std::mutex> lock(g_queueMutex);

    while (queued().size() >= maxQueued) {
        queued().pop_front();   // no chooser-style cancel: the shell never saw it
    }

    PendingRequest request;
    request.id = g_nextRequestId++;
    request.kind = UIRequestSelect;
    request.generation = g_sessionGeneration;
    request.client = &client;

    const int count = client.listSize();
    int selected = -1;
    // The shell needs to know which row starts highlighted. listSize() is the
    // number of ROWS (options + optgroup labels + separators), not options.
    for (int i = 0; i < count; ++i) {
        if (client.itemIsSelected(i)) { selected = i; break; }
    }

    constexpr int kMaxRows = 200;   // enough for any real dropdown on a phone
    request.payload = std::to_string(selected < 0 ? -1 : selected);
    for (int i = 0; i < count && i < kMaxRows; ++i) {
        // appendTabSeparated takes a WTF String; the row tags are ASCII literals and
        // the text arrives as one already, so this is the only conversion point.
        const String text = client.itemText(i);
        if (client.itemIsSeparator(i))
            appendTabSeparated(request.payload, String::fromUTF8("\x01separator"));
        else if (client.itemIsLabel(i))
            appendTabSeparated(request.payload, makeString("\x01label\t"_s, text));
        else if (client.itemIsEnabled(i))
            appendTabSeparated(request.payload, text);
        else
            appendTabSeparated(request.payload, makeString("\x01disabled\t"_s, text));
    }

    uint64_t id = request.id;
    queued().push_back(WTF::move(request));
    return id;
}

// -1 = the user cancelled; >= 0 = the row they picked.
void completeSelectPopup(uint64_t id, int listIndex)
{
    ASSERT(isMainThread());

    RefPtr<PopupMenuClient> client;
    bool stale = false;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto it = inFlight().begin(); it != inFlight().end(); ++it) {
            if (it->id != id)
                continue;
            client = it->client;
            stale = it->generation != g_sessionGeneration;
            inFlight().erase(it);
            break;
        }
    }
    if (!client)
        return;
    // The user answered, but for a page that is no longer here.
    if (stale || listIndex < 0) {
        client->popupDidHide();
        return;
    }
    client->valueChanged(static_cast<unsigned>(listIndex));
    // Unknown id: a reply for a request already dropped as stale. Not an error.
}

// Apotheosis (0.2.5.15): the PopupMenu WebCore gets back from createPopupMenu().
// It exists because HTMLSelectElement::showPopup() calls show() on whatever the
// ChromeClient returned, so the old "return nullptr" meant a tap on a dropdown
// could do nothing at all. The real request is enqueued by queueSelectPopup()
// below (called from createPopupMenu) and the shell shows the card; the user's
// answer arrives later via completeSelectPopup().
//
// m_client is a WeakPtr on purpose: queueSelectPopup also parks a Ref in the
// pending request, so the client is alive for as long as the request is queued.
class PortSelectPopupMenu final : public PopupMenu {
public:
    explicit PortSelectPopupMenu(uint64_t requestId)
        : m_requestId(requestId)
    {
    }

private:
    void show(const IntRect&, LocalFrameView&, int) final
    {
        // Deliberately empty: the request was already queued by queueSelectPopup()
        // and the shell is showing the card. Enqueueing here instead would
        // double-queue every popup.
    }

    void hide() final
    {
        // The page closed its own popup. Ask the bridge to cancel it so the card
        // does not outlive the element that opened it.
        cancelSelectPopup(m_requestId);
    }

    void updateFromElement() final
    {
    }

    void disconnectClient() final
    {
        m_requestId = 0;
    }

    uint64_t m_requestId;
};

// ============================================================================
// Apotheosis (0.2.5.16): <input type=color> and <input type=date/time> choosers.
//
// Same reasoning as PortSelectPopupMenu above: the ChromeClient factories are
// declared to return an object WebCore then calls methods on, so "return nullptr"
// cannot carry a feature to a phone (EmptyChromeClient's nullptr/no-op objects are
// correct for a headless port and useless here). Both are one-shot: the shell
// shows a control, the user picks, the answer comes back.
//
// - Colour: the answer is a CSS colour string, parsed by Color() and handed to
//   ColorChooserClient::didChooseColor. The factory's `const Color&` argument is
//   the current value; suggestedColors() adds swatches.
// - Date/time: the answer is the HTML value string, handed verbatim to
//   DateTimeChooserClient::didChooseValue (WebCore validates it, so the shell
//   must not reformat). The parameters (type, current value, range) arrive with
//   showChooser(params), which is where this one actually queues - see
//   PortDateTimeChooser below.
// ============================================================================

static String colorToHex(const Color& color)
{
    // serializationForHTML() is the HTML-spec form ("#rrggbb"/"#rrggbbaa"), which
    // is also what an <input type=color> produces. Using WebCore's own serializer
    // keeps us from drifting from what the page can parse.
    return serializationForHTML(color);
}

// Parse the "#rgb"/"#rrggbb"/"#rrggbbaa" forms this bridge itself produces, so the
// round trip is exact and does not drag the whole CSS colour parser (or a
// ScriptExecutionContext) into the driver. Anything else is invalid, which is what
// "the user picked nothing usable" looks like to the caller - didChooseColor()
// with an invalid colour is how WebCore models a dismiss.
static Color parseHexColor(const String& css)
{
    const auto utf8 = css.utf8();
    const char* p = utf8.data();
    const size_t n = std::strlen(p);
    const size_t digits = (n >= 1 && p[0] == '#') ? n - 1 : 0;
    if (digits != 3 && digits != 6 && digits != 8)
        return Color();

    auto hexValue = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    uint8_t rgba[4] = { 0, 0, 0, 255 };
    for (size_t i = 0; i < digits; ++i) {
        const int v = hexValue(p[1 + i]);
        if (v < 0)
            return Color();
        const size_t channel = (digits == 3) ? i : i / 2;
        rgba[channel] = (digits == 3) ? static_cast<uint8_t>(v * 17) : static_cast<uint8_t>(rgba[channel] * 16 + v);
    }
    return Color(SRGBA<uint8_t> { rgba[0], rgba[1], rgba[2], rgba[3] });
}

// The ColorChooser WebCore holds. setSelectedColor/reattachColorChooser both mean
// "the value changed" - the latter when the element's value changed underneath an
// open chooser, the former when it changed while the chooser was ours to update -
// and both refresh the shell's current swatch. endChooser() is teardown.
//
//
// ColorChooser is AbstractRefCounted (pure virtual ref()/deref()), and its parent
// brings a TZoneMalloc operator new that a second RefCounted<> mixin collides with
// ("member 'operator new' found in multiple base classes"), so the count lives
// here. One pointer per chooser object, on one thread: the engine creates it,
// holds it, and destroys it - the atomic is belt-and-braces, not a requirement.
class PortColorChooser final : public ColorChooser {
public:
    explicit PortColorChooser(uint64_t requestId)
        : m_requestId(requestId)
    {
    }

    void ref() const final { ++m_refCount; }
    void deref() const final { if (--m_refCount <= 0) delete this; }

    void reattachColorChooser(const Color& color) final
    {
        updateColor(color);
    }

    void setSelectedColor(const Color& color) final
    {
        updateColor(color);
    }

    void endChooser() final
    {
        cancelColorChooser(m_requestId);
        m_requestId = 0;
    }

    void updateColor(const Color& color)
    {
        if (!m_requestId)
            return;
        // The request keeps the SAME id; only its payload changes, so the shell
        // updates the card it already shows rather than opening a second one. The
        // "\x02current" prefix marks the payload as a refresh rather than the
        // original "<current>\t<suggested>..." form (see PortUIBridge.h).
        const std::string payload = std::string("\x02current\t") + serializationForHTML(color).utf8().data();
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto& request : queued())
            if (request.id == m_requestId) { request.payload = payload; return; }
        for (auto& request : inFlight())
            if (request.id == m_requestId) { request.payload = payload; return; }
    }

    uint64_t m_requestId;
    mutable std::atomic<int> m_refCount { 1 };
};

// The DateTimeChooser WebCore holds. Unlike the colour picker the parameters only
// arrive with showChooser(), so THIS is where the request is actually raised: the
// object returned by createDateTimeChooser cannot know them yet, and queueing at
// factory time would send the shell an empty, useless request.
//
// DateTimeChooserClient is CanMakeCheckedPtr but NOT refcounted, so the client is
// held as a CheckedPtr - the same warning pattern the ScheduledTask crash taught
// us: a RefPtr there does not compile, and a raw pointer would be a dangling one
// the moment the <input> goes away. A checked pointer goes null instead.
class PortDateTimeChooser final : public DateTimeChooser {
public:
    explicit PortDateTimeChooser(DateTimeChooserClient& client)
        : m_client(&client)
    {
    }

    void ref() const final { ++m_refCount; }
    void deref() const final { if (--m_refCount <= 0) delete this; }

    void showChooser(const DateTimeChooserParameters& parameters) final
    {
        if (m_requestId)
            return;   // already open: what changed are the parameters, not the chooser

        std::lock_guard<std::mutex> lock(g_queueMutex);
        while (queued().size() >= maxQueued)
            queued().pop_front();

        PendingRequest request;
        request.id = g_nextRequestId++;
        request.kind = UIRequestDateTime;
        request.generation = g_sessionGeneration;
        // Payload: "<type>\t<current>\t<min>\t<max>". min/max are the epoch
        // milliseconds WebCore reports (0 = unset) - the shell needs them to bound
        // its own control, so a value it produces is not rejected on the way back.
        request.payload = parameters.type.string().utf8().data();
        appendTabSeparated(request.payload, parameters.currentValue);
        // minimum()/maximum() are doubles (DateTimeChooserParameters.h); they are
        // integral in practice, so they are sent as integers to keep the shell's
        // parsing trivial.
        appendTabSeparated(request.payload, String::fromUTF8(std::to_string(static_cast<long long>(parameters.minimum)).c_str()));
        appendTabSeparated(request.payload, String::fromUTF8(std::to_string(static_cast<long long>(parameters.maximum)).c_str()));

        m_requestId = request.id;
        queued().push_back(WTF::move(request));
    }

    void endChooser() final
    {
        cancelDateTimeChooser(m_requestId);
        m_requestId = 0;
    }

    uint64_t m_requestId { 0 };
    CheckedPtr<DateTimeChooserClient> m_client;
    mutable std::atomic<int> m_refCount { 1 };
};

RefPtr<ColorChooser> queueColorChooser(ColorChooserClient& client, const Color& current)
{
    ASSERT(isMainThread());

    uint64_t id = 0;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        while (queued().size() >= maxQueued)
            queued().pop_front();

        PendingRequest request;
        request.id = g_nextRequestId++;
        request.kind = UIRequestColor;
        request.generation = g_sessionGeneration;
        request.colorClient = &client;
        request.payload = colorToHex(current).utf8().data();
        for (const auto& suggested : client.suggestedColors())
            appendTabSeparated(request.payload, colorToHex(suggested));

        id = request.id;
        queued().push_back(WTF::move(request));
    }
    return adoptRef(*new PortColorChooser(id));
}

RefPtr<DateTimeChooser> queueDateTimeChooser(DateTimeChooserClient& client)
{
    return adoptRef(*new PortDateTimeChooser(client));
}

// Drop a colour request the page closed on its own, telling the client it is over.
void cancelColorChooser(uint64_t id)
{
    if (!id)
        return;
    RefPtr<ColorChooserClient> client;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto it = queued().begin(); it != queued().end(); ++it) {
            if (it->id != id)
                continue;
            client = it->colorClient;
            queued().erase(it);
            break;
        }
        if (!client) {
            for (auto it = inFlight().begin(); it != inFlight().end(); ++it) {
                if (it->id != id)
                    continue;
                client = it->colorClient;
                inFlight().erase(it);
                break;
            }
        }
    }
    if (client)
        client->didEndChooser();
}

// Same for the date/time chooser (cancel = "no value", which is didEndChooser).
// CheckedPtr, not RefPtr: DateTimeChooserClient is CanMakeCheckedPtr, not
// refcounted, so a null client means "already gone" and is simply dropped.
void cancelDateTimeChooser(uint64_t id)
{
    if (!id)
        return;
    CheckedPtr<DateTimeChooserClient> client;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto it = queued().begin(); it != queued().end(); ++it) {
            if (it->id != id)
                continue;
            client = it->dateClient.get();
            queued().erase(it);
            break;
        }
        if (!client) {
            for (auto it = inFlight().begin(); it != inFlight().end(); ++it) {
                if (it->id != id)
                    continue;
                client = it->dateClient.get();
                inFlight().erase(it);
                break;
            }
        }
    }
    if (client)
        client->didEndChooser();
}

// The answer is a CSS colour string the shell produced. A null pointer means the
// user cancelled, which is didEndChooser() - the chooser is over, the page keeps
// its old value.
void completeColorChooser(uint64_t id, const char* cssUtf8)
{
    ASSERT(isMainThread());

    RefPtr<ColorChooserClient> client;
    bool stale = true;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto it = inFlight().begin(); it != inFlight().end(); ++it) {
            if (it->id != id)
                continue;
            PendingRequest request = WTF::move(*it);
            inFlight().erase(it);
            client = request.colorClient;
            stale = request.generation != g_sessionGeneration;
            break;
        }
    }
    if (!client)
        return;
    if (stale || !cssUtf8) {
        client->didEndChooser();
        return;
    }
    // An unparsable string yields an invalid Color, and didChooseColor() with an
    // invalid colour is WebCore's model of "the user picked nothing usable" - the
    // page keeps its old value rather than being set to black.
    client->didChooseColor(parseHexColor(String::fromUTF8(cssUtf8)));
}

// Same for the date/time choosers: a null pointer means cancelled.
void completeDateTimeChooser(uint64_t id, const char* valueUtf8)
{
    ASSERT(isMainThread());

    CheckedPtr<DateTimeChooserClient> client;
    bool stale = true;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto it = inFlight().begin(); it != inFlight().end(); ++it) {
            if (it->id != id)
                continue;
            PendingRequest request = WTF::move(*it);
            inFlight().erase(it);
            client = request.dateClient.get();
            stale = request.generation != g_sessionGeneration;
            break;
        }
    }
    if (!client)
        return;
    if (stale || !valueUtf8) {
        client->didEndChooser();
        return;
    }
    client->didChooseValue(String::fromUTF8(valueUtf8));
}

// The single entry PortChromeClient::createPopupMenu calls: queue the request and
// hand WebCore the object it will call show() on. Returns nullptr only if the
// queue is closed.
RefPtr<PopupMenu> queueSelectPopup(PopupMenuClient& client, uint64_t& outId)
{
    outId = enqueueSelectPopup(client);
    return adoptRef(*new PortSelectPopupMenu(outId));
}
// The page closed its own popup (or the element went away). Drop the request so
// the shell's card does not outlive it, and tell the client it is hidden.
void cancelSelectPopup(uint64_t id)
{
    if (!id)
        return;
    ASSERT(isMainThread());

    RefPtr<PopupMenuClient> client;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto it = queued().begin(); it != queued().end(); ++it) {
            if (it->id != id)
                continue;
            client = it->client;
            queued().erase(it);
            break;
        }
        if (!client) {
            for (auto it = inFlight().begin(); it != inFlight().end(); ++it) {
                if (it->id != id)
                    continue;
                client = it->client;
                inFlight().erase(it);
                break;
            }
        }
    }
    if (client)
        client->popupDidHide();
    // Unknown id: already answered. Not an error.
}


static uint64_t enqueueOneWayRequest(UIRequestKind kind, const std::string& message)
{
    ASSERT(isMainThread());
    std::lock_guard<std::mutex> lock(g_queueMutex);
    // 一个页面可以在循环里 window.open()。和 alert 一样丢最旧的:壳一次也只能切到一个标签。
    while (queued().size() >= maxQueued)
        queued().pop_front();

    PendingRequest request;
    request.id = g_nextRequestId++;
    request.kind = kind;
    request.generation = g_sessionGeneration;
    request.payload = message;

    uint64_t id = request.id;
    queued().push_back(WTF::move(request));
    return id;
}

uint64_t enqueueNewWindow(const std::string& utf8Url)
{
    return enqueueOneWayRequest(UIRequestNewWindow, utf8Url);
}

void enqueueResourceTransfer(const std::string& utf8Url, const std::string& utf8Name, bool previewPdf)
{
    enqueueOneWayRequest(previewPdf ? UIRequestPdf : UIRequestDownload, utf8Url + '\n' + utf8Name);
}

bool takeNextUIRequest(int& outKind, uint64_t& outId, std::string& outPayload)
{
    ASSERT(isMainThread());
    outKind = UIRequestNone;
    outId = 0;
    outPayload.clear();

    DeferredCallbacks deferred;
    bool tracked = false;
    bool popped = false;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        popped = popRequestLocked(outKind, outId, outPayload, tracked, deferred);
    }
    runDeferredCallbacks(deferred);
    return popped;
}

bool takeNextUIRequestFromUIThread(int& outKind, uint64_t& outId, std::string& outPayload)
{
    outKind = UIRequestNone;
    outId = 0;
    outPayload.clear();

    DeferredCallbacks deferred;
    bool tracked = false;
    bool popped = false;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        popped = popRequestLocked(outKind, outId, outPayload, tracked, deferred);
    }
    runDeferredCallbacks(deferred);
    return popped;
}

int enqueueConfirm(const std::string& utf8Message)
{
    ASSERT(isMainThread());
    std::unique_lock<std::mutex> lock(g_queueMutex);

    while (queued().size() >= maxQueued)
        queued().pop_front();

    PendingRequest request;
    request.id = g_nextRequestId++;
    request.kind = UIRequestConfirm;
    request.generation = g_sessionGeneration;
    request.payload = utf8Message;
    const uint64_t id = request.id;
    queued().push_back(WTF::move(request));

    g_dialog = DialogWaiter();
    g_dialog.id = id;
    g_dialog.active = true;

    auto wake = g_wakeCallback;
    auto context = g_wakeContext;
    lock.unlock();
    // Wake the shell from here rather than making it poll: the engine thread is
    // about to park, so nothing on this side will run the queue's drain.
    if (wake)
        wake(context);

    lock.lock();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kDialogTimeoutMs);
    while (!g_dialog.answered && g_dialog.active) {
        if (g_dialogCV.wait_until(lock, deadline) == std::cv_status::timeout)
            break;
    }
    const bool answered = g_dialog.answered;
    const bool ok = g_dialog.ok;
    g_dialog.active = false;
    return (answered && ok) ? 1 : 0;
}

int enqueuePrompt(const std::string& utf8Message, const std::string& utf8Default, std::string& outText)
{
    ASSERT(isMainThread());
    outText.clear();
    std::unique_lock<std::mutex> lock(g_queueMutex);

    while (queued().size() >= maxQueued)
        queued().pop_front();

    PendingRequest request;
    request.id = g_nextRequestId++;
    request.kind = UIRequestPrompt;
    request.generation = g_sessionGeneration;
    request.payload = utf8Message;
    if (!utf8Default.empty())
        appendTabSeparated(request.payload, String::fromUTF8(utf8Default.c_str()));
    const uint64_t id = request.id;
    queued().push_back(WTF::move(request));

    g_dialog = DialogWaiter();
    g_dialog.id = id;
    g_dialog.active = true;

    auto wake = g_wakeCallback;
    auto context = g_wakeContext;
    lock.unlock();
    if (wake)
        wake(context);

    lock.lock();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kDialogTimeoutMs);
    while (!g_dialog.answered && g_dialog.active) {
        if (g_dialogCV.wait_until(lock, deadline) == std::cv_status::timeout)
            break;
    }
    const bool answered = g_dialog.answered;
    const bool ok = g_dialog.ok;
    const std::string text = g_dialog.text;
    g_dialog.active = false;
    if (answered && ok)
        outText = text;
    return (answered && ok) ? 1 : 0;
}

int answerConfirm(uint64_t id, bool ok)
{
    std::lock_guard<std::mutex> lock(g_queueMutex);
    if (!g_dialog.active || g_dialog.id != id || g_dialog.answered)
        return 0;
    g_dialog.answered = true;
    g_dialog.ok = ok;
    g_dialogCV.notify_all();
    return 1;
}

int answerPrompt(uint64_t id, const char* utf8Text)
{
    std::lock_guard<std::mutex> lock(g_queueMutex);
    if (!g_dialog.active || g_dialog.id != id || g_dialog.answered)
        return 0;
    g_dialog.answered = true;
    g_dialog.ok = utf8Text != nullptr;
    g_dialog.text = utf8Text ? utf8Text : "";
    g_dialogCV.notify_all();
    return 1;
}

void setUIRequestWakeCallback(UIRequestWakeCallback callback, void* context)
{
    std::lock_guard<std::mutex> lock(g_queueMutex);
    g_wakeCallback = callback;
    g_wakeContext = context;
}

void completeFileChooser(uint64_t id, const std::vector<std::string>& utf8Paths)
{
    ASSERT(isMainThread());

    RefPtr<FileChooser> chooser;
    bool stale = false;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto it = inFlight().begin(); it != inFlight().end(); ++it) {
            if (it->id != id)
                continue;
            chooser = it->chooser;
            stale = it->generation != g_sessionGeneration;
            inFlight().erase(it);
            break;
        }
    }
    if (!chooser)
        return;
    // The user answered, but for a page that is no longer here.
    if (stale || utf8Paths.empty()) {
        chooser->cancelFileChoosing();
        return;
    }

    Vector<String> paths;
    paths.reserveInitialCapacity(utf8Paths.size());
    for (const auto& path : utf8Paths)
        paths.append(String::fromUTF8(path.c_str()));

    // Safe even if the <input> died while the picker was up: ~FileInputType
    // calls FileChooser::invalidate(), and chooseFiles() null-checks.
    chooser->chooseFiles(paths);
    // Unknown id: a reply for a request already dropped as stale. Not an error.
}

void clearPendingUIRequests()
{
    ASSERT(isMainThread());
    DeferredCallbacks deferred;
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        for (auto& request : queued()) {
            deferChooserCancel(deferred, request.chooser);
            // Apotheosis (0.2.5.15): a <select> whose popup the shell never showed
            // must be told it is over, or the element stays in its open state.
            deferPopupHide(deferred, request.client);
        }
        queued().clear();
        for (auto& request : inFlight()) {
            deferChooserCancel(deferred, request.chooser);
            deferPopupHide(deferred, request.client);
        }
        inFlight().clear();
        // A dialog that timed out while the page went away: nobody is coming to
        // answer it, and the parked engine (if the timeout has not fired yet) must
        // be released rather than left waiting on a request nobody will serve.
        if (g_dialog.active) {
            g_dialog.answered = true;
            g_dialog.ok = false;
            g_dialog.text.clear();
            g_dialogCV.notify_all();
        }
    }
    runDeferredCallbacks(deferred);
}

} // namespace WebCorePort
