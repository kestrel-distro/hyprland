# Kestrel fork: `hyprland-kestrel`

Kestrel ships its own Hyprland build, currently **0.57.2**. It is compiled from
`packaging/local` with `-march=x86-64-v3` and ThinLTO, packaged under a distinct
`hyprland-kestrel` name that `conflicts`/`replaces`/`provides` `hyprland`, and
served from the Kestrel `[kestrel]` repository. The installed desktop never
mixes it with Arch's build.

The Kestrel defaults — Lua configuration, keybindings, look, monitor handling
and the desktop-specific app rules — live in
[`kestrel-distro/kestrel/default/hypr`](https://github.com/kestrel-distro/kestrel/tree/main/default/hypr)
and are versioned with the payload, not in this fork.

## What the fork changes

**The scheduling hint.** The compositor loads `libkestrel-hint` by name and sets
the hint on its own threads, re-hinting every 30 s so threads created later
(library internals, worker pools) are covered too. Under `scx_kestrel` the
compositor reports the class it belongs to instead of being guessed at from its
command line.

**Idle memory reclaim.** A compositor's PSS stays flat while it runs, so the
fork pages out its cold heap when the session is idle. Frame timing is a poor
idle signal here — the shell keeps committing — so the shell touches
`$XDG_RUNTIME_DIR/kestrel/reclaim-request` when the session is dark and the
compositor's reclaim thread pages itself out on its next poll. DPMS-off or a
static scene counts as idle too.

**Blur and transparency correctness.** Four fixes the Kestrel shell depends on:

- the blur radius no longer rides the window alpha, so a terminal at 0.45 alpha
  blurs at the configured radius and the same setting looks the same in every
  state;
- an explicit frost rule (`no_blur = false`) beats the opaque flag, so a
  terminal whose transparency lives in the buffer still gets frost;
- a translucent fullscreen window keeps the desktop behind it instead of
  sampling an empty buffer and painting a flat sheet;
- a freshly mapped or resized buffer's momentary opaque flag no longer skips
  blur for a frame.

**Rule applicator.** A rule can match the floating state; a float roundtrip used
to leave a terminal holding the tiled state's `no_blur` for good. Toggling float
now re-matches the floating rules and damages the window, so the corrected frost
paints immediately.

Upstream Hyprland README follows.

---

<div align = center>

<img src="https://raw.githubusercontent.com/hyprwm/Hyprland/main/assets/logo/header.svg" width="750" height="300" alt="banner">

<br>

[![Badge Workflow]][Workflow]
[![Badge License]][License] 
![Badge Language] 
[![Badge Pull Requests]][Pull Requests] 
[![Badge Issues]][Issues] 
![Badge Hi Mom]<br>

<br>

Hyprland is a 100% independent, dynamic tiling Wayland compositor that doesn't sacrifice on its looks.

It provides the latest Wayland features, is highly customizable, has all the eyecandy, the most powerful plugins,
easy IPC, much more QoL stuff than other compositors and more...
<br>
<br>

---

**[<kbd> <br> Install <br> </kbd>][Install]** 
**[<kbd> <br> Quick Start <br> </kbd>][Quick Start]** 
**[<kbd> <br> Configure <br> </kbd>][Configure]** 
**[<kbd> <br> Contribute <br> </kbd>][Contribute]**

---

<br>

</div>

# Features

- All of the eyecandy: gradient borders, many types of blur, animations, glow, shadows and much more
- A lot of customization
- 100% independent, no wlroots, no libweston, no kwin, no mutter.
- Custom bezier and spring curves for the best animations
- Powerful plugin support
- Built-in plugin manager
- Tearing support for better gaming performance
- Easily expandable and readable codebase
- Fast and active development
- Not afraid to provide bleeding-edge features
- Config reloaded instantly upon saving
- Global keybinds passed to your apps of choice
- Tiling/pseudotiling/floating/fullscreen windows
- Special workspaces (scratchpads)
- Window groups (tabbed mode)
- Powerful window/monitor/layer rules
- Socket-based IPC
- Native IME and Input Panels Support
- Fully dynamic workspaces
- Extensive layout support
    - Dwindle
    - Scrolling
    - Master
    - Monocle
    - Custom layout with Lua
    - Custom layouts with plugins
- Per Workspace Layouts
- and much more...

<br>
<br>

<div align = center>

# Gallery

<br>

![Preview A]

<br>

![Preview B]

<br>

![Preview C]

<br>
<br>

</div>

# Special Thanks

<br>

**[wlroots]** - *For powering Hyprland in the past*

**[tinywl]** - *For showing how 2 do stuff*

**[Sway]** - *For showing how 2 do stuff the overkill way*

**[Vivarium]** - *For showing how 2 do stuff the simple way*

**[dwl]** - *For showing how 2 do stuff the hacky way*

**[Wayfire]** - *For showing how 2 do some graphics stuff*


<!----------------------------------------------------------------------------->

[Configure]: https://wiki.hypr.land/configuring/
[Stars]: https://starchart.cc/hyprwm/Hyprland
[Hypr]: https://github.com/hyprwm/Hypr

[Pull Requests]: https://github.com/hyprwm/Hyprland/pulls
[Issues]: https://github.com/hyprwm/Hyprland/issues
[Todo]: https://github.com/hyprwm/Hyprland/projects?type=beta

[Contribute]: https://wiki.hypr.land/contributing-and-debugging/
[Install]: https://wiki.hypr.land/getting-started/installation/
[Quick Start]: https://wiki.hypr.land/getting-started/master-tutorial/
[Workflow]: https://github.com/hyprwm/Hyprland/actions/workflows/ci.yaml
[License]: LICENSE


<!----------------------------------{ Thanks }--------------------------------->

[Vivarium]: https://github.com/inclement/vivarium
[WlRoots]: https://gitlab.freedesktop.org/wlroots/wlroots
[Wayfire]: https://github.com/WayfireWM/wayfire
[TinyWl]: https://gitlab.freedesktop.org/wlroots/wlroots/-/blob/master/tinywl/tinywl.c
[Sway]: https://github.com/swaywm/sway
[DWL]: https://codeberg.org/dwl/dwl

<!----------------------------------{ Images }--------------------------------->

[Preview A]: ./assets/prev1.png
[Preview B]: ./assets/prev2.png
[Preview C]: ./assets/prev3.png


<!----------------------------------{ Badges }--------------------------------->

[Badge Workflow]: https://github.com/hyprwm/Hyprland/actions/workflows/ci.yaml/badge.svg

[Badge Issues]: https://img.shields.io/github/issues/hyprwm/Hyprland
[Badge Pull Requests]: https://img.shields.io/github/issues-pr/hyprwm/Hyprland
[Badge Language]: https://img.shields.io/github/languages/top/hyprwm/Hyprland
[Badge License]: https://img.shields.io/github/license/hyprwm/Hyprland
[Badge Lines]: https://img.shields.io/tokei/lines/github/hyprwm/Hyprland
[Badge Hi Mom]: https://img.shields.io/badge/Hi-mom!-ff69b4
