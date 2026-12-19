# WRP Dedicated Client Specification

A complete technical specification for building a custom, native GUI client compatible with **Web Rendering Proxy (`tenox7/wrp`)**, modeled after `tenox7/archaic`.

---

## 1. Architecture & Client State Model

Unlike generic vintage web browsers (Mosaic, Netscape, IE 1.5) that render WRP inside an HTML `<form>` wrapper, a dedicated client owns its native OS window and scrollbar, delegating TLS, HTML5, CSS, JavaScript, and page layout to WRP.

### Required Local Client State
1. **Connection & Viewport:**
   - `host`: WRP server address and port (default `:8080`).
   - `win_w`, `win_h`: Client content area width and height in pixels.
   - `scroll_y`: Current vertical scroll offset from the top of the document (`0` at top).
   - `total_h`: Full rendered height of the current web page in pixels.
   - `color_mode`: Color count and dither hint (`2p`, `2d`, `2n`, `216n`, `256d`).
   - `accept_header`: Negotiated MIME preference string (e.g., `image/x-abm, image/x-abm3;q=0.5`).
2. **Active Page Resources (parsed from WRP HTML responses):**
   - `img_url`: Image slice endpoint (e.g., `/img/<session_id>.gif`).
   - `map_url`: Imagemap click endpoint (e.g., `/map/<session_id>.map`).
   - `kb_state`: Remote input focus state (`text`, `password`, or `none`).
3. **Timers & Buffers:**
   - **Slice Cache:** Offscreen framebuffer or strip cache keyed by vertical row ranges `[y, y + h)`.
   - **Typing Refresh Timer:** 3-second idle countdown (`-r n`, default `3s`, `0` = disabled) after the last keypress before re-capturing the screen.

---

## 2. How the Client Determines Total Page Height

When `sl=1` (sliced mode) or `h=0` is sent, WRP renders the **entire document height** in headless Chrome onto a single tall offscreen canvas instead of cropping to the window height. Your client learns the page's vertical dimensions through two mechanisms:

1. **Full Document Height in the HTML Wrapper (`height="TOTAL_H"`):**
   - In non-sliced mode (`sl=0`, `h=480`), WRP outputs `<img src="/img/<id>.gif" width="640" height="480" ismap>`, matching your requested viewport height.
   - When **`sl=1`** is passed, WRP measures the full rendered document height (for example, `3420` px) and writes that total height into the HTML response's `<img>` tag (`height="3420"`), while omitting server-side `Up`/`Dn` scroll buttons.
   - **Client Action:** Parse the `height` attribute from the `<img ... ismap>` tag in WRP's HTML response to set `total_h`, compute your scrollbar thumb ratio (`win_h / total_h`), and clamp scrolling to `max_scroll_y = max(0, total_h - win_h)`.

2. **Clamped Slice Height in Binary Image Headers (`GET /img/<id>?y=Y&h=H`):**
   - When requesting a vertical strip starting at offset `y` with requested height `h`, WRP clamps the slice to the actual bottom of the rendered canvas:
     $$\text{actual\_rows} = \min(h, \text{total\_h} - y)$$
   - The binary header of the returned image (**ABM**, **ABM3**, **AB8**, **GIF**, or **PNG**) always encodes the **exact returned pixel height** in its `height` field.
   - **Client Action:** Always read the `height` field from the decoded image header rather than assuming `returned_h == requested_h`. If `returned_h < requested_h` (or `0` rows when `y >= total_h`), you have reached the bottom edge of the page.

---

## 3. Complete HTTP API Specification

### A. Startup Format Benchmark (`GET /archaic-test`)
Determines whether the client is CPU-bound (slow decompression) or link-bound (slow serial/network bandwidth).

1. **Request Sample Image:**
   ```http
   GET /archaic-test?w=640&h=480&c=2p HTTP/1.1
   Accept: image/x-abm
   X-Archaic-Note: picture test: starting
   ```
   - `w`, `h`: Client viewport dimensions.
   - `c`: Color/dither mode (`2p`, `256d`, etc.).
   - `Accept`: Test candidate formats one by one (`image/x-abm`, `image/x-abm3`, `image/x-ab8`, `image/gif`).
