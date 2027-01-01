#!/bin/sh
# Pinned, LGPL-only static libraries for the Linux and DOS decoder probes.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
platform=${1:-linux}
profile=${2:-video}
set -- $(awk '$1 == "ffmpeg" { print $2, $3, $4, $5 }' "$ROOT/scripts/pins.txt")
"$ROOT/scripts/fetch.sh" "$ROOT/third_party/dist/ffmpeg-5.1.4.tar.xz" "$@"
if [ ! -f "$ROOT/third_party/ffmpeg-5.1.4/configure" ]; then
    tar -xJf "$ROOT/third_party/dist/ffmpeg-5.1.4.tar.xz" -C "$ROOT/third_party"
fi
case "$platform" in
    linux)
        output=$ROOT/build/video-probe/ffmpeg
        set -- --cc="${CC:-cc}"
        ;;
    dos)
        output=$ROOT/build/video-probe/dos/ffmpeg
        prefix=$ROOT/tools/djgpp/bin/i586-pc-msdosdjgpp-
        test "$("${prefix}gcc" -dumpversion)" = 12.2.0
        set -- --enable-cross-compile --target-os=ms-dos --arch=i386 --cpu=i586 \
            --cross-prefix="$prefix" --disable-asm --enable-small \
            --extra-cflags="-std=gnu11 -ffunction-sections -fdata-sections"
        ;;
    *) exit 2 ;;
esac
set -- "$@" \
    --disable-autodetect --disable-everything \
    --disable-programs --disable-network --disable-doc --disable-debug \
    --disable-avdevice --disable-avfilter --disable-swresample --disable-swscale \
    --disable-postproc --disable-pthreads --disable-w32threads \
    --disable-os2threads --disable-x86asm --disable-shared --enable-static \
    --disable-gpl --disable-nonfree --disable-version3 \
    --enable-avcodec --enable-avformat --enable-avutil --enable-protocol=file
case "$profile" in
    video)
        set -- "$@" --enable-demuxer=avi,mpegps,mpegvideo,mov,flic \
            --enable-decoder=mpeg1video,mpeg2video,cinepak,msvideo1,msrle,mjpeg,indeo3,mpeg4,flic,mp2,mp3,pcm_s16le,pcm_u8 \
            --enable-parser=mpegvideo,mpeg4video,mpegaudio
        ;;
    audio)
        output=$output-audio
        set -- "$@" --enable-demuxer=avi,mpegps \
            --enable-decoder=mp2,mp3,pcm_s16le,pcm_u8 --enable-parser=mpegaudio
        ;;
    *) exit 2 ;;
esac
mkdir -p "$output"
cd "$output"
"$ROOT/third_party/ffmpeg-5.1.4/configure" "$@" \
    > configure.log 2>&1 || { cat configure.log; exit 1; }
if [ "$platform" = dos ]; then
    # avpriv_open already passes O_NOINHERIT. DJGPP's redundant F_SETFD
    # fallback writes directly to the DOS system file table. Under Staging
    # this can instead change the INT 15h vector during avformat_open_input.
    sed -i 's/^#define HAVE_FCNTL 1$/#define HAVE_FCNTL 0/' config.h
    grep -qx '#define HAVE_FCNTL 0' config.h
fi
make -j"${VIDEO_JOBS:-2}" > build.log 2>&1 || { tail -60 build.log; exit 1; }
touch .ready
