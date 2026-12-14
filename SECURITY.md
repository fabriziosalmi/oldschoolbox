# Security Policy

## Reporting a Vulnerability

If you discover a security vulnerability in OldSchoolBox (such as a crash or memory corruption triggered by malformed WAV/AIFF files, MIDI input, or plugin state XML), please report it privately rather than opening a public issue.

- **Contact**: Use GitHub Security Advisories on this repository (`Security` tab -> `Report a vulnerability`).
- **Response**: We aim to acknowledge reports within 72 hours and coordinate a fix before public disclosure.

## Scope

OldSchoolBox is a local-first audio plugin (VST3/AU/Standalone) built with `JUCE_USE_CURL=0` and `JUCE_WEB_BROWSER=0`. The only optional outbound network call is a single read-only HTTPS GET to the GitHub Releases API in `UpdateChecker` (once per session on macOS/Windows, no telemetry, no user data). Security-relevant boundaries are:
- Custom WAV/AIFF file parsing in `ChaosSampleBus` (8-second cap, stereo/mono decoding)
- Saved plugin state XML/base64 deserialization in `PluginProcessor::setStateInformation`
- Incoming MIDI parsing in `MidiRouter` and `MidiLearnManager`
