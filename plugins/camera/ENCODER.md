# Making videos

This page is about the videos of the [camera](README.md): the program that makes them, the way they are made, and what the messages mean. What the videos show and which sounds they have is [on the page for cameras](CAMERAS.md#recording-videos).

- [Getting ffmpeg](#getting-ffmpeg)
- [Without ffmpeg](#without-ffmpeg)
- [What it does on your computer](#what-it-does-on-your-computer)
- [Choosing the encoder](#choosing-the-encoder)
- [H.264 or H.265](#h264-or-h265)
- [Bitrate or quality](#bitrate-or-quality)
- [Two videos at once](#two-videos-at-once)
- [Requirements and limits](#requirements-and-limits)
- [Messages](#messages)
- [For developers](#for-developers)

A second of 2560x1440 video at 60 FPS is about 900 megabytes of pictures. An encoder makes that small enough for a file.

## Getting ffmpeg

[ffmpeg](https://ffmpeg.org) is a well-known free program for videos. The plugin uses it if you put `ffmpeg.exe` in the folder of the camera, next to `plugin.dll`:

1. Download **ffmpeg-release-essentials.zip** from [gyan.dev](https://www.gyan.dev/ffmpeg/builds/), which the page of ffmpeg links to for Windows.
2. Open it, and copy only `ffmpeg.exe` from the folder `bin` to `bxt_plugins/camera`.
3. Record as always. The console shows "made by ffmpeg with NVIDIA NVENC" or another encoder.

`bxt_camera_ffmpeg` opens that page. If `ffmpeg.exe` is missing when you record, the plugin asks if you want it.

It has its own license, the GPL, and about 100 MB, so it isn't in the download of the plugin.

## Without ffmpeg

Without `ffmpeg.exe`, or with `bxt_camera_record_ffmpeg 0`, the encoder of Windows makes the videos inside the game. It works without another download, but it's better for small videos: the game is a 32-bit program, which can only use a few gigabytes of memory, and the encoder needs hundreds of megabytes for a big picture. If a video fails, get ffmpeg or use a smaller `bxt_camera_record_height`. If the game crashes, the video can't be played.

Versions before 2.37 had a program for this, `video-encoder.exe`. You can delete it.

## What it does on your computer

`bxt_camera_record` starts `ffmpeg.exe`, without a window. Before it uses a graphics card, ffmpeg has to make 10 grey pictures without a file, to check that the graphics card really works. The game then sends it the pictures and the sound, and ffmpeg writes them to the video in the `videos` folder. With [two videos](#two-videos-at-once), it runs two times. The plugin writes WAV files itself. When you stop, or if the game closes or crashes, it finishes the file and closes.

ffmpeg only gets the pictures of the game and the sounds that the plugin mixes for the video. The plugin doesn't record anything outside of the game's window, and it doesn't use your microphone, your other files or the internet for videos.

## Choosing the encoder

`bxt_camera_record_encoder` chooses what makes the video:

| Value | What it uses |
| --- | --- |
| `auto` | An NVIDIA graphics card if there is one, then another graphics card, and then the processor. This is the default. |
| `nvenc` | Only an NVIDIA graphics card. |
| `gpu` | Any graphics card: NVENC of NVIDIA, or the encoders of AMD and Intel. |
| `cpu` | Only the processor. |

With `nvenc` and `gpu`, there's no video if the graphics card can't make it, and the console tells why. With `auto`, the processor makes it instead.

NVENC has been tested in the game. The encoders of AMD and Intel should work the same way, but nobody has tested them yet.

**What's the difference?** A graphics card has a separate part for making videos, so it's fast and the game hardly gets slower. The processor works with every graphics card, but it has to do this next to the game, so big videos at a high FPS can make the game slower.

**Which one was used?** The console shows it when a recording starts, for example:

```
The video is 2560x1440, H.265, made by ffmpeg with NVIDIA NVENC.
```

If `auto` had to use the processor, it also says why.

**What's NVENC?** It's the part of an NVIDIA graphics card that makes videos. AMD calls it AMF, and Intel calls it Quick Sync.

## H.264 or H.265

`bxt_camera_record_codec` chooses the format of the video:

| | `h264` | `h265` |
| --- | --- | --- |
| Also called | AVC | HEVC |
| Plays in | Nearly every program, browser and phone | Many programs. Windows may need the HEVC Video Extensions from the Microsoft Store. VLC doesn't need anything. |
| Looks at the same size | Good | Better |
| NVIDIA graphics cards | All that have NVENC | Newer ones, see [NVIDIA's list](https://developer.nvidia.com/video-encode-and-decode-gpu-support-matrix-new) |
| With the processor | Works | Only if Windows has an encoder for it |

Use `h264` if you are not sure, or if you want to share the video.

**Which one does a video have?** The console shows it when you record. For an old video, open it in VLC and press Ctrl+J. The codec is `H264` or `HEVC`.

## Bitrate or quality

There are two ways to choose how good a video looks:

- **Bitrate:** With `bxt_camera_record_quality 0`, every second gets about the same amount of data, so you know how big the file will be. Fast scenes look worse than quiet ones.
- **Quality:** With `bxt_camera_record_quality` from `1` to `100`, every scene looks about the same, and the file gets as big as it needs to. `bxt_camera_record_bitrate` isn't used then. The same number doesn't look exactly the same with every encoder. With ffmpeg, `100` is hardly different from the game and makes very big files, and `70` to `80` is a good start.

| `bxt_camera_record_bitrate` | One minute | Ten minutes |
| --- | --- | --- |
| `10` | 75 MB | 750 MB |
| `20` (default) | 150 MB | 1.5 GB |
| `50` | 375 MB | 3.8 GB |
| `100` | 750 MB | 7.5 GB |

Some examples:

```
// For sharing.
bxt_camera_record_codec h264
bxt_camera_record_height 1080
bxt_camera_record_bitrate 12

// For editing later.
bxt_camera_record_quality 80

// For a slow computer.
bxt_camera_record_height 720
bxt_camera_record_fps 30
```

## Two videos at once

With **Both, in two videos** in the options, or `bxt_camera_record_view 2`, the camera and the main view each get their own video. Both have the settings on this page.

- Each video has its own encoder, so the graphics card or the processor has twice the work, and the files need twice the space.
- Some graphics cards or drivers only allow a few videos at the same time. If another program is recording too, that counts as well.
- Without ffmpeg, both encoders have to fit into the game's memory. That can fail for big videos, so get ffmpeg for this.

## Requirements and limits

- A new version of ffmpeg can need a new driver of the graphics card, and the console tells which one.
- The biggest size of a video depends on the encoder. `bxt_camera_record_height` makes it smaller if yours can't make a video of the game's window.
- The sound in a video is always AAC with 192 kilobits in a second. A [WAV file](CAMERAS.md#what-videos-have) next to it isn't compressed, with 44100 samples in a second, 16 bits and two sides. That's about 10 MB in a minute.
- The width and height of a video are always even numbers, so a video can be one pixel smaller than the window.
- Colors are normal 8-bit SDR colors, like in most videos.
- Without ffmpeg, Windows needs Media Foundation. It's a part of Windows, but the N versions need the [Media Feature Pack](https://support.microsoft.com/windows/media-feature-pack-for-windows-n-8622b390-4ce6-43c9-9b42-549e5328e407).

## Messages

The console shows these after "The recording stopped because", or after the name of the encoder.

| Message | What it means |
| --- | --- |
| "The minimum required Nvidia driver for nvenc is ..." | Update the driver, or use an older version of ffmpeg. |
| "Windows error 5 at starting ffmpeg.exe" | Windows or an antivirus program doesn't allow it. |
| "the size of the game's window changed" | A video can't change its size, so start a new one. |
| "the file for the sound couldn't be written" | The disk is full, or something doesn't allow writing to the `videos` folder. |
| "the disk is full", or "No space left on device" | Make some room, and record again. |

Other messages of ffmpeg are its own ones. These are for videos without ffmpeg:

| Message | What it means |
| --- | --- |
| "there isn't enough memory for a video of this size without ffmpeg.exe" | Get ffmpeg, or use a smaller `bxt_camera_record_height`. |
| "Windows has no H.264 encoder for the graphics card" | The graphics card is too old, or its driver isn't installed. Update the driver, or use `auto` or `cpu`. |
| "Windows has no H.264 encoder for an NVIDIA graphics card, only ..." | You use `nvenc`, but the only encoder is from another graphics card. Use `gpu` or `auto`. |
| "... doesn't work: ..." | The encoder is there, but the test video failed. Update the driver, or try a smaller `bxt_camera_record_height`. |
| "maybe it has no H.265 encoder" | Neither the graphics card nor Windows can make H.265. Use `h264`. |
| "the encoder doesn't answer" | The graphics driver didn't answer for 10 seconds. Use `cpu`. |
| "Windows doesn't have Media Foundation" | Install the Media Feature Pack. |

Messages with a number such as `0x80070003` have an error of Windows, and the step that failed. Send the whole line when you report a problem.

## For developers

[How the camera works](TECHNICAL.md#recording-pictures) explains where the pictures and the sound come from.

| File | What's in it |
| --- | --- |
| [`ffmpeg.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/ffmpeg.cpp) | Starts `ffmpeg.exe`, and sends it the pictures and the sound. |
| [`process.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/process.cpp) | Starts a program with pipes to it. |
| [`mp4.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/mp4.cpp) | The encoder of Windows, with the sink writer of Media Foundation. |

ffmpeg gets everything through its standard input, as a Matroska video that isn't compressed. That format can be written without knowing how long the video gets, and it has pictures and sound in one stream. With one pipe for the pictures and another one for the sound, ffmpeg can wait for more sound while the plugin waits for ffmpeg to take a picture, and then nothing goes on.

The tests make real videos and read them back, also with ffmpeg if the variable `BXT_FFMPEG` has the path of `ffmpeg.exe`, but only with the processor, because the computers of GitHub don't have a graphics card.
