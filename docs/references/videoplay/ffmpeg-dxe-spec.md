# Spec: FFmpeg as On-Demand DXE Video Decoder for DOS Finder

**Project**: dutchtux3000/dos-finder (DJGPP 32-bit DPMI graphical file manager)  
**Goal**: Add video playback for 1990s / early-2000s formats by loading a minimal FFmpeg as a DXE module only when a video is opened.  
**Status**: Pictures and MP3 are already being split into separate DXEs. Apply the same pattern to video.

---

## 1. Background & Constraints

- DOS Finder is a 32-bit DJGPP program (CWSDPMI). Base executable must stay lean.
- Existing pattern: image and MP3 decoders are built as DXE modules and loaded on demand.
- Target formats (priority order):
  1. MPEG-1 (`.mpg`, `.mpeg`, VideoCD `.dat`)
  2. AVI with Cinepak (`CVID`), Microsoft Video 1 (`CRAM`/`MSVC`), Microsoft RLE, MJPEG, Indeo 3 (`IV31`/`IV32`)
  3. Early MPEG-4 / DivX-style (MPEG-4 Part 2)
  4. QuickTime `.mov` with Cinepak (nice-to-have)
- Memory: Prefer systems with ≥32–64 MB. Keep runtime footprint as low as practical.
- Do **not** ship a full `ffmpeg.exe`. Link only the libraries needed for decoding into a DXE.

---

## 2. High-Level Architecture

```
FINDUI.EXE (main)
    │
    ├── existing picture DXE(s)
    ├── existing MP3 DXE
    └── video.dxe          ← loaded on first video open
            │
            └── thin C API (exported)
                    │
                    └── minimal libavformat + libavcodec + libavutil
                        (optional: libswscale)
```

- Main program detects video by extension or magic, then `dlopen`s `VIDEO.DXE`.
- All FFmpeg interaction goes through a small, stable exported API defined in this spec.
- Unresolved libc symbols (`malloc`, `free`, file I/O, etc.) are resolved from the main executable at load time.

---

## 3. Minimal FFmpeg Build Configuration

Cross-compile with the same DJGPP toolchain already used by the project (gcc 12.2.0 recommended).

Suggested configure (adjust exact version / flags as needed):

```bash
./configure \
  --enable-cross-compile \
  --target-os=ms-dos \
  --arch=i386 \
  --cpu=i586 \
  --disable-everything \
  --disable-programs \
  --disable-network \
  --disable-doc \
  --disable-debug \
  --disable-avdevice \
  --disable-avfilter \
  --disable-swresample \
  --enable-avcodec \
  --enable-avformat \
  --enable-avutil \
  --enable-protocol=file \
  --enable-demuxer=avi,mpeg,mpegps,mov \
  --enable-decoder=mpeg1video,mpeg2video,cinepak,msvideo1,msrle,mjpeg,indeo3,mpeg4 \
  --enable-parser=mpegvideo,mpeg4video
  # Optional later: --enable-swscale   (adds size; only if YUV→RGB is required)
```

**Notes**:
- Start without `libswscale`. Prefer handling palette / simple color conversion in the wrapper or main program where possible.
- Disable all encoders, muxers, filters, and hardware acceleration.
- After the first successful build, measure the size of the resulting libraries and trim further if needed.

---

## 4. DXE Packaging

Use modern `dxe3gen` (supports unresolved symbols and import libraries).

### Recommended approach
1. Build the minimal FFmpeg libraries (static).
2. Create a thin wrapper (`video_wrapper.c`) that:
   - Includes the FFmpeg headers
   - Exports only the functions listed in section 5
   - Provides an init function that receives pointers to needed libc routines from the main program (or relies on import-library resolution)
3. Generate the DXE:

```bash
dxe3gen -o video.dxe \
  -U \
  -E video_ \
  video_wrapper.o \
  libavformat.a libavcodec.a libavutil.a \
  -lc -lgcc
# Add -Y import.a or explicit export table as required by the existing DXE loader
```

### Symbol resolution
- Export only symbols that start with `video_` (or a single `video_api` structure).
- Resolve `malloc`/`free`/`realloc`/`fopen`/`fread`/`fclose`/`seek` etc. from the main executable.
- Follow the same pattern already used for the picture and MP3 DXEs.

---

## 5. Exported API (stable contract)

All functions are prefixed `video_`. Return 0 on success, negative on error.  
Use opaque handles.

