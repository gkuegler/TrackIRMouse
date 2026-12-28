# TrackIRMouse

This program controls the mouse using pitch and yaw data from the Natural Point TrackIR5.
Rotational coordinates are mapped to the Windows virtual desktop in an absolute fashion, so the mouse always moves to where the user is looking.

[Python Version](https://github.com/georgekuegler/TrackIR5PyMouse)

# How It Works:
The user picks comfortable pitch and yaw boundaries for each active monitor.
The program poles Windows for the virtual desktop coordinates of each monitor and does some translation (see the section on the virtual desktop if you're interested).
The rotational boundaries are mapped to each monitor's window in the virtual desktop.
Every loop iteration, a simple linear interpolation between monitor edges determines the mouse position.

![monitor diagram](https://github.com/georgekuegler/TrackIRMouse/blob/master/docs/Windows%20Desktop%20Diagram-Model.png)

# Alternate Mouse Mode Hotkey
In Settings, enable the alternate mouse mode hotkey and choose a key (F1-F24, A-Z, 0-9, Space, numpad digits and operators, or US keyboard punctuation), optionally with Ctrl, Alt, Shift, and/or Win. For shifted symbols such as `+` or `!`, select the underlying key and check Shift. Punctuation labels assume a US keyboard layout. Numpad Enter cannot be distinguished from the main Enter key by Windows global hotkeys. The default is F18. Changes take effect immediately; use **Okay & Save** to retain them after restarting. Windows may reserve a key or another application may already use it, in which case choose another combination.

# Settings File Compatibility
The settings JSON contains an integer `schema_version`. Version 1 is the current format, where padding and rotation rectangles use named `left`, `right`, `top`, and `bottom` fields. Unversioned settings using the former four-element rectangle arrays are recognized as version 0 and migrated to version 1 when loaded. Unversioned files already using named fields are treated as version 1 and tagged on first load. Before either automatic upgrade is written, the original file is preserved as `settings.json.bak` (or the next available `.bak.N` name). Writes use a temporary file and an atomic replacement; malformed settings, invalid profile data, and unsupported future schema versions are rejected without replacing the original file.

# Notes On Similar Software:

FreePIE is an excellent tool that I started with. It is the first piece of software I used to get going quickly.
Unfortunately, it does not support the Win32 call, 'SendInput'. This is necessary for any pen enabled applications and some UWP applications to register drawing. These applications use the Windows messaging system to get updates about mouse movement within the application window. I believe the common FreePIE function for moving the mouse, SetCursorPosition, does not cause the appropriate Windows messages is to be sent to the target program. Thus I can't markups PDFs with some programs.

# The Virtual Screen
...TODO explain Microsoft's quirky virtual desktop and the need to translate coordinates...
Link: (https://docs.microsoft.com/en-us/windows/win32/gdi/the-virtual-screen)

# Building from Source
Note that WxWidgets is the only external library not included in this source tree.
I am using Visual Studio 2022.
Language Standard: at least C++20

**Required 3rd Party Libraries:**
- WxWidgets 3.2.2 (must get & build binaries for static linking)
- spdlog 1.9.2 (included in folder '/3rd-party/' as header only library)
- toml11 (included in folder '/3rd-party/' as header only library)

Python 3 & py launcher located on path (only for 'DebugAndLaunch' build step)

## Building WxWidgets
See (https://github.com/wxWidgets/wxWidgets).

Windows specific install instructions (https://github.com/wxWidgets/wxWidgets/blob/master/docs/msw/install.md).

I made an environment variable called 'WXWIN' that specifies the location of the wxWidgets project folder.
I use this variable to specify additional include & library directories to bring in wxWidgets.