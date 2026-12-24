#pragma once

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace WTF {

template<typename T>
T&& move(T&& value) noexcept
{
    return std::forward<T>(value);
}

class String {
public:
    String() = default;
    String(const char* value) : m_value(value ? value : "") { }
    String(std::string value) : m_value(std::move(value)) { }

    static String fromUTF8(const char* value) { return String(value); }

    struct CString {
        std::string value;
        const char* data() const { return value.c_str(); }
        size_t length() const { return value.size(); }
    };

    CString utf8() const { return CString { m_value }; }
    const std::string& string() const { return m_value; }
    bool isEmpty() const { return m_value.empty(); }

private:
    std::string m_value;
};

inline String operator""_s(const char* value, size_t length)
{
    return String(std::string(value, length));
}

inline void appendToString(std::string& out, const String& value)
{
    out += value.string();
}

inline void appendToString(std::string& out, const char* value)
{
    if (value)
        out += value;
}

template<typename... Args>
String makeString(const Args&... args)
{
    std::string out;
    (appendToString(out, args), ...);
    return String(std::move(out));
}

template<typename T>
class Vector {
public:
    void reserveInitialCapacity(size_t capacity) { m_values.reserve(capacity); }
    void append(const T& value) { m_values.push_back(value); }
    void append(T&& value) { m_values.push_back(std::move(value)); }
    size_t size() const { return m_values.size(); }
    bool isEmpty() const { return m_values.empty(); }
    auto begin() { return m_values.begin(); }
    auto end() { return m_values.end(); }
    auto begin() const { return m_values.begin(); }
    auto end() const { return m_values.end(); }
    const T& operator[](size_t index) const { return m_values[index]; }

private:
    std::vector<T> m_values;
};

class RefCounted {
public:
    RefCounted() = default;
    RefCounted(const RefCounted&) = delete;
    RefCounted& operator=(const RefCounted&) = delete;
    virtual ~RefCounted() = default;

    void ref() const { ++m_refCount; }
    void deref() const
    {
        if (--m_refCount == 0)
            delete this;
    }

private:
    mutable std::atomic<unsigned> m_refCount { 0 };
};

template<typename T>
class RefPtr {
public:
    RefPtr() = default;
    RefPtr(std::nullptr_t) { }
    RefPtr(T* value) : m_value(value) { if (m_value) m_value->ref(); }
    template<typename U, typename = std::enable_if_t<std::is_convertible_v<U*, T*>>>
    RefPtr(const RefPtr<U>& other) : RefPtr(other.get()) { }
    RefPtr(const RefPtr& other) : RefPtr(other.m_value) { }
    RefPtr(RefPtr&& other) noexcept : m_value(other.m_value ? other.detach() : nullptr) { }
    ~RefPtr() { if (m_value) m_value->deref(); }

    RefPtr& operator=(T* value)
    {
        if (value)
            value->ref();
        if (m_value)
            m_value->deref();
        m_value = value;
        return *this;
    }

    RefPtr& operator=(const RefPtr& other)
    {
        if (this != &other)
            *this = other.m_value;
        return *this;
    }

    RefPtr& operator=(RefPtr&& other) noexcept
    {
        if (this != &other) {
            if (m_value)
                m_value->deref();
            m_value = other.m_value ? other.detach() : nullptr;
        }
        return *this;
    }

    T* operator->() const { return m_value; }
    T& operator*() const { return *m_value; }
    explicit operator bool() const { return m_value != nullptr; }
    T* get() const { return m_value; }

private:
    T* detach()
    {
        T* value = m_value;
        m_value = nullptr;
        return value;
    }

    T* m_value { nullptr };
};

template<typename T>
RefPtr<T> adoptRef(T& value)
{
    return RefPtr<T>(&value);
}

template<typename T>
class CheckedPtr {
public:
    CheckedPtr() = default;
    CheckedPtr(std::nullptr_t) { }
    CheckedPtr(T* value) : m_value(value) { }

    CheckedPtr& operator=(T* value)
    {
        m_value = value;
        return *this;
    }

    T* operator->() const { return m_value; }
    T* get() const { return m_value; }
    explicit operator bool() const { return m_value != nullptr; }

private:
    T* m_value { nullptr };
};

inline bool isMainThread()
{
    return true;
}

} // namespace WTF

