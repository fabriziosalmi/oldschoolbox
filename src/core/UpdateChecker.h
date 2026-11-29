#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <memory>

// Asynchronous, zero-dependency GitHub Releases update checker.
//
// Runs at most once per process session on macOS (NSURLSession) and Windows
// (WinINet). On Linux (JUCE_USE_CURL=0), JUCE lacks native HTTPS so no network
// call is attempted; the badge still opens the GitHub Releases page on click.
namespace UpdateChecker
{
    inline constexpr const char* kLatestApiUrl =
        "https://api.github.com/repos/fabriziosalmi/oldschoolbox/releases/latest";
    inline constexpr const char* kReleasesPageUrl =
        "https://github.com/fabriziosalmi/oldschoolbox/releases/latest";

    struct Semver
    {
        int major = 0;
        int minor = 0;
        int patch = 0;
        bool valid = false;
    };

    inline Semver parseSemver(const juce::String& raw)
    {
        auto s = raw.trim();
        if (s.startsWithIgnoreCase("v"))
            s = s.substring(1);
        const int dash = s.indexOfChar('-');
        if (dash >= 0)
            s = s.substring(0, dash);

        juce::StringArray parts;
        parts.addTokens(s, ".", "");
        if (parts.size() < 2 || parts.size() > 3)
            return {};

        for (const auto& p : parts)
            if (p.isEmpty() || !p.containsOnly("0123456789"))
                return {};

        Semver out;
        out.major = parts[0].getIntValue();
        out.minor = parts[1].getIntValue();
        out.patch = (parts.size() >= 3) ? parts[2].getIntValue() : 0;
        out.valid = true;
        return out;
    }

    inline bool isNewerVersion(const juce::String& latestTag, const juce::String& currentVersion)
    {
        const auto a = parseSemver(latestTag);
        const auto b = parseSemver(currentVersion);
        if (!a.valid || !b.valid)
            return false;
        if (a.major != b.major) return a.major > b.major;
        if (a.minor != b.minor) return a.minor > b.minor;
        return a.patch > b.patch;
    }

    inline juce::String expectedAssetSubstring()
    {
       #if JUCE_MAC
        return "macOS-universal";
       #elif JUCE_WINDOWS
        #if defined(_M_ARM64) || defined(__aarch64__)
         return "Windows-ARM64";
        #else
         return "Windows-x64";
        #endif
       #elif JUCE_LINUX
        #if defined(__aarch64__) || defined(_M_ARM64)
         return "Linux-arm64";
        #else
         return "Linux-x86_64";
        #endif
       #else
        return {};
       #endif
    }

    struct Result
    {
        bool valid = false;
        bool updateAvailable = false;
        juce::String latestTag;
        juce::String downloadUrl = kReleasesPageUrl;
    };

    inline Result parseReleaseJson(const juce::String& jsonText,
                                   const juce::String& currentVersion,
                                   const juce::String& assetSubstring)
    {
        Result res;
        const auto parsed = juce::JSON::parse(jsonText);
        if (!parsed.isObject())
            return res;

        const auto tag = parsed.getProperty("tag_name", {}).toString().trim();
        if (tag.isEmpty())
            return res;

        res.valid = true;
        res.latestTag = tag;
        res.updateAvailable = isNewerVersion(tag, currentVersion);

        const auto htmlUrl = parsed.getProperty("html_url", {}).toString().trim();
        if (htmlUrl.isNotEmpty())
            res.downloadUrl = htmlUrl;

        if (assetSubstring.isNotEmpty())
        {
            const auto assets = parsed.getProperty("assets", {});
            if (auto* arr = assets.getArray())
            {
                for (const auto& item : *arr)
                {
                    const auto name = item.getProperty("name", {}).toString();
                    const auto url  = item.getProperty("browser_download_url", {}).toString().trim();
                    if (name.containsIgnoreCase(assetSubstring) && url.isNotEmpty())
                    {
                        res.downloadUrl = url;
                        break;
                    }
                }
            }
        }
        return res;
    }

    namespace detail
    {
        inline std::atomic<bool>& checkStarted()
        {
            static std::atomic<bool> flag { false };
            return flag;
        }
        inline juce::CriticalSection& cacheLock()
        {
            static juce::CriticalSection cs;
            return cs;
        }
        inline Result& cachedResult()
        {
            static Result r;
            return r;
        }

       #if ! JUCE_LINUX
        class CheckerThread final : public juce::Thread, private juce::DeletedAtShutdown
        {
        public:
            CheckerThread(juce::String ver, juce::String sub, std::function<void(const Result&)> cb)
                : juce::Thread("OSBUpdateCheck"), currentVersion(std::move(ver)),
                  assetSub(std::move(sub)), onComplete(std::move(cb))
            {
                startThread();
            }

            ~CheckerThread() override
            {
                signalThreadShouldExit();
                stopThread(2000);
            }

            void run() override
            {
                if (threadShouldExit())
                    return;

                const juce::URL url(kLatestApiUrl);
                auto stream = url.createInputStream(
                    juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs(1500)
                        .withExtraHeaders("Accept: application/vnd.github+json\r\nUser-Agent: OldSchoolBox"));
                if (stream == nullptr || threadShouldExit())
                    return;

                const auto body = stream->readEntireStreamAsString();
                if (threadShouldExit())
                    return;

                const auto res = parseReleaseJson(body, currentVersion, assetSub);
                if (!res.valid || threadShouldExit())
                    return;

                {
                    const juce::ScopedLock sl(cacheLock());
                    cachedResult() = res;
                }

                if (onComplete && !threadShouldExit() && juce::MessageManager::getInstanceWithoutCreating() != nullptr)
                {
                    auto cb = onComplete;
                    juce::MessageManager::callAsync([fn = std::move(cb), res]() { fn(res); });
                }
            }

        private:
            juce::String currentVersion;
            juce::String assetSub;
            std::function<void(const Result&)> onComplete;
        };
       #endif
    } // namespace detail

    // Starts an async check once per process session. Calls onComplete on the
    // message thread when a valid result is ready (or immediately from cache).
    inline void startCheckAsync(const juce::String& currentVersion,
                                std::function<void(const Result&)> onComplete)
    {
        {
            const juce::ScopedLock sl(detail::cacheLock());
            if (detail::cachedResult().valid)
            {
                if (onComplete)
                    onComplete(detail::cachedResult());
                return;
            }
        }

       #if JUCE_LINUX
        // JUCE_USE_CURL=0 on Linux does not support HTTPS; keep manual release link only.
        juce::ignoreUnused(currentVersion, onComplete);
        return;
       #else
        if (detail::checkStarted().exchange(true, std::memory_order_acq_rel))
            return;

        // Owned by juce::DeletedAtShutdown so it stops cleanly before MessageManager teardown.
        new detail::CheckerThread(currentVersion, expectedAssetSubstring(), std::move(onComplete));
       #endif
    }
} // namespace UpdateChecker