2. **Measure Total Latency:** Time `download_duration + framebuffer_decode_duration` for each format.
3. **Report Result & Lock `Accept` Header:**
   ```http
   GET /archaic-test HTTP/1.1
   X-Archaic-Note: picture test: ABM 0.21s, ABM3 2.75s: ABM is faster
   ```

---

### B. Page Navigation & Session Actions (`GET /`)
Loads a URL, executes a search, or triggers a browser control action. Always include `sl=1` to enable client-driven scrolling.

```http
GET /?url=https%3A%2F%2Fexample.com&w=640&h=480&c=2p&m=ismap&sl=1 HTTP/1.1
```

| Parameter | Values / Format | Description |
| :--- | :--- | :--- |
| `url` | URL or search query | Target page URL (`http://` or `https://`) or search terms. |
| `w` | Integer | Client viewport width in pixels. |
| `h` | Integer | Client viewport height in pixels (`0` disables slicing and returns full height). |
| `c` | `2p`, `2d`, `2n`, `216n`, `256d` | Color count + dither (`p` = photos only, `d` = all, `n` = none). |
| `m` | `ismap` or `html` | Render mode (`ismap` = graphical image, `html` = simplified HTML 1.0/2.0). |
| `t` | `gif`, `png`, `jpg` | Fallback standard image format. |
| `z` | Float (e.g., `1.0`) | Page zoom/scale factor. |
| `sl` | `1` | Enables row-sliced image streaming (`sl=1`). |
| `Fn` | `Bk`, `St`, `Re`, `Bs`, `Rt` | Control action: Back (`Bk`), Stop/Re-capture (`St`), Reload (`Re`), Backspace (`Bs`), Return (`Rt`). |
| `k` | String | Legacy keystroke submission fallback. |

**Required HTML Response Scraping:**
- `<a href="/map/<session_id>.map">` $\rightarrow$ store as `map_url`
- `<img src="/img/<session_id>.<ext>" width="..." height="..." ismap>` $\rightarrow$ store `src` as `img_url` and `height` as `total_h`
- `<input type="hidden" name="kb" value="text|password|none">` $\rightarrow$ store as `kb_state`

---

### C. Fetching Horizontal Viewport Slices (`GET /img/<session_id>.<ext>`)
Fetches a specific horizontal strip of the rendered page as the user scrolls.

```http
GET /img/Kyqfi5nasAtv2BGGZNdkcu.gif?y=0&h=480 HTTP/1.1
Accept: image/x-abm, image/x-abm3;q=0.5, image/gif;q=0.1
```

- **Query Parameters:**
  - `y`: Vertical pixel offset from the top of the page (`0` = top).
  - `h`: Requested slice height in pixels (typically `win_h`, or smaller bands for pre-fetching).
- **Server Behavior:**
  - WRP renders the page once in headless Chrome, computes GIF palette/dithering for the requested `[y, y+h)` rows immediately, and processes remaining rows in the background.
  - WRP evaluates all formats tied for the client's highest `q` weight in `Accept` and transmits the **smallest** payload (breaking ties toward faster decoding).
- **Response Headers:**
  - `Content-Type`: Actual format returned (`image/x-abm`, `image/x-abm3`, `image/x-ab8`, `image/gif`, `image/png`, `image/jpeg`).
  - `X-Fast-Length`: Byte size of the fastest-decoding variant (`abm` or `ab8`) for telemetry/adaptive `q`-tuning.

---

### D. Mouse Click Forwarding (`GET /map/<session_id>.map?X,Y`)
Translates local window clicks into remote headless Chrome mouse clicks.

1. Convert window coordinates `(win_x, win_y)` to document coordinates:
   $$\text{doc\_x} = \text{win\_x}, \quad \text{doc\_y} = \text{win\_y} + \text{scroll\_y}$$
2. Send the ISMAP coordinate query:
   ```http
   GET /map/Kyqfi5nasAtv2BGGZNdkcu.map?312,665 HTTP/1.1
   ```
3. WRP clicks `(312, 665)` in Chrome, waits for settle delay (`-s`), and returns a new HTML response with updated `img_url`, `map_url`, `total_h`, and `kb_state`.

---

### E. Live Keystroke Streaming (`POST /keys`)
Streams keystrokes into a focused remote form input without triggering a new screenshot on every keypress.