#define ASSERT(expression) do { if (!(expression)) std::abort(); } while (false)

namespace WebCore {

using WTF::CheckedPtr;
using WTF::RefPtr;
using WTF::String;
using WTF::Vector;

struct IntRect { };
class LocalFrameView { };

template<typename T>
struct SRGBA {
    using ValueType = T;
    T red;
    T green;
    T blue;
    T alpha;
};

class Color {
public:
    Color() = default;
    Color(SRGBA<uint8_t> rgba) : m_valid(true), m_rgba(rgba) { }
    bool isValid() const { return m_valid; }
    const SRGBA<uint8_t>& rgba() const { return m_rgba; }

private:
    bool m_valid { false };
    SRGBA<uint8_t> m_rgba { 0, 0, 0, 0 };
};

inline String serializationForHTML(const Color& color)
{
    if (!color.isValid())
        return String();
    char buffer[16];
    std::snprintf(buffer, sizeof buffer, "#%02x%02x%02x%02x", color.rgba().red,
        color.rgba().green, color.rgba().blue, color.rgba().alpha);
    return String(buffer);
}

struct FileChooserSettings {
    bool allowsMultipleFiles { false };
    Vector<String> acceptMIMETypes;
    Vector<String> acceptFileExtensions;
};

class FileChooser : public WTF::RefCounted {
public:
    const FileChooserSettings& settings() const { return m_settings; }
    void setSettings(FileChooserSettings settings) { m_settings = std::move(settings); }

    void cancelFileChoosing()
    {
        ++cancelCalls;
        if (onCancel)
            onCancel();
    }

    void chooseFiles(const Vector<String>& paths)
    {
        ++chooseCalls;
        chosenPaths = paths.size();
        if (onChoose)
            onChoose(paths);
    }

    int cancelCalls { 0 };
    int chooseCalls { 0 };
    size_t chosenPaths { 0 };
    std::function<void()> onCancel;
    std::function<void(const Vector<String>&)> onChoose;

private:
    FileChooserSettings m_settings;
};

class PopupMenuClient : public WTF::RefCounted {
public:
    virtual int listSize() const = 0;
    virtual bool itemIsSelected(unsigned) const = 0;
    virtual String itemText(unsigned) const = 0;
    virtual bool itemIsSeparator(unsigned) const = 0;
    virtual bool itemIsLabel(unsigned) const = 0;
    virtual bool itemIsEnabled(unsigned) const = 0;
    virtual void popupDidHide() = 0;
    virtual void valueChanged(unsigned, bool fireEvents = true) = 0;
};

class PopupMenu : public WTF::RefCounted {
public:
    virtual void show(const IntRect&, LocalFrameView&, int) = 0;
    virtual void hide() = 0;
    virtual void updateFromElement() = 0;
    virtual void disconnectClient() = 0;
};

class ColorChooserClient : public WTF::RefCounted {
public:
    virtual Vector<SRGBA<uint8_t>> suggestedColors() const = 0;
    virtual void didChooseColor(const Color&) = 0;
    virtual void didEndChooser() = 0;
};

class ColorChooser {
public:
    virtual ~ColorChooser() = default;
    virtual void ref() const = 0;
    virtual void deref() const = 0;
    virtual void reattachColorChooser(const Color&) = 0;
    virtual void setSelectedColor(const Color&) = 0;
    virtual void endChooser() = 0;
};

class DateTimeChooserClient {
public:
    virtual ~DateTimeChooserClient() = default;
    virtual void didChooseValue(const String&) = 0;
    virtual void didEndChooser() = 0;
};

struct DateTimeChooserParameters {
    struct Type {
        String value;
        String string() const { return value; }
    };

    Type type;
    String currentValue;
    double minimum { 0 };
    double maximum { 0 };
};

class DateTimeChooser {
public:
    virtual ~DateTimeChooser() = default;
    virtual void ref() const = 0;
    virtual void deref() const = 0;
    virtual void showChooser(const DateTimeChooserParameters&) = 0;
    virtual void endChooser() = 0;
};

} // namespace WebCore
