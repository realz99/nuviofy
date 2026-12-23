# RBTV+ live games + hosts-file ad blocking

This fork adds two features on top of upstream [jyan1992/nuviofy](https://github.com/jyan1992/nuviofy):

1. **RBTV+ live games** — the live-match feed of the RBTV+ Android app (`com.rblive.app`, v3.0.324) is read directly through the feed's own API. Every stream is a direct HLS playlist resolved through the feed; nothing opens a web page, a WebView or an ad pop-up.
2. **Hosts-file ad blocking** — [StevenBlack/hosts](https://github.com/StevenBlack/hosts) is fetched at start-up on a worker thread, cached in memory, and enforced in the app's HTTP layer (`rede_pedir`), so ad, tracker and pop-up domains are refused before a connection is made. The AdMaven / MBridge / Mintegral domains the RBtv++ app bundles are always refused.

The RBTV+ app itself was decompiled and audited first (see [RBtv++ APK audit](#rbtv-apk-audit) below) to recover the feed protocol and to find where its pop-ups come from.

---

## What was added

| File | Purpose |
| --- | --- |
| `src/rbtv.h` | Public API: `RbtvGame`, `RbtvStream`, `rbtv_ao_vivo`, `rbtv_streams`, `rbtv_url_decodificar`, `rbtv_rot47`, `rbtv_estado`, `rbtv_esporte`, `rbtv_liga_id`, and the ad-block functions. |
| `src/rbtv.c` | RBTV+ feed client (protobuf reader, version token, live feed across all sport types, match detail, stream detail, ROT47 URL decode) and the StevenBlack hosts parser/matcher (`rbtv_adblock_iniciar`, `rbtv_adblock_bloqueado`, `rbtv_adblock_url_bloqueada`). |
| `src/rede.c`, `src/rede_pedido.inc` | `rede_pedir` refuses blocked hosts before any connection (`rbtv_adblock_url_bloqueada`). |
| `src/app.c` | `rbtv_adblock_iniciar()` runs once at start-up on a detached worker thread. |
| `deploy/app/art/icones/rbtv.png`, `mt_rbtv.png` | Yellow RBTV icon for the menu (square icon and line-menu variant). |
| `android/app/src/main/res/drawable-nodpi/rbtv_logo.png`, `rbtv_wordmark.png` | Yellow RBTV icon and "RBTV+" wordmark for the Android resources. |

### How it behaves

- At start-up the app fetches the StevenBlack hosts list on a worker thread and keeps the parsed domain set in memory. Every request made through `rede_pedir` checks the host (and its parent domains) first; a blocked host fails as a transport error without opening a socket. The AdMaven / MBridge / Mintegral domains are blocked even before the list arrives.
- The RBTV+ feed client is a self-contained C module: `rbtv_ao_vivo()` returns every live and upcoming game across all sport types (with live scores and stream availability), and `rbtv_streams(game)` resolves the game's playable streams (direct HLS URLs with their headers). `rbtv_url_decodificar()` decodes the feed's ROT47 stream URLs.
- Because playback is a plain HLS URL, the RBtv++ app is never launched and its ad SDK is never loaded.

### Remaining UI wiring (not compiled on the original machine)

The module and the ad-block hook are in place and `src/rbtv.c` was syntax-checked with the NDK clang (`-fsyntax-only -std=c11 -Wall -Wextra`). The full APK build needs Linux + Android SDK + NDK r27 + CMake + Ninja + SDL2 (`tools/android/deps.sh`, `tools/android.sh`), which was not available on the Windows machine this fork was prepared on. To finish the on-screen integration:

1. Add a `MENU_RBTV` destination to `menu.h` (before `MENU_N`) and to `menu.c`: `ROTULOS` ("RBTV+"), the `icone` and `iconeTraco` name arrays (`"rbtv"` / `"mt_rbtv"`), and `TV_ORDEM` / `LAT_ORDEM` (and optionally the `NUV` list in `topoLista`).
2. Add a `TELA_RBTV` screen in `app.c` (enum, `trocarTela`, draw and key handling) that calls `rbtv_ao_vivo()` on a worker, lists the games by sport with live scores, calls `rbtv_streams()` for the selected game, and plays the chosen stream's URL (with its `headers`) through the existing player.
3. Rebuild with `tools/android.sh` and publish the APK.

---

## RBTV+ feed protocol (recovered from RBtv++.apk)

Base URL: `https://apis-data10.tcpwe138stya.ru`

Headers sent by the app:

```
user-agent: rbapp/--dg-snd-app-324/3.0.324/android_34_14/Google_Pixel_7_arm64/UTC/en
origin: https://www.rbtv77.com
referer: https://teagan01bp.mvksstick9uq6cprotection.cfd/
```

1. `GET /api/common/bs/home?sportType=1` → protobuf `PBResponse` (field 10 = data) → `PBBodySignatureResp` (field 1 = map entries `{1: key, 2: value}`) → `kv[100]` is the version token (e.g. `g2a564e91bcfaeb030b8e613cbf89853b5`).
2. `GET /sfver{version}/api/match/live?language=0&sportType={n}&stream=true` → `PBMatchLiveResp`: field 1 repeated `PBDataMatch`, field 2 repeated `PBDataStream` (`matchId` in field 50 marks stream availability).
   Sport types: 1 football, 2 basketball, 3 tennis, 4 baseball, 6 cricket, 7 moto, 8 rugby, 9 am-football, 10 aussie-rules, 11 hockey, 12 badminton, 13 volleyball, 14 fighting, 15 cycling, 16 handball, 17 golf, 18 darts, 19 athletics, 90 other.
3. `GET /sfver{version}/api/match/detail?matchId=…&language=0&sportType=…&stream=true` → `PBMatchDetailResp`: field 1 match, field 2 repeated `PBDataStream` (1 streamId, 3 name, 5 streamStatus, 8 priority, 9 siteType, 50 matchId).
4. `GET /api/stream/detail?matchId=…&sportType=…&streamId=…&siteType=…&continent=EU&country=GB&digit=snd` → `PBStreamResp`: field 2 `PBDataStream` with field 4 URL (ROT47, then drop the first 8 characters), field 12 backup domains, field 20 headers map, field 3 name.

`PBDataMatch` fields: 1 matchId, 2 sportType, 3 matchDate (ms), 4 status, 10 league (`PBDataLeague`: 1 leagueId, 2 sportType, 3 name map, 4 logo, 80 country), 19 name, 20 home (`PBDataContender`: 1 sportType, 2 name, 10 team `PBDataTeam` {1 teamId, 2 sportType, 3 name map, 4 logo}, 20 player), 21 away, 22 homeScore, 23 awayScore, 30 repeated contender, 85 pageUrl.

Status values: `0` upcoming; `10`, `100–105`, `200–214`, `300–9000` live; `10000` finished; `10001–10404` cancelled/postponed.

The decoded URL is a direct HLS playlist (`.m3u8`). A generic player User-Agent is enough to fetch it (a curl User-Agent gets HTTP 403 from the CDN).

---

## RBtv++ APK audit

Static audit of `RBtv++.apk` (SHA-256 `0bf37ca2e4c768032620311a0b1dcd5d793c31dcee1d1c7fd75c3ff62a72c00a`) using the [REA-Prompts](https://github.com/JoasASantos/REA-Prompts) Android workflow (`rea-agents` 7.2.0, pinned `jadx-headless-mcp` 0.8.0, SHA-256 `4b9a01c23845c123c217840182d2b5f2c26a7ca20dec3d08810b310fc80a2372`) plus apktool 3.0.3.

- **Package:** `com.rblive.app` — "RBTV+" v3.0.324 (324), minSdk 21, targetSdk 34. 10,321 classes, 1,645 resources, 28 components (12 activities, 7 services, 4 receivers, 5 providers).
- **Permissions:** `INTERNET`, `ACCESS_NETWORK_STATE`, `ACCESS_WIFI_STATE`, `WAKE_LOCK`, `READ_EXTERNAL_STORAGE`, `WRITE_EXTERNAL_STORAGE`, `REQUEST_INSTALL_PACKAGES`, `QUERY_ALL_PACKAGES`, `com.google.android.gms.permission.AD_ID`, `ACCESS_ADSERVICES_ATTRIBUTION`, `ACCESS_ADSERVICES_AD_ID`, `BIND_GET_INSTALL_REFERRER_SERVICE`, `DYNAMIC_RECEIVER_NOT_EXPORTED_PERMISSION`.
- **Cleartext traffic:** `android:usesCleartextTraffic="true"`; `android:allowBackup="true"`.
- **Exported components:** `SplashActivity`, `HomeActivity`, `ActivationActivity` (launcher), `ProfileInstallReceiver` (guarded by `android.permission.DUMP`), plus Mintegral/MBridge ad activities (`com.mbridge.msdk.out.LoadingActivity`, `com.mbridge.msdk.reward.player.MBRewardVideoActivity`) and `com.mbridge.msdk.foundation.same.broadcast.NetWorkChangeReceiver`.
- **Ad SDKs:**
  - **AdMaven** — `com.admaven.ads.AdMavenInitProvider` (init ContentProvider), `admaven_app_id` = `355552`, `admaven_enabled` = `false` in resources (the server config can still enable it). `AdMavenManager.showPlayerInterstitial` is called from `PlayerActivity` when a stream is opened, and `preloadPlayerInterstitial` from `HomeActivity`; the interstitial is gated by `ADManager.isEnableAD()` and a server-provided `AppSdkAdConfig` (`KEY_COMMON_AD_APP_SDK`).
  - **Mintegral / MBridge** — `com.mbridge.msdk.*` ad activities and receivers.
- **Analytics / other SDKs:** Firebase (analytics, crashlytics, install referrer), IjkPlayer (`tv.danmaku.ijk.media.player`), Gson, OkHttp.
- **Domains seen in the decompiled app code:** `apis-data10.tcpwe138stya.ru`, `apis-live.ta2mnt200stayr2.cfd`, `logos1.tcpwe138stya.ru`, `www.rbtv77.com`, `teagan01bp.mvksstick9uq6cprotection.cfd`, `vip1.openaicommunities.click` / `.shop` / `.bond`, `vip1.openalcommunities.sbs`, `wv19.cqz2s4slopeby3zborder.cfd`, `go.nordvpn.net`, plus DoH resolvers (`dns.google`, `cloudflare-dns.com`, `dns.quad9.net`, `doh.opendns.com`, `dns.nextdns.io`, `dns.alidns.com`, `dns.adguard-dns.com`).
- **Where the pop-ups come from:** the RBtv++ app shows an AdMaven interstitial when a player opens (`PlayerActivity` → `AdMavenManager.showPlayerInterstitial`) and bundles Mintegral/MBridge ads. This fork never runs the RBtv++ app or its ad SDK; streams are played directly, and the StevenBlack hosts list blocks AdMaven/MBridge and other ad domains for every request the app makes.
- **Icons extracted from the APK:** `res/drawable-xxxhdpi/ic_launcher.png` (256×256 yellow rounded square, dark "RB"), `res/mipmap-xxxhdpi/ic_launcher_round.png`, `res/drawable-xhdpi/ic_home_logo.png` (600×152 "RBTV+" wordmark).

---

## Build notes

- Android: `bash tools/android/deps.sh` then `bash tools/android.sh` (Linux + Android SDK + NDK r27 + CMake + Ninja + SDL2).
- `src/rbtv.c` is picked up automatically by the `src/*.c` glob in `android/app/src/main/cpp/CMakeLists.txt`.
- `src/rbtv.c` was syntax-checked with the NDK clang (`aarch64-linux-android24-clang -fsyntax-only -std=c11 -Wall -Wextra -I src src/rbtv.c`): clean.
- No new dependencies were added: the feed client uses the app's existing `rede_pedir` HTTP layer and a small hand-written protobuf reader.

## Credits

- Upstream: [jyan1992/nuviofy](https://github.com/jyan1992/nuviofy) (GPL-3.0).
- Hosts list: [StevenBlack/hosts](https://github.com/StevenBlack/hosts).
- REA workflow: [JoasASantos/REA-Prompts](https://github.com/JoasASantos/REA-Prompts), [reacher-z/Awesome-REA](https://github.com/reacher-z/Awesome-REA).