```http
POST /keys HTTP/1.1
Content-Type: application/x-www-form-urlencoded

k=hello+world
```

- **Active Condition:** Only stream to `/keys` when `kb_state` is `"text"` or `"password"`. When `kb_state == "none"`, keys such as `Space`, `b`, `Up`, `Down`, `PageUp`, and `PageDown` should scroll locally instead.
- **Refresh Rules:**
  - **On `Return` / `Enter`:** Submit the key / `Fn=Rt` and immediately request a screen re-capture (`GET /?Fn=St&w=...&h=...&c=...&sl=1`).
  - **On Character Input:** Reset a **3-second idle timer** on each keystroke; when 3 seconds pass with no typing, request `GET /?Fn=St&w=...&h=...&c=...&sl=1` to update the rendered input box.

---

### F. Self-Update Check (`GET /archaic-update`)
Optional endpoint for checking client binary updates hosted via WRP's `-archaic` release proxy:
```http
GET /archaic-update HTTP/1.1
User-Agent: archaic/1.0 (os-arch)
```

---

## 4. Supported Image Formats & Custom Wire Specifications

### Format Comparison & Performance Matrix

| Format | MIME Type | Color Depth | Compression / Encoding | Target Hardware / Bottleneck |
| :--- | :--- | :--- | :--- | :--- |
| **ABM** | `image/x-abm` | 1-bit (B&W) | Byte-aligned row/run packing (zero bit-twiddling) | **Slow CPU** (e.g., 10 MHz 68010; ~0.2s/screen) |
| **ABM3** | `image/x-abm3` | 1-bit (B&W) | MQ 47-state adaptive binary arithmetic coder + 2D context | **Slow Line** (e.g., 9600 baud serial; ~39% smaller than ABM) |
| **AB8** | `image/x-ab8` | 2–256 colors | Chunky 8-bit pixels + 5-op byte-aligned LZ/RLE stream | **Slow Color CPU** (e.g., 16 MHz 68030; ~0.4s vs 1.3s GIF) |
| **GIF (GIP)** | `image/gif` | 2–256 colors | Parallel-encoded LZW (default `216n` web-safe or `256d`) | Standard legacy fallback (`t=gif`) |
| **PNG** | `image/png` | Truecolor / Palette | DEFLATE | Fast modern-ish clients (`t=png`) |
| **JPEG** | `image/jpeg` | Truecolor | DCT (quality controlled by `-q`, default `75%`) | Photo-heavy pages on faster CPUs (`t=jpg`) |

---

### Binary Wire Layout: ABM (`image/x-abm`)
Designed for direct byte-copying into 1-bit monochrome video memory (`1` = black, `0` = white, MSB leftmost):

| Offset | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| `0` | 3 bytes | Magic | ASCII `"ABM"` (`0x41 0x42 0x4D`) |
| `3` | 1 byte | Packing | Packing version (`'1'` or `'2'`) |
| `4` | 2 bytes | Width | Big-endian `uint16` image width in pixels |
| `6` | 2 bytes | Height | Big-endian `uint16` slice height in pixels (`actual_rows`) |
| `8` | 1 byte | Depth | `1` (1 bit per pixel) |
| `9` | 1 byte | Flags | Reserved (`0`) |
| `10` | Variable | Payload | Byte-packed scanlines (`ceil(width / 8)` bytes per row) with byte-aligned RLE/row-repeat opcodes |

---

### Binary Wire Layout: ABM3 (`image/x-abm3`)
Uses the same 10-byte header with Packing = `'3'` (`0x33`), followed by an unstuffed **MQ adaptive binary arithmetic bitstream**:
1. **Row-level flags:** Encodes a *same-row* bit (identical to `y - 1`) and a *white-row* bit (all `0`s).
2. **Byte-level flags:** For non-identical rows, encodes a *same-byte* bit per 8-pixel byte (matching the byte directly above at `y - 1`) using a 5-bit neighbor context.
3. **Pixel-level prediction:** For changed bytes, decodes individual pixels using a **14-bit 2D template** (4 preceding pixels on row `y`, 5 pixels on row `y - 1`, and 5 pixels on row `y - 2`).

---

