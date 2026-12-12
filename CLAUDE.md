# Notes for agents

This repo (AIOStreams Origin) is the hub for the owner's TV apps. Its sister repos:
- `Abdelrahman-7gab/iptv-origin`: IPTV Origin, the same engine as an IPTV-only app. Same tools and layout.
- `Abdelrahman-7gab/AIOStreams`: the owner's fork of the AIOStreams server the apps sign in to. Server changes
  and deploys belong there (its `deploy-server` skill, on the `subtitle-sync` branches).

The repo is public: never commit addresses on the owner's network, passphrases, tokens, signing keys,
configuration links or the Coolify dashboard address.

## Skills (`.claude/skills/`)
- `install-on-devices`: put either app on an LG TV, an Android TV box or an Android phone.
- `release`: build and publish a version of either app.

## The owner's standing rules
- Install the **bundled-IPTV** build of AIOStreams Origin on every TV and phone, never the plain one, unless asked.
- Publish LG files only when the LG app actually changed. Otherwise make a phone-only or Android-only release and
  leave the TVs alone. TV files stay reachable through `tools/tv-link.sh` (see `release`).
- IPTV Origin releases need the owner's yes before they are published. AIOStreams Origin releases the owner asked
  for can be published once they pass on a real device.
- The owner types TV passphrases themselves. Never type, print or store one.
- The LG Developer Mode renewal token is one per LG account (the owner's n8n workflow renews every TV with it).
  Never print it; copy it to the clipboard (`pbcopy`) if the owner wants to compare it.
- Explain things plainly: the owner isn't a developer.

## Hard-won facts
- Device addresses change (DHCP). Find devices by scanning, never trust an old address (`install-on-devices`).
- Older LG TVs only run Key Server (port 9991) while the Developer Mode app is open on screen.
- webOS TV Lite (budget 2022+ LGs) can't be rooted; without root nothing can replace LG's home screen or remove
  LG's own apps. lg-debloat and similar tools need root.
- Android: Play Protect asks on the TV/phone during `adb install`; the owner has to press Install anyway.
- Android release builds are signed with the key in `~/origin-build/android/keys/` (see README, Android TV).
  Updates must use the same key: copy that folder to any new build machine.
