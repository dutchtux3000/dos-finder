# Web Rendering Proxy (WRP) & Archaic Technical Reference

**Repository:** [tenox7/wrp](https://github.com/tenox7/wrp)  
**Companion Client:** [tenox7/archaic](https://github.com/tenox7/archaic)

---

## 1. Overview & Architecture

**Web Rendering Proxy (WRP)** renders modern web pages inside a headless Chromium-based browser (via `chromedp`) on a modern host and serves them to vintage computers and early web browsers over plain HTTP.

WRP operates across four primary modes:
1. **Browser-in-Browser Mode:** Serves an HTML wrapper (`wrp.html`) containing UI controls and an `<img ismap>` viewport (or simplified HTML).
2. **HTTP Proxy Mode:** Acts as a standard HTTP proxy with `/proxy.pac` auto-configuration.
3. **VNC Mode (`-vnc :5901`):** Exposes the browser session over VNC.
4. **Archaic Client Mode:** Communicates directly with the native **Archaic** GUI browser using row slicing (`sl=1`), live keystroke forwarding (`/keys`), and custom low-overhead bitmap formats (`ABM`, `ABM3`, `AB8`).

### Server Requirements
* Modern OS capable of running Go binaries (not legacy OSes such as Windows 98 or XP).
* Preinstalled Chromium-based browser (Google Chrome, Chromium, Brave Browser, or Brave Origin).
* Default listener on port `:8080`.

---

## 2. Rendering Modes: ISMAP vs. Simple HTML (`-m html`)

WRP supports two primary content-delivery modes, selectable on the server via `-m` or dynamically by the client.

### Graphical ISMAP Mode (`-m ismap`)
* **Mechanism:** Captures a screenshot of the headless browser viewport and serves it inside an HTML server-side `<img ismap>` element (supported since NCSA Mosaic 0.6B).
* **Interaction:** Clicking anywhere on the image sends `?X,Y` pixel coordinates to WRP, which translates them into real mouse clicks inside headless Chrome, waits for `-s` (default `2s`), and returns an updated image.
* **Best For:** Complex web applications, modern CSS grid/flexbox layouts, interactive dashboards, and JavaScript-heavy interfaces.

### Simple HTML Mode (`-m html`)
* **Headless Fetch & Execution:** Loads the target page in headless Chromium so JavaScript-rendered content, modern TLS/HTTPS, and redirects resolve properly.
* **DOM Simplification (`shtml.go`):** Extracts the rendered DOM and strips modern stylesheets, scripts, and unsupported tags, leaving clean structural HTML (headings, paragraphs, lists, basic tables, links, and forms) compatible with 1990s browsers (Mosaic, Netscape 1–3, early IE).
* **Link & Form Rewriting:** Rewrites hyperlinks and form actions to route back through WRP.
* **Per-Image Conversion & Resizing:** Fetches individual `<img>` elements from the page, transcodes them to the selected legacy format (`PNG`, `GIF`, or `JPG`), and scales them down to fit within a client-specified maximum pixel dimension.
* **Best For:** Reading articles, documentation, wikis, forums, and text-heavy sites with native client fonts, smooth local scrolling, selectable text, and minimal bandwidth/CPU overhead.

### Client-Side Mode Selection
Clients can switch between `ismap` and `html` modes depending on how they connect:
* **Browser-in-Browser Web UI:**
  * **Toolbar Dropdown:** Use the **`M` (Mode)** `<select>` menu at the top of `wrp.html` before clicking **Go**; the choice persists across subsequent clicks in the form state.
  * **URL Query Parameter:** Pass `m=html` or `m=ismap` directly in the URL (e.g., `http://<wrp-host>:8080/?url=http://example.com&m=html`), useful for early browsers lacking `<form>` support.
* **Archaic Client (`tenox7/archaic`):**
  * Hides WRP's toolbar menus by default to maximize screen area.
  * Launch with **`archaic -a HOST:8080`** to expose WRP's **`M`** (mode), **`T`** (image type), and **`C`** (color/dither) menus for toggling into `html` mode on demand.
* **HTTP Proxy Mode (`/proxy.pac`):**
  * Does **not** inject WRP's HTML control bar into proxied pages; the mode is fixed by the server's `-m` CLI flag.

---

## 3. HTTP Proxy Mode Specification

In HTTP proxy mode, configuration is controlled exclusively via server CLI flags rather than HTML form inputs.

* **Proxy Auto-Config:** Served at `http://<wrp-host>:8080/proxy.pac`.
* **HTTP-to-HTTPS Rewriting:** Legacy clients should request `http://` URLs; WRP automatically upgrades/rewrites requests to `https://` upstream when required.
* **Direct HTTPS Limitations:** Direct `https://` proxy `CONNECT` requests have limited support (no `/suffix` or path rewriting).

---

## 4. Server CLI Flags Reference

| Flag | Default | Description |
| :--- | :--- | :--- |
| `-l` | `:8080` | Listen address and port. |
| `-m` | — | Render mode: `ismap` (rendered image with clickable imagemap) or `html` (simplified HTML). |
| `-t` | `gif` | Image format: `gif`, `png`, or `jpg`. |
| `-g` | `1152x600x216` | Viewport geometry as `WxHxC` (`C` = GIF color count; `H` = `0` for unlimited full-page height). |
| `-d` | `pics` | Dither mode for 2-color GIFs: `all`, `pics` (photos only), or `none`. |
| `-q` | `75%` | JPEG image quality. |
| `-h` | `true` | Browser window visibility: `true` (headless), `false` (visible), or `minimized`. |
| `-n` | `false` | Retain generated imagemaps and images in memory instead of freeing after use. |
| `-ui` | `wrp.html` | Path to custom HTML UI template file. |
| `-ua` | — | Custom User-Agent string (overrides default headless UA in `ismap` mode only). |
| `-s` | `2s` | Delay after page load/interaction before capturing a screenshot. |
| `-b` | — | Path to browser executable (e.g., Brave Browser). |
| `-profile` | — | Chrome user-data directory to persist cookies, logins, and sessions across runs. |
| `-archaic` | latest `tenox7/archaic` | GitHub release API URL for `/archaic-update` and `/archaic-download` (empty disables). |
| `-vercheck` | latest `tenox7/wrp` | GitHub release API URL checked at startup and daily (empty disables). |

---

## 5. HTTP Endpoints & Protocol Conventions

| Endpoint | Purpose & Behavior |
| :--- | :--- |
| `/` (Root / Gateway) | Browser-in-browser UI (`wrp.html`) and HTTP proxy entry point. Supports `?url=...`, `m=ismap\|html`, `?X,Y` ISMAP clicks, and `sl=1` row slicing. |
| `/proxy.pac` | Serves Proxy Auto-Config (`.pac`) script for automatic client proxy setup. |
| `/keys` | Receives live keystrokes typed in a client window and injects them into the focused element in headless Chrome without rendering a new screenshot. Logs only key count for privacy. |
| `/archaic-test` | Serves a sample rendered page image for client format/decode benchmarking; accepts client telemetry via the `X-Archaic-Note` header. |
| `/archaic-download` | Lists and serves prebuilt Archaic client binaries over plain HTTP (proxied from the `-archaic` release API). |
| `/archaic-update` | Handles self-update checks and binary downloads for the Archaic client. |

### Interactive Session Primitives
* **Row Slicing (`sl=1`):** Captures the full page once in headless Chrome and streams horizontal row slices on demand as the client scrolls. For GIFs, WRP quantizes and dithers requested rows first and processes remaining rows in the background. Omits server-side `Up`/`Dn` scroll buttons.
* **Live Keyboard Input (`kb` + `/keys`):** WRP embeds a hidden `kb` field (`text`, `password`, or `none`) in its HTML form reflecting focus state in Chrome. When active, capable clients stream keystrokes directly to `/keys` without triggering full-page image re-renders on every keypress.

---

## 6. Archaic Client (`tenox7/archaic`)

**Archaic** is a lightweight native GUI browser built specifically for WRP, bringing web browsing to vintage platforms that lacked native graphical browsers (e.g., AT&T 3B1/3B2, DMD 5620 Blit, VAX/VMS, Mac OS 6/7, SCO XENIX, Atari GEM, Plan 9/9front, early Windows NT).

### Key Capabilities
* **Native Window & Scrollbar Sync:** Reports exact window dimensions, local scroll offsets, and display color depth (`2`–`256` colors) to WRP automatically.
* **Auto-Benchmarking (`/archaic-test`):** Measures download + decode latency across formats at startup/testing and adjusts `Accept` `q` weights dynamically.
* **Deferred Refresh Typing:** Streams keystrokes to `/keys` while displaying typed characters in the status bar, waiting **3 seconds** after typing stops (`-r n`) before fetching a fresh screenshot (or submitting immediately on `Return`).
* **Self-Updates over HTTP:** Queries `/archaic-update` once per run (or via `-u`), replacing its binary automatically when run as `root`.

### Archaic CLI Usage
```sh
archaic [-g WxH+X+Y] [-c n] [-f type] [-r n] [-a] [-u] [-n] HOST:8080
```

| Flag | Description |
| :--- | :--- |
| `-g WxH+X+Y` | Initial window geometry and screen position. |
| `-c n` | Color count (`2`–`256`) and dither hints (`2p`, `2d`, `2n`, `256d`, `216n`). |
| `-f type` | Force image format (`gif`, `abm`, `abm3`, `ab8`, or `small`) instead of auto-benchmarking. |
| `-r n` | Seconds to wait after typing stops before requesting a new screenshot (default `3`, `0` = never). |
| `-a` | Show WRP's `M` (mode), `T` (type), and `C` (color) menus. |
| `-u` / `-n` | Check/install update and exit (`-u`), or disable update checks (`-n`). |
| `-t` / `-o file` / `-s script` | Headless test mode (`-t`), dump first image as PBM/PPM (`-o`), or replay an input script (`-s`). |

---

## 7. Custom ABM Image Format Family

Standard web formats (GIF, PNG, JPEG) require bit-level LZW/DEFLATE/DCT decompression and planar-to-chunky conversion that bottleneck vintage CPUs. WRP and Archaic use three custom big-endian formats designed to map directly onto native framebuffers:

| Format | MIME Type | Color Depth | Target Bottleneck | Reference Benchmark |
| :--- | :--- | :--- | :--- | :--- |
| **ABM** | `image/x-abm` | 1-bit (B&W) | **Slow CPU** (fast LAN/serial) | Decodes 1 screen in **~0.2s** on a 10 MHz 68010 (byte-aligned, zero bit-twiddling). |
| **ABM3** | `image/x-abm3` | 1-bit (B&W) | **Slow Line** (e.g., 9600 baud serial) | **~39% smaller** than ABM; decodes in **~2.75s** on a 10 MHz 68010. |
| **AB8** | `image/x-ab8` | Up to 256 colors | **Slow Color CPU** (e.g., 68030 Mac) | Decodes 1 screen in **~0.4s** on a 16 MHz 68030 (vs. **1.3s** for GIF); typically smaller than GIF. |

### Binary Structure & Compression Details
* **ABM (`image/x-abm`):**
  * **Header:** 3-byte magic `"ABM"`, 1-byte packing version, 2-byte width (MSB), 2-byte height (MSB), 1-byte depth (`1`), 1-byte flags.
  * **Payload:** Byte-packed 1-bit scanlines (`1` = black, `0` = white) using byte-aligned run/row packing so the client copies whole bytes directly into 1-bit video memory.
* **ABM3 (`image/x-abm3`):**
  * **Header:** `"ABM"`, packing byte `'3'`, 2-byte width, 2-byte height, depth `1`, flags `0`.
  * **Payload:** Uses an **MQ adaptive binary arithmetic coder** (47-state probability engine as in JBIG2/JPEG 2000, without byte stuffing) encoding *same-row* flags, *white-row* flags, per-byte *same-byte* flags (5-bit neighbor context), and changed pixels predicted from a **14-bit 2D context** (4 preceding pixels on the current row + 5 pixels each from the two rows above).
* **AB8 (`image/x-ab8`):**
  * **Header:** `"AB8"`, packing byte `'1'`, 2-byte width, 2-byte height, 1-byte color count (`colors - 1`), followed by the RGB palette.
  * **Payload:** 1 byte per pixel (chunky 8-bit framebuffer layout) compressed with a **byte-oriented LZ/RLE token stream** supporting five copy operations: literal runs, repeat previous byte (`run`), copy from row above (`up`), short back-reference (`1..256` bytes), and far back-reference (`1..65,536` bytes).

### Format Negotiation (`picfmt.go`)
1. Archaic advertises supported formats with `Accept` quality weights (e.g., `Accept: image/x-abm, image/x-abm3;q=0.5`).
2. WRP encodes the slice in all formats tied for the highest `q` preference and returns the **smallest** payload (breaking ties toward faster-decoding formats).
3. WRP sets the **`X-Fast-Length`** response header to the byte size of the fastest-decoding variant (`abm` or `ab8`), enabling Archaic to weigh wire size against local CPU decode time.