### Binary Wire Layout: AB8 (`image/x-ab8`)
Designed for 8-bit chunky framebuffers (1 byte = 1 palette index):

| Offset | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| `0` | 3 bytes | Magic | ASCII `"AB8"` (`0x41 0x42 0x38`) |
| `3` | 1 byte | Packing | ASCII `'1'` (`0x31`) |
| `4` | 2 bytes | Width | Big-endian `uint16` image width in pixels |
| `6` | 2 bytes | Height | Big-endian `uint16` slice height in pixels (`actual_rows`) |
| `8` | 1 byte | Color Count | `N - 1` (e.g., `255` indicates 256 RGB entries) |
| `9` | `3 * N` bytes | Palette | `N` consecutive `(R, G, B)` byte triplets |
| `9 + 3*N` | Variable | Payload | Byte-oriented LZ/RLE token stream |

**AB8 Decompression Opcodes (5 Fast Byte Operations):**
1. **Literal run:** Copy `L` raw palette-index bytes directly to output.
2. **Byte repeat (`run`):** Repeat the immediately preceding pixel byte `L` times.
3. **Row-above copy (`up`):** Copy `L` bytes from `output[pos - width]`.
4. **Short back-reference:** Copy `L` bytes from `output[pos - offset]` where `offset` is `1..256` (1-byte distance).
5. **Far back-reference:** Copy `L` bytes from `output[pos - offset]` where `offset` is `1..65536` (2-byte big-endian distance).

---

## 5. End-to-End Client Execution Flow

```text
1. STARTUP
   ├── GET /archaic-test?w=W&h=H&c=C  (time download + decode for ABM, ABM3, AB8, GIF)
   ├── GET /archaic-test              (send X-Archaic-Note benchmark result)
   └── Set Accept header weights based on fastest total time

2. LOAD PAGE
   ├── GET /?url=<target>&w=W&h=H&c=C&m=ismap&sl=1
   ├── Parse HTML: img_url, map_url, total_h (<img height="...">), kb_state
   ├── Update native scrollbar range: [0 .. max(0, total_h - win_h)]
   └── GET <img_url>?y=0&h=win_h  ──► Decode header (verify returned height) & blit

3. SCROLL (Local Scrollbar / PageUp / PageDown / Wheel)
   ├── Update scroll_y (clamped to total_h - win_h)
   ├── If strip [scroll_y, scroll_y + win_h) is not cached:
   │     └── GET <img_url>?y=scroll_y&h=win_h ──► Decode & cache rows
   └── Blit visible rows to window

4. CLICK AT (win_x, win_y)
   ├── GET <map_url>?<win_x>,<win_y + scroll_y>
   └── Repeat Step 2 with new HTML response (reset scroll_y = 0)

5. KEYBOARD INPUT
   ├── If kb_state == "none": handle local scroll keys (Space, b, Up, Down, PgUp, PgDn)
   └── If kb_state == "text" or "password":
         ├── POST /keys (k=<char>) & echo character in client status bar
         ├── If key == Return: GET /?Fn=St&w=W&h=H&c=C&sl=1 (immediate refresh)
         └── Else: reset 3s idle timer ──► on expiry: GET /?Fn=St&w=W&h=H&c=C&sl=1
```

---

## 6. Minimal Implementation Checklist
- [ ] **HTTP Client:** HTTP/1.0 or HTTP/1.1 with `GET`, `POST` (`application/x-www-form-urlencoded`), custom `Accept` header, and `X-Archaic-Note` header.
- [ ] **Lightweight HTML Scraper:** Extract `href` from `<a href="/map/...">`, `src` and `height` (`total_h`) from `<img ... ismap>`, and `value` from `name="kb"`.
- [ ] **Image Decoder:** Implement **ABM** (monochrome) and/or **AB8** (8-bit color), reading the 2-byte `height` in every slice header to handle bottom-of-page clamping.
- [ ] **Slice Cache & Scrollbar:** Maintain a row-indexed pixel buffer and clamp `scroll_y` using `total_h`.
- [ ] **Input & Debounce Loop:** Forward clicks with `+ scroll_y` offset, stream keys to `/keys` when `kb != "none"`, and trigger `Fn=St` after 3 seconds of typing inactivity.