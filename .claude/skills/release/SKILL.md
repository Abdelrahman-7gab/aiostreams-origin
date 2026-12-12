---
name: release
description: Build and publish a release of AIOStreams Origin or IPTV Origin (LG, Android TV, phone). Use when asked to ship, release, publish or bump a version of either app.
---

# Release

Build steps and toolchains are in README ("Build it yourself"). Releases are made on an Apple silicon Mac; the
phone build needs a checkout path without spaces.

1. Decide what changed:
   - Shared code that the TVs use → full release (`tools/release-all.sh`: LG, Android TV, phone, SHA256SUMS).
   - Phone-only change → phone files only (`tools/phone/*`), no LG or TV files, so TVs aren't offered an update.
   - Android-only → Android files only. Never publish LG files whose code didn't change.
2. Bump the version in `pkg/appinfo.json` (the builds read it from there).
3. Test on a real device of each kind that changed (skill `install-on-devices`). If something can't be tested,
   say so in the release notes.
4. Push to `main`, then `gh release create v<version> <files> SHA256SUMS --title "<version>: <what changed>"`
   with plain notes that say which devices need it ("No TV changes" when that's true). Mark it Latest.
5. **After every release, phone-only too:** `tools/tv-link.sh v<version>` (attaches the newest Android TV APK under
   a fixed name, so the Downloader link keeps working). In iptv-origin, run its own `tools/tv-link.sh`.
6. IPTV Origin: ask the owner before step 4.

Signing: `~/origin-build/android/keys/` holds the release key. Never commit it; on a new machine copy that folder
from the old one, or updates won't install over the existing apps.
