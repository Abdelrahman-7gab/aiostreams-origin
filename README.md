# Native AIOStreams for LG webOS

An unofficial, native AIOStreams client for LG webOS TVs, including older ones (webOS 3 and later).
Work in progress.

Not affiliated with AIOStreams, LG or Stremio Origin.

## Licence
AGPL-3.0, see [LICENSE](LICENSE).

## Credits
- [stremio-origin/webos](https://github.com/stremio-origin/webos) (GPL-3.0): the webOS platform layer
  (window, remote keys, Luna calls) and the video pipeline are adapted from it, and so is the build approach
  (zig + the openlgtv webOS SDK). Each adapted file says where it came from.
- [AIOStreams](https://github.com/Viren070/AIOStreams) by Viren070 (AGPL-3.0): the server this app talks to;
  its API, sign-in flow, autoplay behaviour and look are followed here. The AIOStreams logo (from its
  `branding/` folder, AGPL-3.0) is used unmodified for the app icon and start screen, with credit.
- [native-aio](https://github.com/thomasrtg/native-aio) by thomasrtg (AGPL-3.0): a native AIOStreams client
  for Samsung TVs, used as a reference for the client side.
- [openlgtv/buildroot-nc4](https://github.com/openlgtv/buildroot-nc4): the webOS SDK the build uses.
- Since the switch to stremio-origin as the app (docs/FORK_PLAN.md), the whole app (src/ except src/core/aio.*,
  third_party/, assets/, tests/ and most of tools/) is stremio-origin/webos 1.2.1 by its authors (GPL-3.0, licence in
  third_party/licenses/stremio-origin-LICENSE; per-file notices kept), combined with this AGPL-3.0 work under GPLv3 §13.