```c
/* video_api.h — include this in both main program and DXE */

typedef struct video_ctx video_ctx;

typedef struct {
    int width;
    int height;
    double fps;
    double duration;          /* seconds, 0 if unknown */
    int has_audio;            /* 1 if audio stream present */
} video_info;

/* Lifecycle */
video_ctx *video_open(const char *filename);
void       video_close(video_ctx *ctx);

/* Info */
int        video_get_info(video_ctx *ctx, video_info *info);

/* Decoding */
/* Returns 1 if a frame was produced, 0 on EOF, <0 on error.
   frame_rgb: caller-provided buffer, width*height*3 (or *4) bytes, RGB24/RGB32.
   pts: presentation timestamp in seconds (optional). */
int        video_decode_frame(video_ctx *ctx,
                              unsigned char *frame_rgb,
                              int stride,
                              double *pts);

/* Seeking (optional for v1) */
int        video_seek(video_ctx *ctx, double seconds);

/* Audio (optional for v1 — can be added later)
   Returns number of samples written, or <0 on error.
   samples: interleaved S16 or float, depending on agreed format. */
int        video_decode_audio(video_ctx *ctx,
                              void *samples,
                              int max_samples);
```

**Versioning**: Start with a simple integer `video_api_version()` that returns 1. Increment when the struct or semantics change.

---

## 6. Integration Points in DOS Finder

1. **Detection**  
   On open of `.mpg`, `.mpeg`, `.dat`, `.avi`, `.mov` (and later others), attempt to load `VIDEO.DXE` if not already loaded.

2. **Loading**  
   Reuse the existing DXE loader used for pictures/MP3.  
   Call the init/export-table setup if required by the current DXE infrastructure.

3. **Playback loop** (high level)  
   - `video_open`  
   - `video_get_info` → set up window / scaler / palette  
   - Loop:  
     - `video_decode_frame` into a buffer  
     - Blit / scale into the picture-viewer surface (reuse existing graphics path)  
     - If audio is implemented, feed samples to the existing audio mixer / MP3 path  
   - `video_close` on stop or window close

4. **Memory**  
   - Prefer streaming (do not load the whole file).  
   - Keep only 1–2 frame buffers.  
   - Unload the DXE when the last video window is closed (if the loader supports it).

5. **Error handling**  
   - If DXE fails to load or `video_open` fails, fall back to “unsupported format” message.  
   - Log failures when `/log` is active.

---

## 7. Build & Test Checklist

- [ ] Cross-compile minimal FFmpeg with the flags above.
- [ ] Create `video_wrapper.c` that implements the API and links against the FFmpeg libs.
- [ ] Generate `VIDEO.DXE` with `dxe3gen`.
- [ ] Add a small test program (or temporary code in Finder) that loads the DXE and decodes a known MPEG-1 and a Cinepak AVI to raw frames.
- [ ] Measure:
  - Size of `VIDEO.DXE`
  - Peak memory while decoding 320×240 and 640×480
- [ ] Integrate into the picture/audio viewer path.
- [ ] Test on DOSBox-Staging and (if possible) real hardware / FreeDOS.

---

## 8. Known Pitfalls & Mitigations

| Pitfall                          | Mitigation |
|----------------------------------|------------|
| DXE cannot easily call libc that has static state | Resolve via import library or explicit export table from main program (same pattern as existing DXEs). |
| Large binary size                | Strict `--disable-everything` + only the listed demuxers/decoders. Measure and cut more if needed. |
| High RAM use on complex codecs   | Start with MPEG-1 + Cinepak + MJPEG. Add Indeo/MPEG-4 later. Limit max resolution if necessary. |
| Color conversion cost            | Do simple YUV→RGB or palette handling in the wrapper; avoid full `libswscale` initially. |
| A/V sync                         | For v1, video-only is acceptable. Add audio in a later iteration using the existing mixer. |
| Seeking                          | Optional for first version. MPEG-1 seeking is relatively easy; AVI less so. |

---

## 9. Out of Scope for First Version

- Encoding
- Full `libswscale` / complex filters
- Hardware acceleration
- Subtitles
- Network streaming
- Very new codecs (H.264, HEVC, AV1, etc.)

---

## 10. References

- Project: https://github.com/dutchtux3000/dos-finder
- DJGPP DXE docs: https://www.delorie.com/djgpp/doc/utils/utils_19.html
- Existing DJGPP FFmpeg ports (for reference only): SourceForge `djgpp-ffmpg-6.1.x`, older RayeR builds
- FFmpeg configure options: `./configure --help`

---

**Deliverable**: A working `VIDEO.DXE` that exports the API above, plus the minimal integration so that opening a supported video file in DOS Finder plays it using the existing graphics and (later) audio paths.
