# AntTweakBarC99

> This README is a short overview: what the library is, what is new, and how
> to build it. The full documentation - a getting-started guide, integration
> guides, a widget gallery, API and parameter references and the library's
> internals - is in the **[AntTweakBarC99 Wiki](https://github.com/n-s-kiselev/AntTweakBarC99/wiki)**.

AntTweakBarC99 is a C99 library that adds a lightweight, cross-platform GUI
to OpenGL applications, with four selectable, fully vendored windowing/event
backends: [GLFW3](https://www.glfw.org/), [SDL3](https://www.libsdl.org/),
[SFML3](https://www.sfml-dev.org/) and [raylib](https://www.raylib.com/). A
fresh clone needs none of them installed on your system - all four are
vendored and built from source automatically (see "How to build" below).

This version of the library is a C99 rewrite of[AntTweakBar](https://anttweakbar.sourceforge.io/doc) (**ATB**), the original C/C++ library and legacy [GLFW2](https://github.com/glfw/glfw-legacy), [SDL2](https://wiki.libsdl.org/SDL2/FrontPage), [SFML](https://www.sfml-dev.org/) by [Philippe Decaudin](https://phildec.users.sourceforge.net/).

<img src="images/advanced-c99-glfw.png" width="640" alt="The Advanced_c99_main_glfw example: Main, tabbed Lights and Graph bars with an open RotoSlider, an XY plot, a color picker and the help bar, over a 3D scene">

*The `Advanced_c99_main_glfw` example. Every widget is described, with screenshots,
in the [Widget Gallery](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Widget-Gallery-and-RotoSlider).*

**Key features compared to legacy ATB:**

- **Clipboard support via a callback** — a new `TwSetClipboardCallback()`
  API (mirroring `TwSetCursorCallback()` below) lets the application route
  clipboard access through its own toolkit instead of AntTweakBar reaching
  into the system clipboard natively; every example wires it up to its own
  backend's clipboard API (GLFW3's `glfwGetClipboardString`/
  `glfwSetClipboardString`, SDL3's `SDL_GetClipboardText`/
  `SDL_SetClipboardText`, or SFML3's `sf::Clipboard::getString`/`setString`).
- **Custom cursors via a callback** — a new `TwSetCursorCallback()` API
  routes cursor changes through the application's own toolkit
  (`glfwSetCursor()`/`glfwCreateCursor()`, `SDL_SetCursor()`/
  `SDL_CreateColorCursor()`, or `sf::WindowBase::setMouseCursor()`/
  `sf::Cursor::createFromPixels()`) instead of AntTweakBar setting the
  system cursor natively.
- **OpenGL Core Profile renderer** (`TW_OPENGL_CORE`) — works with modern
  OpenGL 3.3/4.1 contexts, not just the legacy compatibility profile.
- **New widget layout parameters** — all set the usual way, via
  `TwDefine`/`TwAddVar*`'s definition string (e.g. `" align_right=true "`):
  - `align_left`/`align_right` — left- or right-align a widget's own label
    within the label column; mutually exclusive, left-aligned by default,
    and each truncates an oversized label with an ellipsis on the side away
    from the kept text.
  - `full_width` — a widget spans the whole label+value width, with no
    separate label column; useful for buttons, separators, and wrapped
    multiline text.
  - `valuealign=default|left|center|right` — place a value's text in the
    value column; by default enum lists are centred and everything else
    stays left.
  - Bar parameters `labelalign=left|right` and `valuealign` set the
    alignment of every variable in a bar at once.

  See [Layout parameters in detail](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Variable-Parameters-Reference#layout-parameters-in-detail).
- **Edge snapping** — with `TwDefine(" GLOBAL snapdistance=12 ")` a bar
  being dragged or resized by a corner is pulled flush to a window edge or
  to another bar it comes near, and lines up corner to corner with a bar
  it already touches. Each bar can opt out with its `snap` parameter or
  with the **S** button in its title. See
  [`snapdistance`](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Bar-Parameters-Reference#snapdistance--edge-snapping).
- **Tabbed bars** — with `tabbed=true` a bar shows one page at a time,
  picked on a rail of vertical tabs along its left edge; each variable or
  group names its page with `tab=`. Arrows scroll the rail when the tabs
  do not fit. See
  [Tabs](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Bar-Parameters-Reference#tabs).
- **Reworked RotoSlider** — the drag feedback is a thin ring with a
  progress arc, yellow towards min and violet towards max, that tracks
  direction past 180 degrees. Ticks mark the bounds when the whole range
  fits in one turn, and a disc replaces the hidden cursor. It scales with
  the font, and the new `rotosteps` parameter sets the steps per turn.
  See [The RotoSlider](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Widget-Gallery-and-RotoSlider#the-rotoslider).
- **XY plot widget** (`TW_TYPE_PLOTXY`) — plots the application's points
  (x, y), joined in order by lines, live, over several full-width rows,
  with pan, zoom, per-axis autoscale and bound locks. See
  [XY plots](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Widget-Gallery-and-RotoSlider#xy-plots).
- **Color picker widget** (`TW_TYPE_COLORPICKER`) — a hue strip over a
  saturation × value square, an optional alpha strip, and an editable hex
  code field, for a `float[4]` RGBA color. See
  [Color picker](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Widget-Gallery-and-RotoSlider#color-picker).
- **Scalable TrueType font** — every font is rasterized from one embedded
  Rubik face, so text and button glyphs stay sharp at any size and
  `fontscaling`.
- **Single cross-platform build** — one `nob.c` script that needs only a C compiler, replaces per-platform Makefiles and Visual Studio project files.

See also this repository [AntTweakBar-Legacy](https://github.com/n-s-kiselev/AntTweakBar-Legacy) for the legacy GLFW2/FreeGLUT/OpenGL compatibility wersion of the library easy to compile and test on MacOs, Windows or Linux with [nob.h](https://github.com/tsoding/nob.h) build system which itsef depends only on your C compiler.

[AntTweakBarGLFW3](https://github.com/n-s-kiselev/AntTweakBarGLFW3) is a
sibling fork that keeps ATB's original C++ implementation, adapted only to
build and run against the modern GLFW3 API - unlike this repository, which
is a full C99 rewrite.


## How to build

To write your first bar once the library is built, see
[Getting Started](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Getting-Started).

Bootstrap the build tool once, from the repository root:

```sh
gcc nob.c -o nob
```

Build the library - it links against none of GLFW3/SDL3/SFML3/raylib, so this
one static/shared library works with any backend's examples:

```sh
./nob         # build the library only
./nob -help   # list all flags
```

Run the headless API, widget input and drawing regression tests:

```sh
./nob -test
```

This builds its own test executable and needs no OpenGL window or prebuilt
library. See [tests/README.md](tests/README.md) for coverage, drawing baselines
and the separate real-window validation requirements.

Then build a backend's examples against that library:

```sh
./nob -examples-glfw   [-dynamic]   # build the GLFW3 examples (examples/glfw/)
./nob -examples-sdl    [-dynamic]   # build the SDL3 examples (examples/sdl/)
./nob -examples-sfml   [-dynamic]   # build the SFML3 examples (examples/sfml/)
./nob -examples-raylib [-dynamic]   # build the raylib examples (examples/raylib/)
```

GLFW3, SDL3 and SFML3 each demonstrate the same 13 demos, adapted to that
backend's own windowing/event API; the raylib backend is newer and has one so
far. GLFW3 has two more. `StyleLab_glfw` shows a widget of each kind in one bar,
and a second bar that changes the first one's color, font, alignment and tabs
while the program runs and prints the result as `TwDefine()` strings.
`Advanced_c99_main_glfw` is `Advanced_c99_glfw` with its Main bar shown whole
and the Lights bar on tabs: one page for the light count and one per active
light. GLFW3 and SDL3 examples are plain C99 except `Advanced_cpp_*.cpp`; SFML3
has no C API at all, so every SFML3 example is C++. Add `-dynamic` to any of
them to link against the shared library instead of the static one, e.g.
`./nob -examples-sdl -dynamic`. Every `-examples-*` flag requires the library
to already be built by a plain `./nob`.

<img src="images/stylelab-glfw.png" width="640" alt="StyleLab_glfw: the Widgets bar with every kind of widget, and the Style bar that changes its look">

Each example folder has one shared glue header holding the backend's
AntTweakBar integration - the key/modifier translation, mouse and wheel
forwarding, the resize/HiDPI plumbing, the clipboard pair and the cursor
cache - so it is written and corrected once instead of thirteen times. An
example creates its own window and runs its own main loop, then calls
`atb_<backend>_SetFontScaling()` before `TwInit()`, `atb_<backend>_Attach()`
after it, and `atb_<backend>_Detach()` after `TwTerminate()`; optional hooks
receive the events AntTweakBar did not consume. The header is example
scaffolding, not part of the library's API, and yours to copy.
[`examples/glfw/atb_glfw.h`](examples/glfw/atb_glfw.h) and
[`examples/raylib/atb_raylib.h`](examples/raylib/atb_raylib.h) exist today; the
SDL3 and SFML3 equivalents are still to come. raylib's differs in shape because
raylib owns the event loop and exposes input only as per-frame state, so
`atb_raylib_Update()` polls it once a frame instead of installing callbacks.
The [GLFW3](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Integration-Guide-GLFW3) and [SDL3](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Integration-Guide-SDL3)
integration guides walk through the same steps for your own program.

To rebuild from scratch you have to clean the folder from artifacts:

```
./nob -clean     # remove this platform's build output (build/<os>/)
```

`./nob` produces everything under `build/<os>/`, where `<os>` is `linux`, `macos` or
`windows` - the repository root stays source-only. Each platform has its own root, so a
checkout shared between machines (for example through a synced folder) can be built on
Linux, macOS and Windows in turn without one overwriting another's outputs, and
`./nob -clean` only removes the current platform's root. Intermediate objects and the
vendored backend libraries are kept in `build/<os>/obj/`, so a repeated `./nob` only
recompiles what changed. The outputs (macOS paths shown):

- `build/macos/lib/libAntTweakBarC99.a` — static library, on every platform. This is
  the simplest option (no extra runtime files to ship) and is what the
  examples link against by default. Its copy of GLAD is private (the symbols
  are local to the archive), so linking it alongside another library that
  embeds its own GLAD — raylib, for instance — does not collide.
- `build/linux/lib/libAntTweakBarC99.so` / `build/macos/lib/libAntTweakBarC99.dylib` /
  `build/windows/lib/libAntTweakBarC99.dll` (MinGW) — dynamic library,
  self-contained on every platform: the library loads its own private copy
  of GLAD's OpenGL function pointers itself (`gladLoadGL()`, called from
  `TwInit()`) rather than depending on the consuming application having
  already loaded them, and reaches the system clipboard only through an
  application-supplied `TwSetClipboardCallback()` (see above) rather than
  linking a toolkit directly - so no companion DLL, and no extra `.dll.a`
  import library, is needed on Windows either. If you don't need a shared
  library at all, link `build/<os>/lib/libAntTweakBarC99.a` instead.
- `build/macos/include/AntTweakBar.h` — a copy of [`include/AntTweakBar.h`](include/AntTweakBar.h)
  (the real, git-tracked source, unchanged) placed next to the libraries above, so `build/<os>/`
  is a self-contained `lib`+`include` pair for anything linking against it.
- `build/macos/examples/static-glfw/`, `static-sdl/`, `static-sfml/`,
  `static-raylib/` (statically linked) and `shared-glfw/`, `shared-sdl/`,
  `shared-sfml/`, `shared-raylib/` (`-dynamic`) — one folder per backend and
  link mode, so switching between them never overwrites another
  combination's executables.

### Running dynamically linked examples

Executables in the `build/<os>/examples/shared-*/` folders are not self-contained - unlike the static
build, they need to find their shared library dependencies (in `build/<os>/lib/`) at runtime. Rather
than copying those library files next to every executable or permanently adding `build/<os>/lib/` to
your system `PATH`, point the loader at `build/<os>/lib/` for just the current shell session or command
instead (the examples below use the GLFW3 `Triangle` executable; the same pattern applies to any
example under any backend's `shared-*` folder):

**Windows (Command Prompt)**

```bat
cd build\windows\examples\shared-glfw
set PATH=..\..\lib;%PATH%
Triangle_glfw.exe
```

**Windows (PowerShell)**

```powershell
cd build\windows\examples\shared-glfw
$env:PATH = "..\..\lib;$env:PATH"
.\Triangle_glfw.exe
```

**Linux (bash)**

```sh
cd build/linux/examples/shared-glfw
LD_LIBRARY_PATH=../../lib ./Triangle_glfw
```

**macOS (bash)**

```sh
cd build/macos/examples/shared-glfw
DYLD_LIBRARY_PATH=../../lib ./Triangle_glfw
```

The `set PATH=`/`$env:PATH` assignment only lasts for the current Command Prompt/PowerShell session;
the `LD_LIBRARY_PATH`/`DYLD_LIBRARY_PATH` prefix form only applies to that single command. Either
way, your system-wide `PATH`/library search path is left untouched, and no `.dll`/`.so`/`.dylib`
file needs to be copied anywhere.

You do not need to install GLFW3, SDL3, or SFML3 on your system - all three are vendored
([vendor/glfw](vendor/glfw), [vendor/sdl](vendor/sdl), [vendor/sfml](vendor/sfml)) and built from
source automatically, alongside [GLAD](https://glad.dav1d.de/) ([vendor/glad](vendor/glad)) and
[stb_truetype](https://github.com/nothings/stb) ([vendor/stb](vendor/stb)). The small, normal,
large and fixed fonts are all rasterized from one embedded Rubik face (SIL OFL 1.1,
`src/res/Rubik-OFL.txt`); `nob.c` bakes the face into `src/TwRubikData.h` from `src/res/rubik.ttf`,
so the library loads no font file at runtime.

GLFW3 is supported on Linux, macOS, and Windows (MinGW); the Linux check of the GLFW3 and raylib examples passed (see CODE_REVIEW_AND_REFACTORING_PLAN.md). SDL3 and SFML3 are currently validated on
macOS and Windows (MinGW) - Linux support for those two backends is planned but not yet built or
tested. Legacy GLUT/X11-event-loop/SDL2/SFML2 event-translation sources from the original ATB have
been removed rather than ported forward; DirectX9/10/11 remain out of scope for this fork.

**Supported platforms:** Linux, macOS, and Windows (MinGW) for the GLFW3 backend; macOS and Windows
(MinGW), so far, for the SDL3 and SFML3 backends (Linux not yet built or tested for those two).
See [Backends and Platform Layer](https://github.com/n-s-kiselev/AntTweakBarC99/wiki/Backends-and-Platform-Layer) for what each backend provides
and how to embed the library in your own build.


**License**

See [License.txt⁠](License.txt⁠).
