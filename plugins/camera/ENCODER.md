# The video encoder

`video-encoder.exe` makes the videos of the [camera](README.md), or [ffmpeg](#using-ffmpeg-instead) if you have it. This page tells what it does, why it's there, how to choose the way a video is made, and what its messages mean.

- [In short](#in-short)
- [Using ffmpeg instead](#using-ffmpeg-instead)
- [Why it's a separate program](#why-its-a-separate-program)
- [What it does on your computer](#what-it-does-on-your-computer)
- [Choosing the encoder](#choosing-the-encoder)
- [H.264 or H.265](#h264-or-h265)
- [Bitrate or quality](#bitrate-or-quality)
- [Requirements and limits](#requirements-and-limits)
- [Messages](#messages)
- [For developers](#for-developers)

## In short

- A second of 2560x1440 video at 60 FPS is about 900 megabytes of pictures. An encoder makes that small enough for a file.
- `video-encoder.exe` is a small part of this plugin, and its code is in this folder. It isn't a program from someone else.
- It doesn't have an encoder of its own. It asks Windows for one: the encoder of your graphics card, such as NVENC, or the one that comes with Windows.
- It runs only while you record, has no window, and closes by itself.
- It doesn't use the internet, and it installs nothing.

## Using ffmpeg instead

[ffmpeg](https://ffmpeg.org) is a well-known free program for videos. The plugin uses it if you put `ffmpeg.exe` in the folder of the camera, next to `plugin.dll`:

1. Download **ffmpeg-release-essentials.zip** from [gyan.dev](https://www.gyan.dev/ffmpeg/builds/), which the page of ffmpeg links to for Windows.
2. Open it, and copy only `ffmpeg.exe` from the folder `bin` to `bxt_plugins/camera`.
3. Record as always. The console shows "made by ffmpeg with NVIDIA NVENC" or another encoder.

`bxt_camera_record_ffmpeg 0` goes back to `video-encoder.exe`, for example to compare them. If you use ffmpeg, you can delete `video-encoder.exe`.

| | `video-encoder.exe` | `ffmpeg.exe` |
| --- | --- | --- |
| Size | 0.2 MB, a part of the download | About 100 MB, downloaded by you |
| Who made it | This plugin | The ffmpeg project, and gyan.dev built it |
| Known to antivirus programs | No, so they can warn about it | Usually |
| Graphics cards | The encoders in Windows | NVENC of NVIDIA, AMF of AMD and Quick Sync of Intel, without Windows in between |
| Processor | The encoder of Windows | x264 and x265, which look better at the same size |
| Drivers | Older ones work too | A new version of ffmpeg can need a new driver, and the console tells which one |

All settings on this page work with both. The same number for the quality doesn't look exactly the same. With ffmpeg, `100` is hardly different from the game and makes very big files, and `70` to `80` is a good start.

ffmpeg gets the pictures and the sound from the plugin, writes only the video, and closes when you stop. If the game crashes, it still finishes the video. It has its own license, the GPL, so it isn't in the download of the plugin.

The rest of this page is about `video-encoder.exe`, except for the settings.

## Why it's a separate program

The game is a 32-bit program, which can only use a few gigabytes of memory and already needs a part of it. The encoder of Windows needs hundreds of megabytes for a big picture. When it ran inside the game, recording at 2560x1440 failed. As its own program, it has its own memory, and a problem in it doesn't crash the game.

It's also a 64-bit program, because the encoders of graphics cards are not always there for 32-bit programs.

## What it does on your computer

1. `bxt_camera_record` starts it, with the name of the video and your settings.
2. It chooses an encoder. Before it uses a graphics card, it makes a video of 10 grey pictures to check that the graphics card really works. That file is called `<name>.test.mp4`, and it's deleted right after.
3. The game sends it the camera's pictures and sound, and it writes them to the video in the `videos` folder.
4. When you stop, it finishes the file and closes. It also does that if the game closes or crashes, so the video isn't lost.

| | |
| --- | --- |
| Reads | Only the pictures and the sound that the plugin sends to it. It doesn't use your screen, your microphone or your other files. |
| Writes | Only the video, and the short test video before it. |
| Internet | Not used. |
| Settings of Windows | Not changed. |
| Administrator rights | Not needed. |
| Other programs | It starts none. It loads Media Foundation, which is a part of Windows, and that loads the encoder of Windows or of your graphics driver. |

The program isn't signed with a certificate, so Windows or an antivirus program may ask about it. You can delete it if you don't want it. Then the encoder runs inside the game like before, and big videos can fail.

### Checking it yourself

- The code of the program is in [`encoder_main.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/encoder_main.cpp) and [`mp4.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/mp4.cpp), which are about 550 lines.
- GitHub builds the downloads from the code. Every run on the [Actions](https://github.com/AmRazzie/BXT-Plugins/actions) page shows which version of the code it used, and everything that happened.
- You can [build it](#for-developers) and use your own.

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

**Which one was used?** The console shows it when a recording starts:

```
The video is 2560x1440, H.264, made by NVIDIA H.264 Encoder MFT.
The video is 2560x1440, H.265, made by NVIDIA HEVC Encoder MFT.
The video is 1920x1080, H.264, made by the processor.
```

If `auto` had to use the processor, it also says why.

**Is this the real NVENC?** Yes. NVENC is the part of an NVIDIA graphics card that makes videos. NVIDIA's driver adds it to Windows as an encoder with the names above, and the plugin uses that one. There's nothing else to install, but a new driver can help if it doesn't work.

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
- **Quality:** With `bxt_camera_record_quality` from `1` to `100`, every scene looks about the same, and the file gets as big as it needs to. `bxt_camera_record_bitrate` isn't used then. The same number doesn't look exactly the same with every encoder.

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

## Requirements and limits

- Windows with Media Foundation. It's a part of Windows, but the N versions need the [Media Feature Pack](https://support.microsoft.com/windows/media-feature-pack-for-windows-n-8622b390-4ce6-43c9-9b42-549e5328e407).
- On a 32-bit Windows, `video-encoder.exe` can't start, and the encoder runs inside the game. Big videos can fail there.
- The biggest size of a video depends on the encoder. `bxt_camera_record_height` makes it smaller if yours can't make a video of the game's window.
- The sound is always AAC with 192 kilobits in a second.
- The width and height of a video are always even numbers, so a video can be one pixel smaller than the window.
- Colors are normal 8-bit SDR colors, like in most videos.

## Messages

The console shows these after "The recording stopped because", or after the name of the encoder.

| Message | What it means |
| --- | --- |
| "Windows has no H.264 encoder for the graphics card" | The graphics card is too old, or its driver isn't installed. Update the driver, or use `auto` or `cpu`. |
| "Windows has no H.264 encoder for an NVIDIA graphics card, only ..." | You use `nvenc`, but the only encoder is from another graphics card. Use `gpu` or `auto`. |
| "... doesn't work: ..." | The encoder is there, but the test video failed. Update the driver, or try a smaller `bxt_camera_record_height`. |
| "maybe it has no H.265 encoder" | Neither the graphics card nor Windows can make H.265. Use `h264`. |
| "the encoder doesn't answer" | The graphics driver didn't answer for 10 seconds. Use `cpu`. |
| "there isn't enough memory for a video of this size" | Use a smaller `bxt_camera_record_height`. |
| "the disk is full" | Make some room, and record again. |
| "Windows doesn't have Media Foundation" | Install the Media Feature Pack. |
| "video-encoder.exe closed" | It crashed, or another program stopped it, such as an antivirus program. |
| "Windows error 5 at starting video-encoder.exe" | Windows or an antivirus program doesn't allow it. |
| "video-encoder.exe is from another version of the plugin" | Copy the whole folder of the plugin again. |

With ffmpeg, the messages are its own ones, such as "The minimum required Nvidia driver for nvenc is ...". Then update the driver, or use an older version of ffmpeg.

Other messages have a number such as `0x80070003`, which is an error of Windows, and the step that failed. Send the whole line when you report a problem.

## For developers

[How the camera works](TECHNICAL.md#recording-pictures) explains where the pictures and the sound come from.

| File | What's in it |
| --- | --- |
| [`encoder_main.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/encoder_main.cpp) | The program. It reads the messages from the game and gives them to the encoder. |
| [`mp4.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/mp4.cpp) | Chooses the encoder and writes the MP4 file, with the sink writer of Media Foundation. |
| [`encoder_pipe.hpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/encoder_pipe.hpp) | The messages between the plugin and the program. |
| [`encoder_process.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/encoder_process.cpp) | The plugin's side, which starts the program and sends the messages. |
| [`process.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/process.cpp) | Starts a program with pipes to it. |
| [`ffmpeg.cpp`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/video/ffmpeg.cpp) | Starts `ffmpeg.exe`, and sends it the pictures and the sound. |
| [`encoder/CMakeLists.txt`](https://github.com/AmRazzie/BXT-Plugins/blob/main/plugins/camera/encoder/CMakeLists.txt) | Builds the program, because it's 64-bit and the plugin is 32-bit. |

The plugin starts the program like this, where the encoder is `0` for `auto`, `1` for `gpu`, `2` for `nvenc` and `3` for `cpu`:

```
video-encoder.exe <path> <width> <height> <fps> <bits in a second> <sound rate> <encoder> <H.265> <quality>
```

It then writes messages to the program's standard input. Each has three 32-bit numbers, the type, the count and the size, and then as many bytes as the size:

| Type | Bytes |
| --- | --- |
| `0` | A picture in NV12 with BT.709 colors, which stays for as many frames as the count. |
| `1` | Sound with 16-bit samples for the left and the right side. |
| `2` | Nothing. The video is complete. Closing the input does the same. |

The program answers on its standard output with `ok` and the name of the encoder when it's ready, and with `ok` when the file is finished. Any other line is an error, and then it closes.

ffmpeg gets everything through its standard input too, but as a Matroska video that isn't compressed. That format can be written without knowing how long the video gets, and it has pictures and sound in one stream. With one pipe for the pictures and another one for the sound, ffmpeg can wait for more sound while the plugin waits for ffmpeg to take a picture, and then nothing goes on. Before a graphics card is used, ffmpeg has to encode 10 grey pictures without making a file.

`cmake -B build -A Win32` and `cmake --build build --config Release` in the main folder build the plugin and the program into `build/bxt_plugins/camera`. The tests make real videos and read them back, also with ffmpeg if the variable `BXT_FFMPEG` has the path of `ffmpeg.exe`, but only with the processor, because the computers of GitHub don't have a graphics card.
